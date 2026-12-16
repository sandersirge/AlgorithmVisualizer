// Connectivity: Kosaraju's strongly connected components (next to Tarjan's), articulation points and
// bridges (src/core/graph_algorithms/connectivity.cpp)
import { CallRange } from '../call-stack';
import { Event } from '../event';
import { Graph } from '../graph';
import { EdgeMark, GraphTracer, INF_DISTANCE, NodeMark } from '../graph-state';
import { Arc } from '../search-space';
import { GraphAlgorithm, GraphKind, Run, complexity } from './common';

/**
 * The edges at a node in both directions, in edge order: for algorithms that treat every edge as
 * undirected (on a directed graph, A -> B and B -> A are then two parallel edges)
 */
export function incidentArcs(g: Graph, node: number): Arc[] {
  const out: Arc[] = [];
  g.edges().forEach((edge, e) => {
    if (edge.from === node) out.push({ to: edge.to, cost: edge.weight, edge: e });
    else if (edge.to === node) out.push({ to: edge.from, cost: edge.weight, edge: e });
  });
  return out;
}

interface DfsFrame {
  node: number;
  parentEdge: number; // the edge the search came through, -1 at a root
  arcs: Arc[];
  next: number;
}

/**
 * Two depth-first searches with explicit stacks. The first finishes the nodes (label = finish
 * number); the second walks the reversed edges from the node finished last, and everything it reaches
 * that has no component yet is one component (group). The edges it uses are marked.
 */
function* kosaraju(t: GraphTracer, g: Graph): Run {
  const n = g.nodeCount();
  const seen = new Array<boolean>(n).fill(false);
  const order: number[] = []; // finishing order
  for (let root = 0; root < n; root++) {
    if (seen[root]) continue;
    const frames: DfsFrame[] = [];
    const enter = (v: number): void => {
      frames.push({ node: v, parentEdge: -1, arcs: g.neighbors(v), next: 0 });
      seen[v] = true;
    };
    t.beginStep();
    yield t.call(0, root, -1, -1, 0);
    enter(root);
    yield t.mark(root, NodeMark.Frontier, 1);
    while (frames.length > 0) {
      const top = frames[frames.length - 1];
      if (top.next < top.arcs.length) {
        const w = top.arcs[top.next++].to;
        if (!seen[w]) {
          t.beginStep();
          yield t.call(0, w, -1, -1, 1);
          enter(w);
          yield t.mark(w, NodeMark.Frontier, 1);
        }
        continue;
      }
      const v = top.node;
      frames.pop();
      order.push(v);
      yield t.label(v, order.length, 2);
      yield t.mark(v, NodeMark.Visited, 2);
      yield t.ret(frames.length === 0 ? 0 : 1);
    }
  }
  yield t.message(
    'Second pass: follow the edges backwards, starting with the last node finished',
    3,
  );
  let components = 0;
  for (let i = order.length - 1; i >= 0; i--) {
    const root = order[i];
    if (t.groupOf(root) >= 0) continue;
    const frames: DfsFrame[] = [];
    const enter = (v: number): void => {
      frames.push({ node: v, parentEdge: -1, arcs: g.predecessors(v), next: 0 });
    };
    t.beginStep();
    yield t.call(1, root, components, -1, 4);
    enter(root);
    yield t.group(root, components, 5);
    while (frames.length > 0) {
      const top = frames[frames.length - 1];
      if (top.next < top.arcs.length) {
        const arc = top.arcs[top.next++];
        if (t.groupOf(arc.to) < 0) {
          t.beginStep();
          yield t.markEdge(arc.edge, EdgeMark.Tree, 6);
          yield t.call(1, arc.to, components, -1, 6);
          enter(arc.to);
          yield t.group(arc.to, components, 5);
        }
        continue;
      }
      frames.pop();
      yield t.ret(frames.length === 0 ? 4 : 6);
    }
    components++;
  }
  yield t.message(`${components} strongly connected components`, 4);
}

/**
 * Tarjan's low-link search on the undirected graph. distance = discovery index, label = low-link.
 * Cut vertices get the Path mark, bridges the Tree edge mark; the other DFS tree edges go back to
 * None when their child returns.
 */
function* articulation(t: GraphTracer, g: Graph): Run {
  const n = g.nodeCount();
  const cut = new Array<boolean>(n).fill(false);
  let counter = 0;
  const disc = (v: number): number => t.distanceOf(v);
  const low = (v: number): number => t.labelOf(v);
  for (let root = 0; root < n; root++) {
    if (disc(root) < INF_DISTANCE) continue;
    const frames: DfsFrame[] = [];
    let children = 0; // DFS children of the root
    const enter = (v: number, parent: number, edge: number): Event => {
      frames.push({ node: v, parentEdge: edge, arcs: incidentArcs(g, v), next: 0 });
      return t.reach(v, parent, counter, 1);
    };
    t.beginStep();
    yield t.call(0, root, -1, -1, 0);
    yield enter(root, -1, -1);
    yield t.label(root, counter++, 1);
    while (frames.length > 0) {
      const top = frames[frames.length - 1];
      const v = top.node;
      if (top.next < top.arcs.length) {
        const arc = top.arcs[top.next++];
        // Not back along the same edge (a parallel edge does count)
        if (arc.edge === top.parentEdge) continue;
        const w = arc.to;
        if (disc(w) >= INF_DISTANCE) {
          children += frames.length === 1 ? 1 : 0;
          t.beginStep();
          yield t.markEdge(arc.edge, EdgeMark.Candidate, 3);
          yield t.call(0, w, -1, -1, 3);
          yield enter(w, v, arc.edge);
          yield t.label(w, counter++, 1);
        } else if (disc(w) < low(v)) {
          yield t.label(v, disc(w), 6);
        }
        continue;
      }
      // All edges of v done
      const parentEdge = top.parentEdge;
      frames.pop();
      if (frames.length === 0) {
        cut[v] = children >= 2;
        yield t.mark(v, cut[v] ? NodeMark.Path : NodeMark.Visited, 7);
        yield t.ret(0);
        continue;
      }
      if (!cut[v]) yield t.mark(v, NodeMark.Visited, 2);
      yield t.ret(3);
      const parent = frames[frames.length - 1].node;
      if (low(v) < low(parent)) yield t.label(parent, low(v), 3);
      if (low(v) > disc(parent)) yield t.markEdge(parentEdge, EdgeMark.Tree, 4);
      else yield t.markEdge(parentEdge, EdgeMark.None, 3);
      if (low(v) >= disc(parent) && frames.length > 1 && !cut[parent]) {
        cut[parent] = true;
        yield t.mark(parent, NodeMark.Path, 5);
      }
    }
  }
  let cuts = '';
  let cutCount = 0;
  for (let v = 0; v < n; v++) {
    if (cut[v]) {
      cuts += ' ' + Graph.nodeName(v);
      cutCount++;
    }
  }
  let bridges = '';
  let bridgeCount = 0;
  for (let e = 0; e < g.edgeCount(); e++) {
    if (t.edgeMarkOf(e) === EdgeMark.Tree) {
      const edge = g.edges()[e];
      bridges += ' ' + Graph.nodeName(edge.from) + '-' + Graph.nodeName(edge.to);
      bridgeCount++;
    }
  }
  yield t.message(
    `${cutCount} cut vertices` +
      (cutCount > 0 ? ':' + cuts : '') +
      `, ${bridgeCount} bridges` +
      (bridgeCount > 0 ? ':' + bridges : ''),
    7,
  );
}

export const connectivityAlgorithms: GraphAlgorithm[] = [
  {
    id: 'kosaraju',
    name: 'Kosaraju SCC',
    family: 'Directed graphs',
    description:
      'Finds the strongly connected components with two depth-first searches. The first only records the order in which nodes finish (shown on the node). The second follows the edges backwards, starting from the node that finished last: everything it reaches without a component yet is one component (one colour).',
    pseudocode: [
      'for each node not marked: dfs1(v)',
      'dfs1(v): mark v; for each edge v -> w: if w not marked: dfs1(w)',
      '  v is finished: append it to the order',
      'for each node v from the last finished to the first:',
      '  if v has no component: dfs2(v, c); c = c + 1',
      'dfs2(v, c): component[v] = c',
      '  for each edge w -> v (backwards): if w has no component: dfs2(w, c)',
    ],
    complexity: complexity('O(V + E)', 'O(V)'),
    labelName: 'finish',
    stepUnit: 'visit',
    calls: [
      { name: 'dfs1', params: ['v'], nodeParams: 1, range: CallRange.None },
      { name: 'dfs2', params: ['v', 'c'], nodeParams: 1, range: CallRange.None },
    ],
    run: kosaraju,
  },
  {
    id: 'articulation',
    name: 'Articulation points and bridges',
    family: 'Connectivity',
    description:
      'Finds the nodes (cut vertices) and edges (bridges) whose removal splits the graph, in one depth-first search. Each node gets a discovery index and a low-link: the smallest index its subtree reaches with one edge that is not the tree edge it came through. A child that cannot reach above its parent makes the parent a cut vertex; one that cannot even reach the parent makes the edge between them a bridge.',
    pseudocode: [
      'for each node not visited: visit(v, none)',
      'visit(v, p): disc[v] = low[v] = counter++',
      '  for each edge e = (v, w) other than p:',
      '    if w not visited: visit(w, e); low[v] = min(low[v], low[w])',
      '      if low[w] > disc[v]: e is a bridge',
      '      if low[w] >= disc[v] and v is not a root: v is a cut vertex',
      '    else: low[v] = min(low[v], disc[w])',
      'a root is a cut vertex when it has two or more children',
    ],
    complexity: complexity('O(V + E)', 'O(V)'),
    kind: GraphKind.Undirected,
    distanceName: 'disc',
    labelName: 'low',
    stepUnit: 'visit',
    calls: [{ name: 'visit', params: ['v'], nodeParams: 1, range: CallRange.None }],
    run: articulation,
  },
];
