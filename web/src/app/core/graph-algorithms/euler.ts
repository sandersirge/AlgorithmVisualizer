// Euler paths and circuits (every edge exactly once) with Hierholzer's algorithm
// (src/core/graph_algorithms/euler.cpp)
import { CallRange } from '../call-stack';
import { Graph } from '../graph';
import { EdgeMark, GraphTracer, NodeMark } from '../graph-state';
import { Arc } from '../search-space';
import { Components, GraphAlgorithm, Run, complexity } from './common';
import { incidentArcs } from './connectivity';

/** " A C F" */
function nodeNames(nodes: number[]): string {
  return nodes.map((v) => ' ' + Graph.nodeName(v)).join('');
}

interface WalkFrame {
  node: number;
  inEdge: number; // the edge that led here, -1 at the start
  returned: boolean; // a call from here has returned (a further edge starts a detour)
}

/**
 * First the degree test, then the walk. walk(v) leaves v by unused edges until it is stuck, and the
 * tour is the order in which the calls return, backwards. A node that still has unused edges after a
 * call returned starts a detour: a closed walk that is spliced into the tour at that node.
 * label = unused edges left at the node (out-edges on a directed graph).
 */
function* hierholzer(t: GraphTracer, g: Graph): Run {
  const n = g.nodeCount();
  const m = g.edgeCount();
  if (m === 0) {
    yield t.message('No edges: there is nothing to walk', 0);
    return;
  }
  const directed = g.directed();
  // The edges each node can leave by: all its edges, or only the outgoing ones when directed
  const arcs: Arc[][] = [];
  const left: number[] = [];
  const inDegree = new Array<number>(n).fill(0);
  for (let v = 0; v < n; v++) {
    arcs.push(directed ? g.neighbors(v) : incidentArcs(g, v));
    left.push(arcs[v].length);
  }
  for (const edge of g.edges()) inDegree[edge.to]++;
  const line = directed ? 1 : 0;
  for (let v = 0; v < n; v++) {
    if (left[v] > 0) yield t.label(v, left[v], line);
  }
  // The nodes whose degree breaks the rule: odd (undirected) or out - in != 0 (directed)
  const unbalanced: number[] = [];
  let start = -1;
  let end = -1;
  let possible = false;
  if (!directed) {
    for (let v = 0; v < n; v++) if (left[v] % 2 !== 0) unbalanced.push(v);
    if (unbalanced.length === 2) {
      const swap = g.start() === unbalanced[1]; // start at the start node when it is one of the two
      start = unbalanced[swap ? 1 : 0];
      end = unbalanced[swap ? 0 : 1];
    }
    possible = unbalanced.length === 0 || unbalanced.length === 2;
  } else {
    let plus = 0;
    let minus = 0;
    for (let v = 0; v < n; v++) {
      const d = left[v] - inDegree[v];
      if (d !== 0) unbalanced.push(v);
      if (d === 1) {
        plus++;
        start = v;
      } else if (d === -1) {
        minus++;
        end = v;
      }
    }
    possible = unbalanced.length === 0 || (unbalanced.length === 2 && plus === 1 && minus === 1);
  }
  for (const v of unbalanced) yield t.mark(v, NodeMark.Path, line);
  if (!possible) {
    yield t.message(
      directed
        ? 'Out - in is not 0 at' +
            nodeNames(unbalanced) +
            ': an Euler walk needs 0 everywhere, or +1 at one node and -1 at another'
        : `${unbalanced.length} nodes have an odd degree (` +
            nodeNames(unbalanced).substring(1) +
            '): an Euler walk needs 0 or 2',
      line,
    );
    return;
  }
  if (unbalanced.length === 0) {
    yield t.message(
      directed
        ? 'In-degree = out-degree everywhere: look for an Euler circuit'
        : 'Every degree is even: look for an Euler circuit',
      line,
    );
  } else {
    yield t.message(
      (directed
        ? 'One more edge out of ' + Graph.nodeName(start) + ', one more into ' + Graph.nodeName(end)
        : 'Odd degree at ' + Graph.nodeName(start) + ' and ' + Graph.nodeName(end)) +
        ': an Euler path from ' +
        Graph.nodeName(start) +
        ' to ' +
        Graph.nodeName(end),
      line,
    );
  }
  // All edges in one part (directions ignored)
  const hasEdges = (v: number): boolean => left[v] > 0 || inDegree[v] > 0;
  const parts = new Components(n);
  const moved: number[] = [];
  for (const edge of g.edges()) parts.merge(edge.from, edge.to, moved);
  const roots: number[] = [];
  for (let v = 0; v < n; v++) {
    if (hasEdges(v) && !roots.includes(parts.find(v))) roots.push(parts.find(v));
  }
  if (roots.length > 1) {
    yield t.message(`The edges lie in ${roots.length} separate parts: no Euler walk`, 2);
    return;
  }
  if (start < 0) {
    start = left[g.start()] > 0 ? g.start() : -1;
    for (let v = 0; v < n && start < 0; v++) if (left[v] > 0) start = v;
  }

  const frames: WalkFrame[] = [];
  const used = new Array<boolean>(m).fill(false);
  const nextArc = new Array<number>(n).fill(0);
  const onStack = new Array<number>(n).fill(0);
  const tour: number[] = [];
  t.beginStep();
  yield t.call(0, start, -1, -1, 3);
  frames.push({ node: start, inEdge: -1, returned: false });
  onStack[start]++;
  yield t.mark(start, NodeMark.Frontier, 4);
  while (frames.length > 0) {
    const top = frames[frames.length - 1];
    const v = top.node;
    const list = arcs[v];
    while (nextArc[v] < list.length && used[list[nextArc[v]].edge]) nextArc[v]++;
    if (nextArc[v] < list.length) {
      const arc = list[nextArc[v]++];
      const w = arc.to;
      used[arc.edge] = true;
      t.beginStep();
      if (top.returned) {
        top.returned = false;
        yield t.message(
          Graph.nodeName(v) +
            ' still has unused edges: the closed detour from here is spliced into the tour at ' +
            Graph.nodeName(v),
          4,
        );
      }
      yield t.markEdge(arc.edge, EdgeMark.Candidate, 5);
      yield t.label(v, --left[v], 5);
      if (!directed) yield t.label(w, --left[w], 5);
      yield t.call(0, w, -1, -1, 5);
      frames.push({ node: w, inEdge: arc.edge, returned: false });
      onStack[w]++;
      if (t.markOf(w) !== NodeMark.Frontier) yield t.mark(w, NodeMark.Frontier, 4);
      continue;
    }
    // v is stuck: it goes to the front of the tour
    frames.pop();
    tour.push(v);
    if (--onStack[v] === 0) yield t.mark(v, NodeMark.Visited, 6);
    if (top.inEdge >= 0) yield t.markEdge(top.inEdge, EdgeMark.Tree, 6);
    yield t.ret(frames.length === 0 ? 3 : 5);
    if (frames.length > 0) frames[frames.length - 1].returned = true;
  }
  tour.reverse();
  t.path = tour;
  yield t.message(
    (tour[0] === tour[tour.length - 1] ? 'Euler circuit:' : 'Euler path:') + nodeNames(tour),
    3,
  );
}

export const eulerAlgorithms: GraphAlgorithm[] = [
  {
    id: 'hierholzer',
    name: 'Euler path (Hierholzer)',
    family: 'Walks and tours',
    description:
      'Walks every edge exactly once. That works when all degrees are even (a circuit) or exactly two are odd (a path between them), and all edges are in one part; on a directed graph in = out everywhere, or one node has one more edge out and another one more in. The walk leaves each node by an unused edge until it is stuck; the tour is read off backwards as the calls return, and a node with edges left starts a detour that is spliced into the tour there.',
    pseudocode: [
      'degrees: all even = circuit, two odd = path from one to the other',
      '  directed: out - in = 0 everywhere, or +1 at the start and -1 at the end',
      'all edges must be in one connected part',
      'walk(start); the tour is read backwards',
      'walk(v): while v has an unused edge (v, w):',
      '    use the edge; walk(w)',
      '  v is stuck: put v at the front of the tour',
    ],
    complexity: complexity('O(V + E)', 'O(V + E)'),
    labelName: 'left',
    stepUnit: 'edge',
    calls: [{ name: 'walk', params: ['v'], nodeParams: 1, range: CallRange.None }],
    run: hierholzer,
  },
];
