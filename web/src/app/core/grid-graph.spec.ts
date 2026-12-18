// Graph algorithms on the grid's cells (milestone 3.6): the cell graph has the grid's moves as edges,
// the spanning trees weigh what a reference Kruskal finds and span every component, and the
// components are the grid's regions. Mirrors tests/grid_graph_test.cpp.
import { describe, expect, it, vi } from 'vitest';
import { Event } from './event';
import {
  EdgeMark,
  GraphTracer,
  applyGraph,
  cloneGraphState,
  initialGraphState,
  undoGraph,
} from './graph-state';
import { ALL_MAZES, DIAGONAL_COST, Grid, generateMaze } from './grid';
import { GridGraph } from './grid-graph';
import { PathAlgorithm, findGridAlgorithm } from './paths';
import { Rng } from './random';

// Many random rounds: slow machines (and a busy CI runner) need more than the default 5 s
vi.setConfig({ testTimeout: 60_000 });

/** Plain union-find for the references */
class Sets {
  private readonly parent: number[];
  constructor(n: number) {
    this.parent = Array.from({ length: n }, (_, i) => i);
  }
  find(v: number): number {
    while (this.parent[v] !== v) v = this.parent[v];
    return v;
  }
  join(a: number, b: number): boolean {
    a = this.find(a);
    b = this.find(b);
    this.parent[a] = b;
    return a !== b;
  }
}

/** Reference: Kruskal's minimum spanning forest weight */
function referenceForest(g: GridGraph): number {
  const order = Array.from({ length: g.edgeCount() }, (_, i) => i);
  order.sort((a, b) => g.edge(a).weight - g.edge(b).weight);
  const sets = new Sets(g.nodeCount());
  let total = 0;
  for (const e of order) if (sets.join(g.edge(e).a, g.edge(e).b)) total += g.edge(e).weight;
  return total;
}

/** Reference: the region of each open cell by breadth-first fill, -1 for walls */
function regions(grid: Grid): { region: number[]; count: number } {
  const region = new Array<number>(grid.nodeCount()).fill(-1);
  let count = 0;
  for (let cell = 0; cell < grid.nodeCount(); cell++) {
    if (grid.isWall(cell) || region[cell] !== -1) continue;
    const queue = [cell];
    region[cell] = count;
    for (let head = 0; head < queue.length; head++) {
      for (const arc of grid.neighbors(queue[head])) {
        if (region[arc.to] === -1) {
          region[arc.to] = count;
          queue.push(arc.to);
        }
      }
    }
    count++;
  }
  return { region, count };
}

function randomGrid(rng: Rng, round: number): Grid {
  const grid = new Grid(rng.uniform(2, 16), rng.uniform(2, 12));
  grid.diagonal = round % 2 === 0;
  const walls = round % 5 === 0 ? 0 : 0.1 * rng.uniform(1, 5);
  const weights = round % 3 === 1;
  for (let cell = 0; cell < grid.nodeCount(); cell++) {
    if (rng.chance(walls)) grid.setWeight(cell, Grid.WALL);
    else if (weights) grid.setWeight(cell, rng.uniform(1, Grid.MAX_WEIGHT));
  }
  return grid;
}

const replacer = (_: string, v: unknown): unknown =>
  ArrayBuffer.isView(v) ? Array.from(v as Uint8Array) : v;

/** Runs an algorithm of the family "Graph algorithms on the grid"; checks replay and undo */
function run(algorithm: PathAlgorithm, grid: Grid, g: GridGraph): GraphTracer {
  const tracer = new GraphTracer(grid.nodeCount(), g.edgeCount());
  const events: Event[] = [];
  for (const e of algorithm.run(tracer, { space: grid, grid, start: grid.start, goal: grid.goal }))
    events.push(e);
  const start = initialGraphState(grid.nodeCount(), g.edgeCount());
  const state = cloneGraphState(start);
  for (const e of events) {
    applyGraph(state, e);
    expect(e.line).toBeLessThan(algorithm.pseudocode.length);
  }
  expect(JSON.stringify(state, replacer)).toBe(JSON.stringify(tracer.state, replacer));
  for (let i = events.length - 1; i >= 0; i--) undoGraph(state, events[i]);
  expect(JSON.stringify(state, replacer)).toBe(JSON.stringify(start, replacer));
  expect(tracer.path).toEqual([]);
  return tracer;
}

describe('the cell graph', () => {
  it('has an edge per move, a < b, weighing the mean of both directions', () => {
    const rng = new Rng(36);
    for (let round = 0; round < 60; round++) {
      const grid = randomGrid(rng, round);
      const g = new GridGraph(grid);
      let arcCount = 0;
      let open = 0;
      for (let cell = 0; cell < grid.nodeCount(); cell++) {
        open += grid.isWall(cell) ? 0 : 1;
        const arcs = grid.neighbors(cell);
        arcCount += arcs.length;
        for (const arc of arcs) {
          const reverse = grid.neighbors(arc.to).find((a) => a.to === cell)!.cost;
          const at = g.incident(cell).find((e) => g.other(e, cell) === arc.to);
          expect(at).toBeDefined();
          expect(2 * g.edge(at!).weight).toBe(arc.cost + reverse);
        }
        const incident = g.incident(cell);
        expect([...incident].sort((a, b) => a - b)).toEqual([...incident]);
        expect(incident.length).toBe(arcs.length);
      }
      expect(g.edgeCount() * 2).toBe(arcCount);
      expect(g.openCells).toBe(open);
      for (const e of g.edges) expect(e.a).toBeLessThan(e.b);
    }
  });

  it('orders the edges right, down, down-right, down-left', () => {
    const grid = new Grid(3, 2);
    const g = new GridGraph(grid);
    expect(g.edgeCount()).toBe(11);
    expect([g.edge(0).b, g.edge(1).b, g.edge(2).b]).toEqual([1, 3, 4]);
    expect(g.edge(2).weight).toBe(DIAGONAL_COST);
    grid.diagonal = false;
    expect(new GridGraph(grid).edgeCount()).toBe(7);
  });
});

describe('graph algorithms on the grid', () => {
  for (const id of ['grid_prim', 'grid_kruskal', 'grid_boruvka']) {
    it(`${id}: a minimum spanning forest, one tree per region`, () => {
      const algorithm = findGridAlgorithm(id)!;
      expect(algorithm.cellGraph && algorithm.gridOnly).toBe(true);
      const rng = new Rng(1209);
      for (let round = 0; round < 60; round++) {
        const grid = randomGrid(rng, round);
        if (round % 7 === 3) generateMaze(grid, ALL_MAZES[round % 4], round);
        const g = new GridGraph(grid);
        const tracer = run(algorithm, grid, g);
        let weight = 0;
        let treeEdges = 0;
        const sets = new Sets(grid.nodeCount());
        for (let e = 0; e < g.edgeCount(); e++) {
          if (tracer.edgeMarkOf(e) !== EdgeMark.Tree) continue;
          weight += g.edge(e).weight;
          treeEdges++;
          expect(sets.join(g.edge(e).a, g.edge(e).b), `${id} round ${round}: no cycle`).toBe(true);
        }
        const { region, count } = regions(grid);
        for (let a = 0; a < grid.nodeCount(); a++) {
          if (region[a] < 0) continue;
          for (let b = a + 1; b < grid.nodeCount(); b++) {
            if (region[b] >= 0) expect(region[a] === region[b]).toBe(sets.find(a) === sets.find(b));
          }
        }
        expect(treeEdges).toBe(g.openCells - count);
        expect(weight, `${id} round ${round}`).toBe(referenceForest(g));
        const last = tracer.messages[tracer.messages.length - 1];
        expect(
          count <= 1
            ? last.startsWith('Spanning tree complete')
            : last.startsWith(`Spanning forest of ${count} trees`),
        ).toBe(true);
      }
    });
  }

  it("components: the grid's regions, the start's first", () => {
    const algorithm = findGridAlgorithm('grid_components')!;
    const rng = new Rng(77);
    for (let round = 0; round < 60; round++) {
      const grid = randomGrid(rng, round);
      const tracer = run(algorithm, grid, new GridGraph(grid));
      const { region, count } = regions(grid);
      for (let a = 0; a < grid.nodeCount(); a++) {
        const ga = tracer.groupOf(a);
        expect(region[a] === -1).toBe(ga === -1);
        for (let b = a + 1; b < grid.nodeCount(); b++) {
          if (ga >= 0 && region[b] >= 0)
            expect(region[a] === region[b]).toBe(ga === tracer.groupOf(b));
        }
      }
      expect(tracer.groupOf(grid.start)).toBe(0);
      expect(tracer.messages[tracer.messages.length - 1]).toContain(`form ${count} component`);
    }
  });

  it('refuse a tracer without the cell graph edges', () => {
    const grid = new Grid(6, 5);
    for (const id of ['grid_prim', 'grid_kruskal', 'grid_boruvka', 'grid_components']) {
      const events = [
        ...findGridAlgorithm(id)!.run(new GraphTracer(grid.nodeCount()), {
          space: grid,
          grid,
          start: grid.start,
          goal: grid.goal,
        }),
      ];
      expect(events.length, id).toBe(1);
    }
  });
});
