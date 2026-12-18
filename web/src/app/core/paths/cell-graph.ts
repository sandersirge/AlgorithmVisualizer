// Graph algorithms on the grid's cells (GridGraph): minimum spanning trees and connected components
// (src/core/paths/cell_graph.cpp). The graph view's algorithms take a Graph of at most 200 nodes, so
// these are their own versions for thousands of cells; the union-find is the graph algorithms'
// Components.
import { Components } from '../graph-algorithms/common';
import { EdgeMark, GraphTracer, NodeMark } from '../graph-state';
import { Grid } from '../grid';
import { GridGraph } from '../grid-graph';
import { SearchProblem } from '../search-space';
import { MinHeap, Optimality, PathAlgorithm, Run } from './common';

const cellText = (grid: Grid, cell: number): string => `(${grid.xOf(cell)}, ${grid.yOf(cell)})`;

/** Costs are shown divided by 10, as everywhere on the grid */
const costText = (cost: number): string => `${Math.trunc(cost / 10)}.${cost % 10}`;

/** The grid's cell graph, if the run can use it: it needs the grid, and a tracer with its edges */
function cellGraphFor(t: GraphTracer, p: SearchProblem): GridGraph | null {
  if (!p.grid) return null;
  const g = new GridGraph(p.grid);
  return t.state.edgeMarks.length === g.edgeCount() ? g : null;
}

/** The cheaper of two edges, ties by id, so every algorithm picks the same tree */
function lighter(g: GridGraph, a: number, b: number): boolean {
  const wa = g.edge(a).weight;
  const wb = g.edge(b).weight;
  return wa < wb || (wa === wb && a < b);
}

function* forestDone(t: GraphTracer, g: GridGraph, trees: number, line: number): Run {
  let total = 0;
  for (let e = 0; e < g.edgeCount(); e++) {
    if (t.edgeMarkOf(e) === EdgeMark.Tree) total += g.edge(e).weight;
  }
  t.beginStep();
  yield t.message(
    trees <= 1
      ? `Spanning tree complete: weight ${costText(total)}`
      : `Spanning forest of ${trees} trees (the open cells are not connected): weight ${costText(total)}`,
    line,
  );
}

function* gridPrim(t: GraphTracer, p: SearchProblem): Run {
  const g = cellGraphFor(t, p);
  if (!g || !p.grid) {
    yield t.message('Needs the grid and its cell graph', -1);
    return;
  }
  const grid = p.grid;
  const n = g.nodeCount();
  const inTree = new Uint8Array(n);
  const queue = new MinHeap(); // (weight, edge)
  // Start at the start cell, then at every open cell not reached yet (a forest for split grids)
  const roots = [p.start, ...Array.from({ length: n }, (_, i) => i)];
  let trees = 0;
  for (const root of roots) {
    if (grid.isWall(root) || inTree[root]) continue;
    trees++;
    t.beginStep();
    if (root !== p.start)
      yield t.message(`Not connected: start a new tree at ${cellText(grid, root)}`, 0);
    inTree[root] = 1;
    yield t.reach(root, -1, 0, 0, NodeMark.Visited);
    for (const e of g.incident(root)) {
      yield t.markEdge(e, EdgeMark.Candidate, 0);
      queue.push(g.edge(e).weight, e);
    }
    while (!queue.empty) {
      const [w, e] = queue.pop();
      t.beginStep();
      const edge = g.edge(e);
      const aIn = inTree[edge.a];
      const bIn = inTree[edge.b];
      if (aIn && bIn) {
        yield t.markEdge(e, EdgeMark.Rejected, 3);
        continue;
      }
      const u = aIn ? edge.a : edge.b;
      const v = g.other(e, u);
      yield t.markEdge(e, EdgeMark.Tree, 4);
      inTree[v] = 1;
      yield t.reach(v, u, w, 4, NodeMark.Visited);
      for (const next of g.incident(v)) {
        if (!inTree[g.other(next, v)]) {
          yield t.markEdge(next, EdgeMark.Candidate, 5);
          queue.push(g.edge(next).weight, next);
        }
      }
    }
  }
  yield* forestDone(t, g, trees, 1);
}

/** A merge recolours the cells that changed component; the remaining root gets its colour first */
function* recolour(t: GraphTracer, root: number, moved: number[], line: number): Run {
  if (t.groupOf(root) === -1) yield t.group(root, root, line);
  for (const node of [...moved]) yield t.group(node, root, line);
}

function* gridKruskal(t: GraphTracer, p: SearchProblem): Run {
  const g = cellGraphFor(t, p);
  if (!g) {
    yield t.message('Needs the grid and its cell graph', -1);
    return;
  }
  const order = Array.from({ length: g.edgeCount() }, (_, i) => i);
  order.sort((a, b) => g.edge(a).weight - g.edge(b).weight || a - b);
  t.beginStep();
  yield t.message(`Sorted ${order.length} edges by weight; every cell is its own component`, 0);
  const components = new Components(g.nodeCount());
  const moved: number[] = []; // the cells of the last merge (filled by Components.merge)
  let trees = g.openCells;
  for (const e of order) {
    if (trees === 1) break; // a spanning tree of V cells has V - 1 edges
    const edge = g.edge(e);
    t.beginStep();
    yield t.markEdge(e, EdgeMark.Candidate, 2);
    if (components.find(edge.a) !== components.find(edge.b)) {
      yield t.markEdge(e, EdgeMark.Tree, 3);
      const root = components.merge(edge.a, edge.b, moved);
      yield* recolour(t, root, moved, 3);
      trees--;
    } else {
      yield t.markEdge(e, EdgeMark.Rejected, 4);
    }
  }
  yield* forestDone(t, g, trees, 1);
}

function* gridBoruvka(t: GraphTracer, p: SearchProblem): Run {
  const g = cellGraphFor(t, p);
  if (!g) {
    yield t.message('Needs the grid and its cell graph', -1);
    return;
  }
  const n = g.nodeCount();
  const components = new Components(n);
  const moved: number[] = []; // the cells of the last merge (filled by Components.merge)
  let trees = g.openCells;
  for (let round = 1; trees > 1; round++) {
    t.beginStep();
    yield t.message(`Round ${round}: ${trees} components`, 1);
    // The cheapest edge leaving each component
    const cheapest = new Int32Array(n).fill(-1);
    for (let e = 0; e < g.edgeCount(); e++) {
      const a = components.find(g.edge(e).a);
      const b = components.find(g.edge(e).b);
      if (a === b) continue;
      for (const c of [a, b]) {
        if (cheapest[c] === -1 || lighter(g, e, cheapest[c])) cheapest[c] = e;
      }
    }
    for (let c = 0; c < n; c++) {
      const e = cheapest[c];
      if (e !== -1 && t.edgeMarkOf(e) !== EdgeMark.Candidate)
        yield t.markEdge(e, EdgeMark.Candidate, 2);
    }
    let merged = false;
    for (let c = 0; c < n; c++) {
      const e = cheapest[c];
      if (e === -1) continue;
      const edge = g.edge(e);
      if (components.find(edge.a) !== components.find(edge.b)) {
        yield t.markEdge(e, EdgeMark.Tree, 3);
        const root = components.merge(edge.a, edge.b, moved);
        yield* recolour(t, root, moved, 4);
        trees--;
        merged = true;
      }
    }
    if (!merged) break; // no edge leaves any component: the rest are not connected
  }
  yield* forestDone(t, g, trees, 1);
}

/** Breadth-first flood fills: each component gets its number as its group, the fill its tree edges */
function* gridComponents(t: GraphTracer, p: SearchProblem): Run {
  const g = cellGraphFor(t, p);
  if (!g || !p.grid) {
    yield t.message('Needs the grid and its cell graph', -1);
    return;
  }
  const grid = p.grid;
  const n = g.nodeCount();
  const roots = [p.start, ...Array.from({ length: n }, (_, i) => i)];
  let count = 0;
  for (const root of roots) {
    if (grid.isWall(root) || t.groupOf(root) !== -1) continue;
    const k = count++;
    t.beginStep();
    yield t.message(`Component ${k + 1} starts at ${cellText(grid, root)}`, 1);
    yield t.group(root, k, 1);
    yield t.mark(root, NodeMark.Frontier, 1);
    const queue = [root];
    for (let head = 0; head < queue.length; head++) {
      const u = queue[head];
      yield t.mark(u, NodeMark.Visited, 2);
      for (const e of g.incident(u)) {
        const v = g.other(e, u);
        if (t.groupOf(v) === -1) {
          yield t.group(v, k, 3);
          yield t.mark(v, NodeMark.Frontier, 3);
          yield t.markEdge(e, EdgeMark.Tree, 3);
          queue.push(v);
        }
      }
    }
    yield t.message(`Component ${k + 1}: ${queue.length} cells`, 4);
  }
  t.beginStep();
  yield t.message(
    count === 1
      ? 'Done: the open cells form 1 component'
      : `Done: the open cells form ${count} components`,
    5,
  );
}

const FAMILY = 'Graph algorithms on the grid';

/** The grid tab's family "Graph algorithms on the grid" */
export const CELL_GRAPH_ALGORITHMS: PathAlgorithm[] = [
  {
    id: 'grid_prim',
    name: 'Prim (spanning tree)',
    family: FAMILY,
    description:
      "The open cells as a graph: an edge between neighbouring cells, weighing the move (the mean of both cells' weights). Prim grows one minimum spanning tree from the start, always adding the cheapest edge (from a priority queue of candidates) that reaches a new cell; a new tree starts in every part the first cannot reach.",
    pseudocode: [
      'tree = {start}; queue = edges of start',
      'while the queue is not empty:',
      '  e = the cheapest edge in the queue',
      '  if both ends are in the tree: drop e',
      '  else: add e and its new cell v to the tree',
      '    queue the edges from v to cells outside',
    ],
    time: 'O(E log V)',
    space: 'O(E)',
    optimality: Optimality.None,
    gridOnly: true,
    cellGraph: true,
    stepUnit: 'edge',
    run: gridPrim,
  },
  {
    id: 'grid_kruskal',
    name: 'Kruskal (spanning tree)',
    family: FAMILY,
    description:
      'The open cells as a graph (edges between neighbours, weighing the move). Kruskal takes the edges from cheapest to most expensive and keeps one when it joins two different components (colours), using union-find; an edge inside one component would close a cycle. On an unweighted grid all straight edges cost the same, so it fills in index order.',
    pseudocode: [
      'sort the edges by weight',
      'every cell is its own component',
      'for each edge (u, v):',
      '  if u and v are in different components: keep it, merge them',
      '  else: drop it (it would close a cycle)',
    ],
    time: 'O(E log E)',
    space: 'O(V)',
    optimality: Optimality.None,
    gridOnly: true,
    cellGraph: true,
    stepUnit: 'edge',
    run: gridKruskal,
  },
  {
    id: 'grid_boruvka',
    name: 'Boruvka (spanning tree)',
    family: FAMILY,
    description:
      'The open cells as a graph (edges between neighbours, weighing the move). In each round every component (colour) picks its cheapest outgoing edge and all of them are added at once, so the number of components at least halves per round: few rounds even on thousands of cells.',
    pseudocode: [
      'every cell is its own component',
      'while there is more than one component:',
      '  for each component: find its cheapest outgoing edge',
      '  add all those edges',
      '  merge the components they connect',
    ],
    time: 'O(E log V)',
    space: 'O(V)',
    optimality: Optimality.None,
    gridOnly: true,
    cellGraph: true,
    stepUnit: 'round',
    run: gridBoruvka,
  },
  {
    id: 'grid_components',
    name: 'Connected components',
    family: FAMILY,
    description:
      "Which open cells can reach each other: a breadth-first flood fill from every cell that has no component yet (the start's first) gives each region its own colour. The fill's tree edges are drawn. Walls cut the grid into regions (a diagonal move never joins two: it needs both cells beside it open).",
    pseudocode: [
      'for each open cell without a component (the start first):',
      '  new component k: label the cell, queue it',
      '  while the queue is not empty: u = pop',
      '    each unlabelled neighbour v: label it k, queue it (tree edge)',
      '  the component is complete',
      'done: the number of components',
    ],
    time: 'O(V + E)',
    space: 'O(V)',
    optimality: Optimality.None,
    gridOnly: true,
    cellGraph: true,
    stepUnit: 'component',
    run: gridComponents,
  },
];
