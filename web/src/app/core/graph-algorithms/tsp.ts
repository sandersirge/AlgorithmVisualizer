// Travelling salesman heuristics: nearest neighbour and 2-opt (src/core/graph_algorithms/tsp.cpp).
// The graph does not have to be complete: the distance between two nodes is their shortest-path
// distance (edges both ways), so a leg of the tour may pass through other nodes. The edges of all
// legs are marked. Negative weights and split graphs have no tour.
import { Graph } from '../graph';
import { EdgeMark, GraphTracer, INF_DISTANCE, NodeMark } from '../graph-state';
import { GraphAlgorithm, GraphKind, Run, complexity } from './common';

/** All-pairs shortest paths over the undirected edges (Floyd-Warshall) with next hops */
class Metric {
  readonly n: number;
  readonly dist: number[];
  readonly next: number[]; // first node after i on the way to j
  readonly direct: number[]; // the cheapest edge between i and j (first by id), -1 = none

  constructor(g: Graph) {
    const n = g.nodeCount();
    this.n = n;
    const cell = (i: number, j: number): number => i * n + j;
    this.dist = new Array<number>(n * n).fill(INF_DISTANCE);
    this.next = new Array<number>(n * n).fill(-1);
    this.direct = new Array<number>(n * n).fill(-1);
    for (let i = 0; i < n; i++) {
      this.dist[cell(i, i)] = 0;
      this.next[cell(i, i)] = i;
    }
    g.edges().forEach((edge, e) => {
      for (const [a, b] of [
        [edge.from, edge.to],
        [edge.to, edge.from],
      ]) {
        if (edge.weight < this.dist[cell(a, b)]) {
          this.dist[cell(a, b)] = edge.weight;
          this.next[cell(a, b)] = b;
          this.direct[cell(a, b)] = e;
        }
      }
    });
    for (let k = 0; k < n; k++) {
      for (let i = 0; i < n; i++) {
        for (let j = 0; j < n; j++) {
          const ik = this.dist[cell(i, k)];
          const kj = this.dist[cell(k, j)];
          if (ik < INF_DISTANCE && kj < INF_DISTANCE && ik + kj < this.dist[cell(i, j)]) {
            this.dist[cell(i, j)] = ik + kj;
            this.next[cell(i, j)] = this.next[cell(i, k)];
          }
        }
      }
    }
  }

  at(i: number, j: number): number {
    return this.dist[i * this.n + j];
  }

  /** The edges of the shortest path from a to b */
  leg(a: number, b: number): number[] {
    const edges: number[] = [];
    for (let x = a; x !== b;) {
      const h = this.next[x * this.n + b];
      edges.push(this.direct[x * this.n + h]);
      x = h;
    }
    return edges;
  }

  tourCost(tour: number[]): number {
    let cost = 0;
    for (let i = 0; i < tour.length; i++) cost += this.at(tour[i], tour[(i + 1) % tour.length]);
    return cost;
  }
}

/** Why there is no tour, or empty when there is one */
function noTour(g: Graph, m: Metric): string {
  if (g.hasNegativeWeight())
    return 'Negative weights: a tour could go back and forth forever. The heuristics need weights >= 0';
  for (let v = 0; v < g.nodeCount(); v++) {
    if (m.at(g.start(), v) >= INF_DISTANCE)
      return (
        Graph.nodeName(v) +
        ' cannot be reached from ' +
        Graph.nodeName(g.start()) +
        ': the graph is not connected, there is no tour'
      );
  }
  return '';
}

/** From the start, always on to the closest node not visited yet (ties: the first) */
function nearestTour(g: Graph, m: Metric): number[] {
  const n = g.nodeCount();
  const tour = [g.start()];
  const inTour = new Array<boolean>(n).fill(false);
  inTour[g.start()] = true;
  while (tour.length < n) {
    const v = tour[tour.length - 1];
    let best = -1;
    for (let w = 0; w < n; w++) {
      if (!inTour[w] && (best < 0 || m.at(v, w) < m.at(v, best))) best = w;
    }
    inTour[best] = true;
    tour.push(best);
  }
  return tour;
}

/** How many legs of the tour use each edge */
function edgeUses(g: Graph, m: Metric, tour: number[]): number[] {
  const uses = new Array<number>(g.edgeCount()).fill(0);
  for (let i = 0; i < tour.length; i++) {
    for (const e of m.leg(tour[i], tour[(i + 1) % tour.length])) uses[e]++;
  }
  return uses;
}

/** Marks the edges that the tour now uses and unmarks the ones it no longer uses */
function* showEdges(t: GraphTracer, uses: number[], line: number): Run {
  for (let e = 0; e < uses.length; e++) {
    const on = uses[e] > 0;
    if (on !== (t.edgeMarkOf(e) === EdgeMark.Tree))
      yield t.markEdge(e, on ? EdgeMark.Tree : EdgeMark.None, line);
  }
}

function tourText(tour: number[]): string {
  return tour.map((v) => ' ' + Graph.nodeName(v)).join('') + ' ' + Graph.nodeName(tour[0]);
}

function legText(a: number, b: number): string {
  return Graph.nodeName(a) + '-' + Graph.nodeName(b);
}

/** distance = position in the tour */
function* nearestNeighbour(t: GraphTracer, g: Graph): Run {
  const n = g.nodeCount();
  if (n === 0) return;
  const m = new Metric(g);
  const why = noTour(g, m);
  if (why) {
    yield t.message(why, 0);
    return;
  }
  yield t.message('Distances = shortest paths: a leg may pass through other nodes', 0);
  const tour = nearestTour(g, m);
  const uses = new Array<number>(g.edgeCount()).fill(0);
  t.beginStep();
  yield t.reach(tour[0], -1, 0, 1, NodeMark.Visited);
  for (let i = 1; i <= n; i++) {
    const v = tour[i - 1];
    const w = tour[i % n];
    t.beginStep();
    if (i < n) yield t.reach(w, v, i, 3, NodeMark.Visited);
    for (const e of m.leg(v, w)) uses[e]++;
    yield* showEdges(t, uses, i < n ? 4 : 5);
  }
  t.path = [...tour, tour[0]];
  yield t.message('Tour' + tourText(tour) + ': cost ' + m.tourCost(tour), 5);
}

/**
 * First the nearest neighbour tour, then 2-opt moves: two legs a-b and c-d are replaced by a-c and
 * b-d (the part from b to c is reversed) while that makes the tour shorter
 */
function* twoOpt(t: GraphTracer, g: Graph): Run {
  const n = g.nodeCount();
  if (n === 0) return;
  const m = new Metric(g);
  const why = noTour(g, m);
  if (why) {
    yield t.message(why, 0);
    return;
  }
  yield t.message('Distances = shortest paths: a leg may pass through other nodes', 0);
  const tour = nearestTour(g, m);
  t.beginStep();
  for (let i = 0; i < n; i++) {
    yield t.reach(tour[i], i > 0 ? tour[i - 1] : -1, i, 1, NodeMark.Visited);
  }
  yield* showEdges(t, edgeUses(g, m, tour), 1);
  const first = m.tourCost(tour);
  let cost = first;
  yield t.message('Nearest neighbour tour: cost ' + cost, 1);
  let improved = true;
  for (let pass = 1; improved; pass++) {
    improved = false;
    yield t.message(`Pass ${pass}: cost ${cost}`, 2);
    for (let i = 0; i + 2 < n; i++) {
      for (let j = i + 2; j < n; j++) {
        if (i === 0 && j === n - 1) continue; // the two legs meet at the start node
        const a = tour[i];
        const b = tour[i + 1];
        const c = tour[j];
        const d = tour[(j + 1) % n];
        const delta = m.at(a, c) + m.at(b, d) - m.at(a, b) - m.at(c, d);
        if (delta >= 0) continue;
        t.beginStep();
        yield t.message(
          `Replace ${legText(a, b)} and ${legText(c, d)} by ${legText(a, c)} and ${legText(b, d)}: ` +
            `cost ${cost} -> ${cost + delta}`,
          5,
        );
        const middle = tour.slice(i + 1, j + 1).reverse();
        tour.splice(i + 1, middle.length, ...middle);
        cost += delta;
        improved = true;
        yield* showEdges(t, edgeUses(g, m, tour), 5);
        for (let k = i + 1; k <= j; k++)
          yield t.reach(tour[k], tour[k - 1], k, 5, NodeMark.Visited);
      }
    }
  }
  t.path = [...tour, tour[0]];
  yield t.message(
    '2-optimal tour' + tourText(tour) + `: cost ${cost} (nearest neighbour: ${first})`,
    6,
  );
}

export const tspAlgorithms: GraphAlgorithm[] = [
  {
    id: 'tsp_nearest',
    name: 'TSP: nearest neighbour',
    family: 'Walks and tours',
    description:
      'A short round trip through every node (travelling salesman), found greedily: from the start, always go on to the closest node not visited yet, and at the end back to the start. Distances are shortest-path distances, so missing edges are detours through other nodes. Fast, but the last legs are often long.',
    pseudocode: [
      'dist = shortest-path distances between all pairs',
      'tour = [start]',
      'while some node is not in the tour:',
      '  w = the closest node to the last one that is not in the tour',
      '  append w (the leg follows the shortest path)',
      'go back to the start',
    ],
    complexity: complexity('O(V^3)', 'O(V^2)'),
    kind: GraphKind.Undirected,
    negativeWeights: false,
    distanceName: '#',
    stepUnit: 'leg',
    run: nearestNeighbour,
  },
  {
    id: 'tsp_2opt',
    name: 'TSP: 2-opt',
    family: 'Walks and tours',
    description:
      'Improves the nearest neighbour tour: whenever replacing two legs a-b and c-d by a-c and b-d makes the tour shorter (usually where it crosses itself), reverse the part between them. Repeats until no such move helps: a local optimum, not always the best tour.',
    pseudocode: [
      'dist = shortest-path distances between all pairs',
      'tour = the nearest neighbour tour',
      'repeat until a pass changes nothing:',
      '  for each two legs a-b and c-d:',
      '    if dist(a, c) + dist(b, d) < dist(a, b) + dist(c, d):',
      '      reverse the tour from b to c (legs a-c and b-d)',
      'the tour is 2-optimal',
    ],
    complexity: complexity('O(V^3) + O(V^2) per pass', 'O(V^2)'),
    kind: GraphKind.Undirected,
    negativeWeights: false,
    distanceName: '#',
    stepUnit: 'move',
    run: twoOpt,
  },
];
