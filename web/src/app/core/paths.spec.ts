// Path searches on random grids: they find a path exactly when one exists, the path is valid,
// the optimal ones match a reference Dijkstra / BFS, and the recorded steps replay and undo.
// Also: the maze generators give connected mazes. Mirrors tests/path_test.cpp with fewer rounds.
import { describe, expect, it } from 'vitest';
import { EventType } from './event';
import {
  GraphTracer,
  INF_DISTANCE,
  NodeMark,
  applyGraph,
  cloneGraphState,
  initialGraphState,
  undoGraph,
} from './graph-state';
import { ALL_MAZES, Grid, MazeKind, generateMaze, mazeIsPerfect, mazeName } from './grid';
import { Optimality, PATH_ALGORITHMS, PathAlgorithm, findPath } from './paths';
import { Rng } from './random';
import { SearchSpace } from './search-space';

/** Reference shortest distances from start: by cost (Dijkstra) or by number of steps (BFS) */
function referenceDistances(space: SearchSpace, start: number, hops: boolean): number[] {
  const dist = new Array<number>(space.nodeCount()).fill(INF_DISTANCE);
  dist[start] = 0;
  // A simple O(V^2) Dijkstra: independent of the heap the searches use
  const done = new Array<boolean>(space.nodeCount()).fill(false);
  for (;;) {
    let u = -1;
    for (let v = 0; v < dist.length; v++)
      if (!done[v] && dist[v] < INF_DISTANCE && (u < 0 || dist[v] < dist[u])) u = v;
    if (u < 0) break;
    done[u] = true;
    for (const arc of space.neighbors(u)) {
      const next = dist[u] + (hops ? 1 : arc.cost);
      if (next < dist[arc.to]) dist[arc.to] = next;
    }
  }
  return dist;
}

/** Cost of a path along the space's moves, or -1 if two consecutive nodes are not connected */
function pathCost(space: SearchSpace, path: number[]): number {
  let cost = 0;
  for (let i = 1; i < path.length; i++) {
    const arc = space.neighbors(path[i - 1]).find((a) => a.to === path[i]);
    if (!arc) return -1;
    cost += arc.cost;
  }
  return cost;
}

function randomGrid(
  width: number,
  height: number,
  walls: number,
  weights: boolean,
  diagonal: boolean,
  rng: Rng,
): Grid {
  const grid = new Grid(width, height);
  grid.diagonal = diagonal;
  const start = rng.uniform(0, grid.nodeCount() - 1);
  let goal = rng.uniform(0, grid.nodeCount() - 1);
  if (start === goal) goal = (goal + 1) % grid.nodeCount();
  grid.setStartAndGoal(start, goal);
  for (let cell = 0; cell < grid.nodeCount(); cell++) {
    if (rng.chance(walls)) grid.setWeight(cell, Grid.WALL);
    else if (weights) grid.setWeight(cell, rng.uniform(1, Grid.MAX_WEIGHT));
  }
  return grid;
}

/** Returns a list of failures (empty = fine), so one test can cover many rounds quickly */
function checkSearch(algorithm: PathAlgorithm, grid: Grid, name: string): string[] {
  const failures: string[] = [];
  const fail = (what: string): void => {
    failures.push(`${name}: ${what}`);
  };
  const tracer = new GraphTracer(grid.nodeCount());
  const events = [];
  for (const e of algorithm.run(tracer, {
    space: grid,
    grid,
    start: grid.start,
    goal: grid.goal,
  })) {
    events.push(e);
    if (events.length > 3_000_000) {
      fail('too many steps');
      return failures;
    }
  }
  const costs = referenceDistances(grid, grid.start, false);
  const hops = referenceDistances(grid, grid.start, true);
  const reachable = costs[grid.goal] !== INF_DISTANCE;
  const path = tracer.path;
  if ((path.length === 0) === reachable) fail('finds a path exactly when the goal is reachable');
  if (reachable && path.length > 0) {
    if (path[0] !== grid.start || path[path.length - 1] !== grid.goal)
      fail('path from start to goal');
    const cost = pathCost(grid, path);
    if (cost < 0) fail('every step of the path is a legal move');
    const uniformCost = !algorithm.ignoresWeights || grid.uniform();
    if (algorithm.optimality === Optimality.Cost && uniformCost && cost !== costs[grid.goal]) {
      fail(`cheapest path (${cost} vs reference ${costs[grid.goal]})`);
    }
    if (algorithm.id === 'weighted_astar' && cost > 2 * costs[grid.goal])
      fail('at most twice the cheapest');
    if (algorithm.optimality === Optimality.Hops && path.length - 1 !== hops[grid.goal])
      fail('fewest steps');
  }

  // Replaying gives the tracer's final state; undoing everything gives the start state
  const start = initialGraphState(grid.nodeCount());
  const state = cloneGraphState(start);
  let depth = 0;
  let balanced = true;
  for (const e of events) {
    applyGraph(state, e);
    if (e.line >= algorithm.pseudocode.length) fail(`line ${e.line} is not in the pseudocode`);
    if (e.type === EventType.Call) depth++;
    if (e.type === EventType.Return) balanced &&= --depth >= 0;
  }
  if (!balanced) fail('a return without a call');
  for (let node = 0; node < grid.nodeCount(); node++) {
    if (
      state.marks[node] !== tracer.markOf(node) ||
      state.distance[node] !== tracer.distanceOf(node) ||
      state.parent[node] !== tracer.parentOf(node)
    ) {
      fail("replay gives the tracer's state");
      break;
    }
  }
  if (path.some((node) => state.marks[node] !== NodeMark.Path)) fail('the path is marked');
  // Call stack (IDA*): when the goal is found the open frames are the path
  if (depth !== (algorithm.calls?.length ? path.length : 0))
    fail(`open calls at the end = the path (${depth})`);
  for (let i = events.length - 1; i >= 0; i--) undoGraph(state, events[i]);
  if (JSON.stringify(state, replacer) !== JSON.stringify(start, replacer))
    fail('undoing all steps restores the start');
  return failures;
}

const replacer = (_: string, v: unknown): unknown =>
  ArrayBuffer.isView(v) ? Array.from(v as Uint8Array) : v;

describe('path searches', () => {
  it('lists the 11 path searches', () => {
    expect(PATH_ALGORITHMS.length).toBe(11);
    expect(PATH_ALGORITHMS.map((a) => a.id)).toEqual([
      'bfs',
      'dfs',
      'bidirectional_bfs',
      'dijkstra',
      'bidijkstra',
      'bellman_ford',
      'greedy',
      'astar',
      'weighted_astar',
      'idastar',
      'jps',
    ]);
    for (const a of PATH_ALGORITHMS) expect(findPath(a.id)).toBe(a);
  });

  for (const algorithm of PATH_ALGORITHMS) {
    it(`${algorithm.id}: valid, optimal where promised, replays and undoes`, () => {
      const rng = new Rng(2024);
      const failures: string[] = [];
      for (let round = 0; round < 80; round++) {
        const width = rng.uniform(2, 14);
        const height = rng.uniform(2, 12);
        const walls = round % 4 === 0 ? 0 : 0.1 * rng.uniform(1, 4);
        const weights = round % 3 === 1;
        const diagonal = round % 2 === 0;
        const grid = randomGrid(width, height, walls, weights, diagonal, rng);
        failures.push(...checkSearch(algorithm, grid, `round ${round} (${width}x${height})`));
      }
      expect(failures).toEqual([]);
    });
  }

  it('jump point search on larger grids and mazes', () => {
    const jps = findPath('jps')!;
    const rng = new Rng(77);
    const failures: string[] = [];
    let compared = 0;
    for (let round = 0; round < 200; round++) {
      const diagonal = round % 2 === 0;
      const grid = randomGrid(
        rng.uniform(10, 40),
        rng.uniform(10, 30),
        0.05 * rng.uniform(0, 8),
        false,
        diagonal,
        rng,
      );
      if (round % 10 === 9) {
        generateMaze(grid, ALL_MAZES[Math.trunc(round / 10) % 4], round);
        grid.diagonal = diagonal;
      }
      if (referenceDistances(grid, grid.start, false)[grid.goal] !== INF_DISTANCE) compared++;
      failures.push(...checkSearch(jps, grid, `large round ${round}`));
    }
    expect(failures).toEqual([]);
    expect(compared).toBeGreaterThan(100);
  });
});

describe('mazes', () => {
  for (const kind of ALL_MAZES) {
    it(`${mazeName(kind)}: start and goal open; perfect mazes are trees`, () => {
      for (const size of [3, 4, 9, 20, 31]) {
        for (const seed of [1, 2, 3]) {
          const grid = new Grid(size + 4, size);
          generateMaze(grid, kind, seed);
          const name = `${size + 4}x${size} seed ${seed}`;
          expect(
            grid.isWall(grid.start) || grid.isWall(grid.goal) || grid.start === grid.goal,
            name,
          ).toBe(false);
          if (mazeIsPerfect(kind)) {
            // A perfect maze has no cycles: open cells - 1 = straight passages between them
            grid.diagonal = false;
            const all = referenceDistances(grid, grid.start, true);
            expect(all[grid.goal], `${name}: goal reachable`).not.toBe(INF_DISTANCE);
            let open = 0;
            let edges = 0;
            let reachesAll = true;
            for (let cell = 0; cell < grid.nodeCount(); cell++) {
              if (grid.isWall(cell)) continue;
              open++;
              edges += grid.neighbors(cell).length;
              reachesAll &&= all[cell] !== INF_DISTANCE;
            }
            expect(reachesAll && edges / 2 === open - 1, `${name}: a tree`).toBe(true);
          }
          if (kind === MazeKind.RandomWeights)
            expect(grid.uniform(), `${name}: has weights`).toBe(false);
        }
      }
    });
  }

  it('is deterministic per seed', () => {
    const a = new Grid(31, 21);
    const b = new Grid(31, 21);
    generateMaze(a, MazeKind.Wilson, 5);
    generateMaze(b, MazeKind.Wilson, 5);
    expect(a.equals(b)).toBe(true);
  });
});
