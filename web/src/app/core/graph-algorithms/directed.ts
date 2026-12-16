// Algorithms about the direction of edges: topological order and strongly connected components
import { CallRange } from '../call-stack';
import { Event } from '../event';
import { Graph } from '../graph';
import { GraphTracer, INF_DISTANCE, NodeMark, EdgeMark } from '../graph-state';
import { Arc } from '../search-space';
import { GraphAlgorithm, GraphKind, Run, complexity } from './common';

function* topologicalSort(t: GraphTracer, g: Graph): Run {
  if (!g.directed()) {
    yield t.message('A topological order needs a directed graph: tick "Directed"', 0);
    return;
  }
  const n = g.nodeCount();
  const inDegree = new Array<number>(n).fill(0);
  for (const edge of g.edges()) inDegree[edge.to]++;
  for (let v = 0; v < n; v++) yield t.label(v, inDegree[v], 0);
  const queue: number[] = [];
  for (let v = 0; v < n; v++) {
    if (inDegree[v] === 0) {
      yield t.mark(v, NodeMark.Frontier, 1);
      queue.push(v);
    }
  }
  const order: number[] = [];
  while (queue.length > 0) {
    const u = queue.shift()!;
    t.beginStep();
    yield t.reach(u, -1, order.length + 1, 3, NodeMark.Visited);
    order.push(u);
    for (const arc of g.neighbors(u)) {
      yield t.markEdge(arc.edge, EdgeMark.Tree, 4);
      inDegree[arc.to]--;
      yield t.label(arc.to, inDegree[arc.to], 4);
      if (inDegree[arc.to] === 0) {
        yield t.mark(arc.to, NodeMark.Frontier, 4);
        queue.push(arc.to);
      }
    }
  }
  t.path = order;
  if (order.length < n) {
    yield t.message(
      `${n - order.length} nodes never reached in-degree 0: the graph has a cycle`,
      5,
    );
  } else {
    yield t.message('Order: ' + order.map((v) => Graph.nodeName(v)).join(' '), 5);
  }
}

interface Frame {
  node: number;
  arcs: Arc[];
  next: number;
}

/**
 * Tarjan's algorithm with an explicit stack of DFS frames. A node's distance shows its DFS index,
 * its label the low-link value, its group the component found.
 */
function* tarjan(t: GraphTracer, g: Graph): Run {
  const n = g.nodeCount();
  const onStack = new Array<boolean>(n).fill(false);
  const stack: number[] = [];
  let counter = 0;
  let components = 0;
  const index = (v: number): number => t.distanceOf(v);
  for (let root = 0; root < n; root++) {
    if (index(root) < INF_DISTANCE) continue;
    const frames: Frame[] = [];
    const enter = (v: number, parent: number): Event => {
      frames.push({ node: v, arcs: g.neighbors(v), next: 0 });
      stack.push(v);
      onStack[v] = true;
      return t.reach(v, parent, counter, 1);
    };
    t.beginStep();
    yield t.call(0, root, -1, -1, 0);
    yield enter(root, -1);
    yield t.label(root, counter++, 1);
    while (frames.length > 0) {
      const top = frames[frames.length - 1];
      const v = top.node;
      if (top.next < top.arcs.length) {
        const arc = top.arcs[top.next++];
        const w = arc.to;
        if (index(w) >= INF_DISTANCE) {
          t.beginStep();
          yield t.call(0, w, -1, -1, 3);
          yield enter(w, v);
          yield t.label(w, counter++, 3);
        } else if (onStack[w] && index(w) < t.labelOf(v)) {
          yield t.label(v, index(w), 4);
        }
        continue;
      }
      // All edges of v done
      frames.pop();
      if (t.labelOf(v) === index(v)) {
        // v is the root of a component: pop it off the stack
        let x = -1;
        do {
          x = stack.pop()!;
          onStack[x] = false;
          yield t.group(x, components, 5);
          yield t.mark(x, NodeMark.Visited, 5);
        } while (x !== v);
        components++;
      }
      yield t.ret(frames.length === 0 ? 0 : 3);
      if (frames.length > 0) {
        const parent = frames[frames.length - 1].node;
        if (t.labelOf(v) < t.labelOf(parent)) yield t.label(parent, t.labelOf(v), 3);
      }
    }
  }
  yield t.message(`${components} strongly connected components`, 5);
}

export const directedGraphAlgorithms: GraphAlgorithm[] = [
  {
    id: 'topological',
    name: 'Topological sort (Kahn)',
    family: 'Directed graphs',
    description:
      'Orders the nodes so every edge points forward, e.g. tasks before the tasks that depend on them. Repeatedly takes a node nobody points to any more (in-degree 0, shown on the node) and removes its edges. Nodes left over lie on a cycle.',
    pseudocode: [
      'in-degree of every node',
      'queue = nodes with in-degree 0',
      'while the queue is not empty:',
      '  u = queue.pop(); append u to the order',
      '  for each edge u -> v: in-degree[v]--; if it is 0: queue v',
      'if some nodes are left: the graph has a cycle',
    ],
    complexity: complexity('O(V + E)', 'O(V)'),
    kind: GraphKind.Directed,
    distanceName: '#',
    labelName: 'in',
    stepUnit: 'node',
    run: topologicalSort,
  },
  {
    id: 'tarjan',
    name: 'Tarjan SCC',
    family: 'Directed graphs',
    description:
      'Finds the strongly connected components (groups where every node reaches every other) in one depth-first search. Each node gets an index and a low-link: the smallest index it can reach back to on the stack. When they are equal, the node and everything above it on the stack form a component (one colour).',
    pseudocode: [
      'for each node not visited: visit(v)',
      'visit(v): index[v] = low[v] = counter++; push v',
      '  for each edge v -> w:',
      '    if w not visited: visit(w); low[v] = min(low[v], low[w])',
      '    elif w on the stack: low[v] = min(low[v], index[w])',
      '  if low[v] == index[v]: pop the stack down to v = one component',
    ],
    complexity: complexity('O(V + E)', 'O(V)'),
    distanceName: 'index',
    labelName: 'low',
    stepUnit: 'visit',
    calls: [{ name: 'visit', params: ['v'], nodeParams: 1, range: CallRange.None }],
    run: tarjan,
  },
];
