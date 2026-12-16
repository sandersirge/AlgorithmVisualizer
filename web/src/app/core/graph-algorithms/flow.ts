// Maximum flow (Edmonds-Karp, Dinic) and maximum bipartite matching (Hopcroft-Karp), as in
// src/core/graph_algorithms/flow.cpp. A flow network is a directed graph whose weights are the
// capacities (negative weights count as 0); the source is the start node and the sink the goal node.
// The flow through each edge is the edge's label.
import { Graph } from '../graph';
import { EdgeMark, GraphTracer, INF_DISTANCE, NodeMark } from '../graph-state';
import { GraphAlgorithm, GraphKind, Run, complexity } from './common';

/**
 * An arc of the residual graph: along an edge (forward: room = capacity - flow) or against it
 * (backward: room = the flow, pushing there cancels flow)
 */
interface ResidualArc {
  edge: number;
  to: number;
  forward: boolean;
}

/** The flow on every edge and the residual arcs of every node (in edge order) */
class Network {
  private readonly flow_: number[];
  private readonly arcs_: ResidualArc[][];

  constructor(private readonly g: Graph) {
    this.flow_ = new Array<number>(g.edgeCount()).fill(0);
    this.arcs_ = [];
    for (let u = 0; u < g.nodeCount(); u++) {
      const arcs: ResidualArc[] = [];
      g.edges().forEach((edge, e) => {
        if (edge.from === u) arcs.push({ edge: e, to: edge.to, forward: true });
        else if (edge.to === u) arcs.push({ edge: e, to: edge.from, forward: false });
      });
      this.arcs_.push(arcs);
    }
  }

  capacity(edge: number): number {
    return Math.max(0, this.g.edges()[edge].weight);
  }
  flow(edge: number): number {
    return this.flow_[edge];
  }
  room(arc: ResidualArc): number {
    return arc.forward ? this.capacity(arc.edge) - this.flow(arc.edge) : this.flow(arc.edge);
  }
  /** Sends `amount` along the arc; returns the edge's new flow */
  push(arc: ResidualArc, amount: number): number {
    this.flow_[arc.edge] += arc.forward ? amount : -amount;
    return this.flow_[arc.edge];
  }
  arcs(node: number): ResidualArc[] {
    return this.arcs_[node];
  }
}

/** Why the graph is no flow network (empty = it is one) */
function flowProblem(g: Graph): string {
  if (!g.directed())
    return 'Maximum flow needs a directed graph: tick "Directed" or pick the flow network preset';
  if (g.start() === g.goal())
    return 'The source (start) and the sink (goal) are the same node: choose another goal';
  return '';
}

function route(nodes: number[], joint: string): string {
  return nodes.map((v) => Graph.nodeName(v)).join(joint);
}

/** The end of a round: the nodes forget their marks and values, edges being looked at are released */
function* clearRound(t: GraphTracer, edges: number, line: number): Run {
  for (let v = 0; v < t.nodeCount(); v++) {
    if (t.markOf(v) !== NodeMark.Unseen || t.distanceOf(v) < INF_DISTANCE)
      yield t.reach(v, -1, INF_DISTANCE, line, NodeMark.Unseen);
  }
  for (let e = 0; e < edges; e++) {
    if (t.edgeMarkOf(e) === EdgeMark.Candidate) yield t.markEdge(e, EdgeMark.None, line);
  }
}

/**
 * After the last search, which did not reach the sink: the nodes it reached are the source side of
 * a minimum cut (group 0), the rest the sink side (group 1). The edges across are full.
 */
function* minimumCut(t: GraphTracer, g: Graph, net: Network, line: number): Run {
  const n = g.nodeCount();
  for (let v = 0; v < n; v++) yield t.group(v, t.markOf(v) !== NodeMark.Unseen ? 0 : 1, line);
  let value = 0;
  const across: string[] = [];
  for (let e = 0; e < g.edgeCount(); e++) {
    const edge = g.edges()[e];
    if (t.groupOf(edge.from) === 0) value += net.flow(e);
    if (t.groupOf(edge.to) === 0) value -= net.flow(e);
    if (t.groupOf(edge.from) === 0 && t.groupOf(edge.to) === 1) {
      yield t.markEdge(e, EdgeMark.Cut, line);
      across.push(`${Graph.nodeName(edge.from)}→${Graph.nodeName(edge.to)}`);
    }
  }
  if (across.length === 0) {
    yield t.message('Maximum flow 0: no path from the source to the sink', line);
  } else {
    yield t.message(
      `Maximum flow ${value} = capacity of the minimum cut ${across.join(', ')}`,
      line,
    );
  }
}

function* edmondsKarp(t: GraphTracer, g: Graph): Run {
  const problem = flowProblem(g);
  if (problem) {
    yield t.message(problem, 0);
    return;
  }
  const net = new Network(g);
  const source = g.start();
  const sink = g.goal();
  for (let e = 0; e < g.edgeCount(); e++) yield t.edgeLabel(e, 0, 0);
  const via: ResidualArc[] = new Array(g.nodeCount());
  let total = 0;
  for (;;) {
    // Breadth-first search in the residual graph; a node's distance is the most that can reach it
    t.beginStep();
    yield t.reach(source, -1, INF_DISTANCE, 2);
    const queue = [source];
    while (queue.length > 0 && t.markOf(sink) === NodeMark.Unseen) {
      const u = queue.shift()!;
      yield t.mark(u, NodeMark.Visited, 2);
      for (const arc of net.arcs(u)) {
        const room = net.room(arc);
        if (room > 0 && t.markOf(arc.to) === NodeMark.Unseen) {
          via[arc.to] = arc;
          yield t.reach(arc.to, u, Math.min(t.distanceOf(u), room), 2);
          queue.push(arc.to);
        }
      }
    }
    if (t.markOf(sink) === NodeMark.Unseen) break;
    const bottleneck = t.distanceOf(sink);
    const nodes = [sink];
    for (let v = sink; v !== source; v = t.parentOf(v)) nodes.push(t.parentOf(v));
    nodes.reverse();
    for (let i = 0; i < nodes.length; i++) {
      yield t.mark(nodes[i], NodeMark.Path, 4);
      if (i > 0) yield t.markEdge(via[nodes[i]].edge, EdgeMark.Candidate, 4);
    }
    for (let i = 1; i < nodes.length; i++) {
      const arc = via[nodes[i]];
      yield t.edgeLabel(arc.edge, net.push(arc, bottleneck), 5);
    }
    total += bottleneck;
    yield t.message(`Push ${bottleneck} along ${route(nodes, ' → ')}: the flow is ${total}`, 5);
    yield* clearRound(t, g.edgeCount(), 1);
  }
  t.beginStep();
  yield* minimumCut(t, g, net, 6);
}

function* dinic(t: GraphTracer, g: Graph): Run {
  const problem = flowProblem(g);
  if (problem) {
    yield t.message(problem, 0);
    return;
  }
  const net = new Network(g);
  const n = g.nodeCount();
  const source = g.start();
  const sink = g.goal();
  for (let e = 0; e < g.edgeCount(); e++) yield t.edgeLabel(e, 0, 0);
  let total = 0;
  for (;;) {
    // The level graph: a node's distance is its breadth-first depth in the residual graph
    t.beginStep();
    yield t.reach(source, -1, 0, 2);
    const queue = [source];
    while (queue.length > 0) {
      const u = queue.shift()!;
      yield t.mark(u, NodeMark.Visited, 2);
      for (const arc of net.arcs(u)) {
        if (net.room(arc) > 0 && t.markOf(arc.to) === NodeMark.Unseen) {
          yield t.reach(arc.to, u, t.distanceOf(u) + 1, 2);
          queue.push(arc.to);
        }
      }
    }
    if (t.markOf(sink) === NodeMark.Unseen) break;
    // A blocking flow: depth-first searches from the source, only one level down per edge. Each
    // node remembers the arc it tries next; nodes that lead nowhere are dead ends (Scanned).
    const next = new Array<number>(n).fill(0);
    let stack = [source];
    let path: ResidualArc[] = [];
    for (;;) {
      const u = stack[stack.length - 1];
      if (u === sink) {
        let bottleneck = INF_DISTANCE;
        for (const arc of path) bottleneck = Math.min(bottleneck, net.room(arc));
        t.beginStep();
        for (const arc of path) yield t.edgeLabel(arc.edge, net.push(arc, bottleneck), 4);
        total += bottleneck;
        yield t.message(`Push ${bottleneck} along ${route(stack, ' → ')}: the flow is ${total}`, 4);
        for (const arc of path) yield t.markEdge(arc.edge, EdgeMark.None, 4);
        stack = [source];
        path = [];
        continue;
      }
      const arcs = net.arcs(u);
      const usable = (arc: ResidualArc): boolean =>
        net.room(arc) > 0 &&
        t.distanceOf(arc.to) === t.distanceOf(u) + 1 &&
        t.markOf(arc.to) !== NodeMark.Scanned;
      while (next[u] < arcs.length && !usable(arcs[next[u]])) next[u]++;
      if (next[u] < arcs.length) {
        const arc = arcs[next[u]];
        yield t.markEdge(arc.edge, EdgeMark.Candidate, 3);
        stack.push(arc.to);
        path.push(arc);
        continue;
      }
      if (u === source) break;
      // A dead end: step back and skip it from now on
      yield t.mark(u, NodeMark.Scanned, 5);
      stack.pop();
      const back = path.pop()!;
      yield t.markEdge(back.edge, EdgeMark.None, 5);
      next[stack[stack.length - 1]]++;
    }
    yield* clearRound(t, g.edgeCount(), 1);
  }
  t.beginStep();
  yield* minimumCut(t, g, net, 6);
}

/** An edge seen from one of its ends (direction does not matter for matchings) */
interface Link {
  to: number;
  edge: number;
}

/**
 * Hopcroft-Karp. The sides are the node groups (0 = left: where the searches start). Each phase
 * layers the graph by a breadth-first search from all free left nodes (left to right on free
 * edges, right to left on matched ones; a node's distance is its layer), then depth-first searches
 * find shortest augmenting paths that share no node, and each path flips: its free edges
 * (Candidate) join the matching (Tree), its matched edges leave it.
 */
function* hopcroftKarp(t: GraphTracer, g: Graph): Run {
  const n = g.nodeCount();
  const links: Link[][] = Array.from({ length: n }, () => []);
  g.edges().forEach((edge, e) => {
    links[edge.from].push({ to: edge.to, edge: e });
    links[edge.to].push({ to: edge.from, edge: e });
  });
  // Two sides by colouring each component breadth-first; an edge inside a side means an odd cycle
  const side = new Array<number>(n).fill(-1);
  t.beginStep();
  for (let root = 0; root < n; root++) {
    if (side[root] !== -1) continue;
    side[root] = 0;
    yield t.group(root, 0, 0);
    const queue = [root];
    while (queue.length > 0) {
      const u = queue.shift()!;
      for (const link of links[u]) {
        if (side[link.to] === -1) {
          side[link.to] = 1 - side[u];
          yield t.group(link.to, side[link.to], 0);
          queue.push(link.to);
        } else if (side[link.to] === side[u]) {
          t.beginStep();
          yield t.markEdge(link.edge, EdgeMark.Rejected, 0);
          yield t.message(
            `Not bipartite: ${Graph.nodeName(u)} and ${Graph.nodeName(link.to)} are joined but on the same side (an odd cycle)`,
            0,
          );
          return;
        }
      }
    }
  }
  const mate = new Array<number>(n).fill(-1);
  const mateEdge = new Array<number>(n).fill(-1);
  const layer = (v: number): number => t.distanceOf(v);
  let size = 0;
  for (;;) {
    t.beginStep();
    const queue: number[] = [];
    for (let u = 0; u < n; u++) {
      if (side[u] === 0 && mate[u] === -1) {
        yield t.reach(u, -1, 0, 2);
        queue.push(u);
      }
    }
    let found = INF_DISTANCE; // the layer of the nearest free right node
    while (queue.length > 0) {
      const u = queue.shift()!;
      if (layer(u) >= found) break;
      yield t.mark(u, NodeMark.Visited, 2);
      for (const link of links[u]) {
        const v = link.to;
        if (link.edge === mateEdge[u] || t.markOf(v) !== NodeMark.Unseen) continue;
        yield t.reach(v, u, layer(u) + 1, 2);
        const w = mate[v];
        if (w === -1) {
          found = layer(v);
        } else if (t.markOf(w) === NodeMark.Unseen) {
          yield t.reach(w, v, layer(v) + 1, 2);
          queue.push(w);
        }
      }
    }
    if (found >= INF_DISTANCE) break;
    // The next free edge from u along the layers: to a free right node in the last layer, or to a
    // matched one whose partner is one layer further and not a dead end
    const next = new Array<number>(n).fill(0);
    const usable = (u: number, link: Link): boolean => {
      const v = link.to;
      if (link.edge === mateEdge[u] || t.markOf(v) === NodeMark.Unseen || layer(v) !== layer(u) + 1)
        return false;
      const w = mate[v];
      if (w === -1) return layer(v) === found;
      return layer(v) < found && layer(w) === layer(v) + 1 && t.markOf(w) !== NodeMark.Scanned;
    };
    for (let root = 0; root < n; root++) {
      if (side[root] !== 0 || mate[root] !== -1) continue;
      const stack = [root]; // left nodes
      const path: Link[] = []; // the free edge taken from each of them
      while (stack.length > 0) {
        const u = stack[stack.length - 1];
        const from = links[u];
        while (next[u] < from.length && !usable(u, from[next[u]])) next[u]++;
        if (next[u] === from.length) {
          // A dead end: step back
          yield t.mark(u, NodeMark.Scanned, 4);
          stack.pop();
          if (path.length > 0) {
            const back = path.pop()!;
            yield t.markEdge(back.edge, EdgeMark.None, 4);
            next[stack[stack.length - 1]]++;
          }
          continue;
        }
        const link = from[next[u]];
        yield t.markEdge(link.edge, EdgeMark.Candidate, 4);
        path.push(link);
        if (mate[link.to] !== -1) {
          stack.push(mate[link.to]);
          continue;
        }
        // A free right node: flip the path
        const nodes: number[] = [];
        for (let k = 0; k < path.length; k++) {
          nodes.push(stack[k], path[k].to);
          if (k + 1 < path.length) yield t.markEdge(mateEdge[path[k].to], EdgeMark.None, 5);
        }
        for (let k = 0; k < path.length; k++) {
          const a = stack[k];
          const b = path[k].to;
          mate[a] = b;
          mate[b] = a;
          mateEdge[a] = mateEdge[b] = path[k].edge;
          yield t.markEdge(path[k].edge, EdgeMark.Tree, 5);
        }
        size++;
        yield t.message(
          `Augmenting path ${route(nodes, ' – ')}: the matching has ${size} ${size === 1 ? 'edge' : 'edges'}`,
          5,
        );
        break;
      }
    }
    yield* clearRound(t, g.edgeCount(), 1);
  }
  const pairs: string[] = [];
  g.edges().forEach((edge, e) => {
    if (t.edgeMarkOf(e) === EdgeMark.Tree)
      pairs.push(`${Graph.nodeName(edge.from)}–${Graph.nodeName(edge.to)}`);
  });
  yield t.message(
    `Maximum matching: ${size} ${size === 1 ? 'edge' : 'edges'}${pairs.length > 0 ? ': ' + pairs.join(', ') : ''}`,
    6,
  );
}

export const flowAlgorithms: GraphAlgorithm[] = [
  {
    id: 'edmonds_karp',
    name: 'Edmonds-Karp (max flow)',
    family: 'Flow and matching',
    description:
      'The most that can flow from the source (start) to the sink (goal) when each edge carries at most its weight. Each round a breadth-first search finds the shortest path with room left in the residual graph: edges not yet full, and edges with flow that can be pushed back. The smallest room on it (shown as "push") is sent along. When the sink is out of reach, the nodes still reached form a minimum cut.',
    pseudocode: [
      'flow = 0 on every edge',
      'repeat:',
      '  BFS from s over edges with room (forward: not full, backward: has flow)',
      '  if t was not reached: stop',
      '  b = the smallest room on the path s → t',
      '  push b along the path (backward edges lose flow)',
      'minimum cut: the nodes the last BFS reached | the rest',
    ],
    complexity: complexity('O(V E²)', 'O(V + E)'),
    kind: GraphKind.Directed,
    negativeWeights: false,
    distanceName: 'push',
    stepUnit: 'round',
    run: edmondsKarp,
  },
  {
    id: 'dinic',
    name: 'Dinic (max flow)',
    family: 'Flow and matching',
    description:
      'Maximum flow in phases. A breadth-first search gives each node its level in the residual graph; then depth-first searches push flow only along edges that go one level down, until no such path is left (a blocking flow). Dead ends are skipped for the rest of the phase. At most V phases.',
    pseudocode: [
      'flow = 0 on every edge',
      'while a BFS from s reaches t:',
      '  level[v] = BFS depth over edges with room',
      '  DFS from s along edges level → level + 1 with room',
      '  at t: push the smallest room along the path; start again at s',
      '  a node with no way on is a dead end: step back, skip it',
      'minimum cut: the nodes the last BFS reached | the rest',
    ],
    complexity: complexity('O(V² E)', 'O(V + E)'),
    kind: GraphKind.Directed,
    negativeWeights: false,
    distanceName: 'level',
    stepUnit: 'push',
    run: dinic,
  },
  {
    id: 'hopcroft_karp',
    name: 'Hopcroft-Karp (matching)',
    family: 'Flow and matching',
    description:
      'The most edges that share no node, on a bipartite graph (two sides, edges only between them; the node colours). Each phase layers the graph by a breadth-first search from every free left node, then finds as many shortest augmenting paths (free, matched, free, ... edges from a free node to a free node) as it can and flips them: the matching grows by one per path.',
    pseudocode: [
      'split the nodes into two sides (BFS); an edge inside a side: not bipartite',
      'repeat:',
      '  BFS from the free left nodes: free edges to the right, matched edges back',
      '  if no free right node was reached: stop',
      '  DFS from each free left node along the layers to a free right node',
      '  flip the path: its free edges join the matching, its matched edges leave',
      'the matching is maximum',
    ],
    complexity: complexity('O(E sqrt(V))', 'O(V + E)'),
    kind: GraphKind.Undirected,
    distanceName: 'layer',
    stepUnit: 'phase',
    run: hopcroftKarp,
  },
];
