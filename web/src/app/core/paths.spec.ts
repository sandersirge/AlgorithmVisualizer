// Path searches on random grids: they find a path exactly when one exists, the path is valid,
// the optimal ones match a reference Dijkstra / BFS, and the recorded steps replay and undo.
// Also: the maze generators give connected mazes, and the dynamic searches (LPA*, D* Lite) repair
// their path when costs change during the run. Mirrors tests/path_test.cpp with fewer rounds.
import { describe, expect, it } from 'vitest';
import { Event, EventType } from './event';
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
import { CostChange, SearchSpace } from './search-space';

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
  it('lists the 13 path searches', () => {
    expect(PATH_ALGORITHMS.length).toBe(13);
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
      'lpastar',
      'dstar_lite',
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

/**
 * Runs a dynamic search on its own copy of the grid with cost changes during the run. Whenever it
 * shows a path (or finds none) the distances must equal a fresh Dijkstra on the grid as changed so
 * far: from the start (LPA*) or from the agent (D* Lite).
 */
function runWithChanges(
  algorithm: PathAlgorithm,
  base: Grid,
  changes: readonly CostChange[],
  name: string,
): { events: Event[]; tracer: GraphTracer; grid: Grid; failures: string[] } {
  const grid = base.clone();
  const tracer = new GraphTracer(grid.nodeCount());
  const failures: string[] = [];
  const events: Event[] = [];
  const problem = {
    space: grid,
    grid,
    start: grid.start,
    goal: grid.goal,
    changes,
    editable: grid,
  };
  for (const e of algorithm.run(tracer, problem)) {
    events.push(e);
    if (events.length > 3_000_000) {
      failures.push(`${name}: too many steps`);
      break;
    }
    if (e.type !== EventType.Message) continue;
    const text = tracer.messages[e.a];
    const shown = text.startsWith('Path') || text.startsWith('Plan') || text.startsWith('New plan');
    const none = text.startsWith('No path');
    if (!shown && !none) continue;
    let from = grid.start;
    if (algorithm.walks) {
      for (let cell = 0; cell < grid.nodeCount(); cell++)
        if (tracer.groupOf(cell) === 1) from = cell;
    }
    const reference = referenceDistances(grid, from, false)[grid.goal];
    const found = none ? INF_DISTANCE : tracer.distanceOf(algorithm.walks ? from : grid.goal);
    if (found !== reference)
      failures.push(
        `${name}: "${text}" at step ${events.length}: ${found} vs Dijkstra ${reference}`,
      );
  }
  return { events, tracer, grid, failures };
}

function randomChanges(grid: Grid, steps: number, rng: Rng): CostChange[] {
  const changes: CostChange[] = [];
  const count = rng.uniform(1, 4);
  for (let k = 0; k < count; k++) changes.push({ at: 0, cells: [] });
  for (const change of changes) {
    change.at = rng.uniform(0, steps);
    const cells = rng.uniform(1, 6);
    for (let k = 0; k < cells; k++) {
      const cell = rng.uniform(0, grid.nodeCount() - 1);
      const weight = rng.chance(0.5) ? Grid.WALL : rng.uniform(1, Grid.MAX_WEIGHT);
      change.cells.push({ cell, weight });
    }
  }
  return changes.sort((a, b) => a.at - b.at);
}

/** Expansions: Mark events to Visited on the pseudocode line that pops the queue */
function expansions(events: Event[], from = 0): number {
  return events
    .slice(from)
    .filter((e) => e.type === EventType.Mark && e.value === NodeMark.Visited && e.line === 2)
    .length;
}

describe('dynamic path searches', () => {
  for (const id of ['lpastar', 'dstar_lite']) {
    it(`${id}: walls added and removed and weights changed during the run`, () => {
      const algorithm = findPath(id)!;
      const rng = new Rng(4242);
      const failures: string[] = [];
      let changed = 0;
      const rounds = 60;
      for (let round = 0; round < rounds; round++) {
        const width = rng.uniform(4, 18);
        const height = rng.uniform(3, 14);
        const base = randomGrid(
          width,
          height,
          0.05 * rng.uniform(0, 6),
          round % 3 === 1,
          round % 2 === 0,
          rng,
        );
        const name = `${id} dynamic round ${round} (${width}x${height})`;
        // How long the run is without changes, to put the changes inside it
        let steps = 0;
        const plain = new GraphTracer(base.nodeCount());
        for (const _ of algorithm.run(plain, {
          space: base,
          grid: base,
          start: base.start,
          goal: base.goal,
        }))
          steps++;
        const changes = randomChanges(base, steps, rng);
        const run = runWithChanges(algorithm, base, changes, name);
        failures.push(...run.failures);
        if (run.tracer.messages.some((text) => text.startsWith('Costs changed'))) changed++;
        // LPA* applies every change: its last path is the cheapest on the final grid
        const path = run.tracer.path;
        if (!algorithm.walks) {
          const reference = referenceDistances(run.grid, run.grid.start, false)[run.grid.goal];
          if ((path.length === 0) !== (reference === INF_DISTANCE))
            failures.push(`${name}: a path exactly when one exists`);
          if (path.length && pathCost(run.grid, path) !== reference)
            failures.push(`${name}: final path cost ${pathCost(run.grid, path)} vs ${reference}`);
        } else if (path.length && (path[0] !== base.start || path.at(-1) !== base.goal)) {
          failures.push(`${name}: the agent arrives`);
        }
        // The events replay to the tracer's state and undo to the start
        const start = initialGraphState(base.nodeCount());
        const state = cloneGraphState(start);
        for (const e of run.events) applyGraph(state, e);
        if (JSON.stringify(state, replacer) !== JSON.stringify(run.tracer.state, replacer))
          failures.push(`${name}: replay gives the tracer's state`);
        for (let i = run.events.length - 1; i >= 0; i--) undoGraph(state, run.events[i]);
        if (JSON.stringify(state, replacer) !== JSON.stringify(start, replacer))
          failures.push(`${name}: undoing all steps restores the start`);
        // The same changes give the same run
        const again = runWithChanges(algorithm, base, changes, name);
        if (
          again.events.length !== run.events.length ||
          JSON.stringify(again.tracer.state, replacer) !==
            JSON.stringify(run.tracer.state, replacer)
        )
          failures.push(`${name}: the same changes give the same run`);
      }
      expect(failures).toEqual([]);
      expect(changed).toBeGreaterThan(rounds / 2);
    });
  }

  it('LPA* re-expands fewer cells after a small change than a fresh search', () => {
    const lpa = findPath('lpastar')!;
    const base = new Grid(30, 20);
    base.setStartAndGoal(base.index(2, 10), base.index(27, 10));
    for (let y = 4; y < 17; y++) base.setWeight(base.index(12, y), Grid.WALL);
    const plain = runWithChanges(lpa, base, [], 'lpa plain');
    // Block the path near the goal
    const changes: CostChange[] = [{ at: plain.events.length, cells: [] }];
    for (let y = 8; y <= 12; y++)
      changes[0].cells.push({ cell: base.index(22, y), weight: Grid.WALL });
    const repaired = runWithChanges(lpa, base, changes, 'lpa repair');
    expect(repaired.events.length).toBeGreaterThan(plain.events.length);
    const repairWork = expansions(repaired.events, plain.events.length);
    const fresh = runWithChanges(lpa, repaired.grid, [], 'lpa fresh');
    const freshWork = expansions(fresh.events);
    expect([...plain.failures, ...repaired.failures, ...fresh.failures]).toEqual([]);
    expect(repairWork).toBeGreaterThan(0);
    expect(repairWork).toBeLessThan(freshWork);
    expect(pathCost(fresh.grid, repaired.tracer.path)).toBe(
      pathCost(fresh.grid, fresh.tracer.path),
    );
  });

  // Parity of dynamic runs with the desktop app (the parity test only runs static ones): a fixed grid
  // and fixed changes give the same number of events and the same hash as in tests/path_test.cpp
  for (const [id, count, hash] of [
    ['lpastar', 952, 0x367bd1dc],
    ['dstar_lite', 1757, 0x5347dc2e],
  ] as const) {
    it(`${id}: the same run with changes as the desktop app`, () => {
      const base = new Grid(20, 14);
      generateMaze(base, MazeKind.RandomWeights, 7);
      const changes: CostChange[] = [
        { at: 40, cells: [] },
        {
          at: 300,
          cells: [
            { cell: base.index(10, 6), weight: 1 },
            { cell: base.index(14, 7), weight: 9 },
          ],
        },
      ];
      for (let y = 2; y <= 11; y++)
        changes[0].cells.push({ cell: base.index(10, y), weight: Grid.WALL });
      const run = runWithChanges(findPath(id)!, base, changes, id);
      expect(run.failures).toEqual([]);
      expect(run.tracer.messages.filter((text) => text.startsWith('Costs changed')).length).toBe(2);
      // FNV-1a over the type, line and nodes of each event
      let h = 2166136261;
      for (const e of run.events) {
        for (const x of [e.type, e.line, e.a, e.b]) h = Math.imul((h ^ x) >>> 0, 16777619) >>> 0;
      }
      expect([run.events.length, h.toString(16)]).toEqual([count, hash.toString(16)]);
    });
  }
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
