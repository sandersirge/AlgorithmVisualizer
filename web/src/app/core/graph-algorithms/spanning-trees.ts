// Minimum spanning trees (forests when the graph is not connected). Edges count as undirected.
import { Graph } from '../graph';
import { EdgeMark, GraphTracer, NodeMark } from '../graph-state';
import { Components, GraphAlgorithm, GraphKind, MinHeap, Run, complexity } from './common';

/** The cheaper of two edges, ties by id, so every algorithm picks the same tree */
function lighter(g: Graph, a: number, b: number): boolean {
  const wa = g.edges()[a].weight;
  const wb = g.edges()[b].weight;
  return wa < wb || (wa === wb && a < b);
}

function* prim(t: GraphTracer, g: Graph): Run {
  const n = g.nodeCount();
  if (n === 0) return;
  const inTree = new Array<boolean>(n).fill(false);
  const queue = new MinHeap(); // (weight, edge)
  const other = (edge: number, node: number): number => {
    const e = g.edges()[edge];
    return e.from === node ? e.to : e.from;
  };
  // Edges are undirected here: both ends' incident edges
  const incident = (node: number): number[] => {
    const result: number[] = [];
    for (let e = 0; e < g.edgeCount(); e++) {
      if (g.edges()[e].from === node || g.edges()[e].to === node) result.push(e);
    }
    return result;
  };
  // Start at the start node, then at every node not reached yet (a forest for split graphs)
  const roots = [g.start()];
  for (let v = 0; v < n; v++) roots.push(v);
  for (const root of roots) {
    if (inTree[root]) continue;
    if (root !== g.start())
      yield t.message('Not connected: start a new tree at ' + Graph.nodeName(root), 0);
    inTree[root] = true;
    yield t.reach(root, -1, 0, 0, NodeMark.Visited);
    for (const e of incident(root)) {
      yield t.markEdge(e, EdgeMark.Candidate, 0);
      queue.push(g.edges()[e].weight, e);
    }
    while (!queue.empty()) {
      const [w, e] = queue.pop();
      t.beginStep();
      const edge = g.edges()[e];
      const fromIn = inTree[edge.from];
      const toIn = inTree[edge.to];
      if (fromIn && toIn) {
        yield t.markEdge(e, EdgeMark.Rejected, 3);
        continue;
      }
      const u = fromIn ? edge.from : edge.to;
      const v = other(e, u);
      yield t.markEdge(e, EdgeMark.Tree, 4);
      inTree[v] = true;
      yield t.reach(v, u, w, 4, NodeMark.Visited);
      for (const next of incident(v)) {
        if (!inTree[other(next, v)]) {
          yield t.markEdge(next, EdgeMark.Candidate, 5);
          queue.push(g.edges()[next].weight, next);
        }
      }
    }
  }
  let total = 0;
  for (let e = 0; e < g.edgeCount(); e++) {
    total += t.edgeMarkOf(e) === EdgeMark.Tree ? g.edges()[e].weight : 0;
  }
  yield t.message(`Spanning tree complete: weight ${total}`, 1);
}

/** Recolours the nodes whose component changed */
function* recolour(t: GraphTracer, root: number, moved: number[], line: number): Run {
  for (const node of moved) yield t.group(node, root, line);
}

function* kruskal(t: GraphTracer, g: Graph): Run {
  const n = g.nodeCount();
  const order = Array.from({ length: g.edgeCount() }, (_, i) => i);
  order.sort((a, b) => (lighter(g, a, b) ? -1 : lighter(g, b, a) ? 1 : 0));
  yield t.message(`Sorted ${order.length} edges by weight`, 0);
  const components = new Components(n);
  const moved: number[] = []; // the nodes of the last merge (filled by Components.merge)
  for (let v = 0; v < n; v++) yield t.group(v, v, 1);
  let accepted = 0;
  for (const e of order) {
    if (accepted === n - 1) break; // a spanning tree has V - 1 edges
    const edge = g.edges()[e];
    t.beginStep();
    yield t.markEdge(e, EdgeMark.Candidate, 2);
    if (components.find(edge.from) !== components.find(edge.to)) {
      yield t.markEdge(e, EdgeMark.Tree, 3);
      const root = components.merge(edge.from, edge.to, moved);
      yield* recolour(t, root, [...moved], 3);
      accepted++;
    } else {
      yield t.markEdge(e, EdgeMark.Rejected, 4);
    }
  }
}

function* boruvka(t: GraphTracer, g: Graph): Run {
  const n = g.nodeCount();
  const components = new Components(n);
  const moved: number[] = []; // the nodes of the last merge (filled by Components.merge)
  for (let v = 0; v < n; v++) yield t.group(v, v, 0);
  for (let round = 1; components.count() > 1; round++) {
    t.beginStep();
    yield t.message(`Round ${round}: ${components.count()} components`, 1);
    // The cheapest edge leaving each component
    const cheapest = new Array<number>(n).fill(-1);
    for (let e = 0; e < g.edgeCount(); e++) {
      const edge = g.edges()[e];
      const a = components.find(edge.from);
      const b = components.find(edge.to);
      if (a === b) continue;
      for (const c of [a, b]) {
        if (cheapest[c] === -1 || lighter(g, e, cheapest[c])) cheapest[c] = e;
      }
    }
    let merged = false;
    for (let c = 0; c < n; c++) {
      const e = cheapest[c];
      if (e !== -1 && t.edgeMarkOf(e) !== EdgeMark.Candidate)
        yield t.markEdge(e, EdgeMark.Candidate, 2);
    }
    for (let c = 0; c < n; c++) {
      const e = cheapest[c];
      if (e === -1) continue;
      const edge = g.edges()[e];
      if (components.find(edge.from) !== components.find(edge.to)) {
        yield t.markEdge(e, EdgeMark.Tree, 3);
        const root = components.merge(edge.from, edge.to, moved);
        yield* recolour(t, root, [...moved], 4);
        merged = true;
      }
    }
    if (!merged) {
      yield t.message('No edge leaves any component: the graph is not connected (a forest)', 1);
      break;
    }
  }
}

export const spanningTreeAlgorithms: GraphAlgorithm[] = [
  {
    id: 'prim',
    name: 'Prim',
    family: 'Minimum spanning tree',
    description:
      'Grows one tree from the start node: always adds the cheapest edge (from a priority queue of candidate edges) that connects the tree to a new node. Edges whose ends are both in the tree by the time they come up are dropped.',
    pseudocode: [
      'tree = {start}; queue = edges of start',
      'while the queue is not empty:',
      '  e = the cheapest edge in the queue',
      '  if both ends are in the tree: drop e',
      '  else: add e and its new node v to the tree',
      '    queue the edges from v to nodes outside',
    ],
    complexity: complexity('O(E log V)', 'O(E)'),
    kind: GraphKind.Undirected,
    distanceName: 'key',
    stepUnit: 'edge',
    run: prim,
  },
  {
    id: 'kruskal',
    name: 'Kruskal',
    family: 'Minimum spanning tree',
    description:
      'Takes the edges from cheapest to most expensive and keeps an edge when it joins two different components (node colours), using union-find. An edge inside one component would close a cycle and is dropped.',
    pseudocode: [
      'sort the edges by weight',
      'every node is its own component',
      'for each edge (u, v):',
      '  if u and v are in different components: keep it, merge them',
      '  else: drop it (it would close a cycle)',
    ],
    complexity: complexity('O(E log E)', 'O(V)'),
    kind: GraphKind.Undirected,
    stepUnit: 'edge',
    run: kruskal,
  },
  {
    id: 'boruvka',
    name: 'Boruvka',
    family: 'Minimum spanning tree',
    description:
      'Works in rounds: every component (colour) picks its cheapest outgoing edge at the same time, and all those edges are added. The number of components at least halves each round, which makes it easy to run in parallel.',
    pseudocode: [
      'every node is its own component',
      'while there is more than one component:',
      '  for each component: find its cheapest outgoing edge',
      '  add all those edges',
      '  merge the components they connect',
    ],
    complexity: complexity('O(E log V)', 'O(V)'),
    kind: GraphKind.Undirected,
    stepUnit: 'round',
    run: boruvka,
  },
];
