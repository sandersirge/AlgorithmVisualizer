// Parity with the desktop app: every algorithm runs on the same fixed inputs as tests/parity_test.cpp,
// and the number of events and a hash of them must match parity-fixture.ts, which that test wrote
// from the C++ runs (and checks the C++ runs against). Regenerate it with
//   build/bin/parity_test web/src/app/core/parity-fixture.ts --write
// after a deliberate change to an algorithm, made on both sides.
import { describe, expect, it } from 'vitest';
import { Event, EventType } from './event';
import { parseEdgeList } from './edge-list';
import { ALL_PRESETS, Graph, GraphPreset, makeGraph } from './graph';
import { GRAPH_ALGORITHMS, findGraphAlgorithm } from './graph-algorithms';
import { GraphTracer } from './graph-state';
import { ALL_MAZES, Grid, MazeKind, generateMaze } from './grid';
import { GridGraph } from './grid-graph';
import { MazeTracer, mazeInfo, mazeRun, prepareMaze } from './mazes';
import { PARITY_FIXTURE } from './parity-fixture';
import {
  ALL_HEURISTICS,
  GRID_ALGORITHMS,
  PATH_ALGORITHMS,
  PathAlgorithm,
  findPath,
  heuristicId,
} from './paths';
import { ALL_DISTRIBUTIONS, makeData } from './random';
import { Heuristic } from './search-space';
import { SortTracer } from './sort-state';
import { SORT_ALGORITHMS } from './sorts';
import { StructureTracer } from './structure-state';
import { DATA_STRUCTURES, randomOperations } from './structures';

const MAX_EVENTS = 200_000;
const INFINITE_MARK = 1_000_000_007;
const TWO_32 = 4_294_967_296;

/** FNV-1a over 32-bit words, as the Hash in tests/parity_test.cpp */
class Hash {
  value = 2166136261;

  addNumber(x: number): void {
    // Infinite distances: Infinity here, a large number in C++
    if (x >= 1e15) x = INFINITE_MARK;
    else if (x <= -1e15) x = -INFINITE_MARK;
    const low = ((x % TWO_32) + TWO_32) % TWO_32;
    const high = Math.floor(x / TWO_32) >>> 0;
    for (const word of [low, high]) {
      for (let k = 0; k < 4; k++) {
        this.value ^= Math.floor(word / 2 ** (8 * k)) & 0xff;
        this.value = Math.imul(this.value, 16777619) >>> 0;
      }
    }
  }

  add(e: Event): void {
    this.addNumber(e.type);
    this.addNumber(e.flags);
    this.addNumber(e.begins ? 1 : 0);
    this.addNumber(e.line);
    this.addNumber(e.a);
    this.addNumber(e.b);
    this.addNumber(e.c);
    this.addNumber(e.value);
    // Range: C++ packs both previous bounds into old, this version keeps them apart
    this.addNumber(e.type === EventType.Range ? 0 : e.old);
  }
}

function summary(run: Iterator<Event>): string {
  const hash = new Hash();
  let count = 0;
  for (let next = run.next(); !next.done; next = run.next()) {
    hash.add(next.value);
    if (++count >= MAX_EVENTS) break;
  }
  return `${count} ${hash.value.toString(16).padStart(8, '0')}`;
}

function runAll(): Map<string, string> {
  const result = new Map<string, string>();
  const orders = ['random', 'nearly', 'reversed', 'few', 'sorted'];
  for (const algorithm of SORT_ALGORITHMS) {
    ALL_DISTRIBUTIONS.forEach((distribution, d) => {
      const size = Math.min(16, algorithm.maxSize ?? 300);
      const tracer = new SortTracer(makeData(size, distribution, 3));
      result.set(`sort ${algorithm.id} ${orders[d]}`, summary(algorithm.run(tracer)));
    });
  }
  ALL_MAZES.forEach((maze, m) => {
    for (const diagonal of [true, false]) {
      const grid = new Grid(15, 11);
      grid.diagonal = diagonal;
      generateMaze(grid, maze, 5);
      for (const algorithm of PATH_ALGORITHMS) {
        const tracer = new GraphTracer(grid.nodeCount());
        const problem = { space: grid, grid, start: grid.start, goal: grid.goal };
        result.set(
          `grid ${algorithm.id} maze${m} ${diagonal ? 'diagonal' : 'straight'}`,
          summary(algorithm.run(tracer, problem)),
        );
      }
    }
  });
  ALL_PRESETS.forEach((preset, p) => {
    for (const directed of [false, true]) {
      const graph = makeGraph(preset, 8, directed, 2);
      const where = `preset${p} ${graph.directed() ? 'directed' : 'undirected'}`;
      for (const algorithm of PATH_ALGORITHMS) {
        if (algorithm.gridOnly) continue;
        const tracer = new GraphTracer(graph.nodeCount(), graph.edgeCount(), false);
        const problem = { space: graph, start: graph.start(), goal: graph.goal() };
        result.set(`graph ${algorithm.id} ${where}`, summary(algorithm.run(tracer, problem)));
      }
      for (const algorithm of GRAPH_ALGORITHMS) {
        const tracer = new GraphTracer(
          graph.nodeCount(),
          graph.edgeCount(),
          !!algorithm.usesMatrix,
        );
        result.set(`graph ${algorithm.id} ${where}`, summary(algorithm.run(tracer, graph)));
      }
    }
  });
  // Maze generation runs (watched in the grid tab)
  for (const kind of ALL_MAZES) {
    for (const [width, height] of [
      [15, 11],
      [20, 13],
    ]) {
      const grid = new Grid(width, height);
      prepareMaze(grid, kind);
      const tracer = new MazeTracer(grid);
      result.set(
        `maze ${mazeInfo(kind).id} ${width}x${height}`,
        summary(mazeRun(tracer, grid, kind, 5)),
      );
    }
  }
  // The grid tab's options and extras: every heuristic for A* and bidirectional A*, more weights for
  // weighted A*, and what only the grid tab offers (beam search, wall followers, graph algorithms on
  // the cells)
  for (const [kind, label] of [
    [MazeKind.RecursiveBacktracker, 'backtracker'],
    [MazeKind.RandomWalls, 'walls'],
    [MazeKind.RandomWeights, 'weights'],
  ] as const) {
    for (const diagonal of [true, false]) {
      const grid = new Grid(15, 11);
      grid.diagonal = diagonal;
      generateMaze(grid, kind, 5);
      const where = `${label} ${diagonal ? 'diagonal' : 'straight'}`;
      const run = (
        algorithm: PathAlgorithm,
        heuristic: Heuristic,
        weightTenths: number,
      ): string => {
        const edges = algorithm.cellGraph ? new GridGraph(grid).edgeCount() : 0;
        const tracer = new GraphTracer(grid.nodeCount(), edges);
        const problem = {
          space: grid,
          grid,
          start: grid.start,
          goal: grid.goal,
          heuristic,
          weightTenths,
        };
        return summary(algorithm.run(tracer, problem));
      };
      for (const heuristic of ALL_HEURISTICS) {
        for (const id of ['astar', 'bidirectional_astar']) {
          result.set(
            `grid ${id} h=${heuristicId(heuristic)} ${where}`,
            run(findPath(id)!, heuristic, 20),
          );
        }
      }
      for (const tenths of [10, 15, 35, 50]) {
        result.set(
          `grid weighted_astar w=${tenths} ${where}`,
          run(findPath('weighted_astar')!, Heuristic.Default, tenths),
        );
      }
      for (const algorithm of GRID_ALGORITHMS) {
        if (!findPath(algorithm.id))
          result.set(`grid ${algorithm.id} ${where}`, run(algorithm, Heuristic.Default, 20));
      }
    }
  }
  // Data structures: random operation lists of three sizes
  for (const structure of DATA_STRUCTURES) {
    for (const size of [6, 16, 24]) {
      const ops = randomOperations(structure.kind, size, 3);
      result.set(
        `structure ${structure.id} size${size}`,
        summary(structure.run(new StructureTracer(), ops)),
      );
    }
  }
  // Bigger graphs: 60 and 49 nodes, and an imported edge list with its force-directed layout (A*
  // reads the positions, so the layouts must agree too)
  let list = 'start A\ngoal M\n';
  for (let i = 0; i < 24; i++) {
    list += `${Graph.nodeName(i)} ${Graph.nodeName((i + 1) % 24)} ${1 + ((i * 7) % 5)}\n`;
    if (i % 3 === 0) list += `${i + 1} ${((i + 9) % 24) + 1} ${3 + (i % 4)}\n`;
  }
  const big: [string, Graph][] = [
    ['large60', makeGraph(GraphPreset.LargeRandom, 60, false, 3)],
    ['mesh49', makeGraph(GraphPreset.GridMesh, 49, true, 3)],
    ['imported', parseEdgeList(list, false).graph],
  ];
  for (const [label, graph] of big) {
    for (const id of ['dijkstra', 'astar', 'bfs']) {
      const tracer = new GraphTracer(graph.nodeCount(), graph.edgeCount(), false);
      const problem = { space: graph, start: graph.start(), goal: graph.goal() };
      result.set(`big ${label} ${id}`, summary(findPath(id)!.run(tracer, problem)));
    }
    for (const id of ['kruskal', 'prim', 'tarjan', 'floyd_warshall']) {
      const algorithm = findGraphAlgorithm(id)!;
      const tracer = new GraphTracer(graph.nodeCount(), graph.edgeCount(), !!algorithm.usesMatrix);
      result.set(`big ${label} ${id}`, summary(algorithm.run(tracer, graph)));
    }
  }
  return result;
}

function fixture(): Map<string, string> {
  const result = new Map<string, string>();
  for (const line of PARITY_FIXTURE.split('\n')) {
    const colon = line.indexOf(': ');
    if (colon > 0) result.set(line.slice(0, colon), line.slice(colon + 2));
  }
  return result;
}

describe('parity with the desktop app', () => {
  it('produces the same events for every algorithm as the C++ version', () => {
    const expected = fixture();
    const actual = runAll();
    expect(actual.size).toBe(expected.size);
    const mismatches: string[] = [];
    for (const [name, value] of actual) {
      if (expected.get(name) !== value) {
        mismatches.push(`${name}: web ${value}, desktop ${expected.get(name) ?? 'missing'}`);
      }
    }
    expect(mismatches).toEqual([]);
  }, 60_000);
});
