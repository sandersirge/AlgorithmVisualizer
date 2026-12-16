// Shortest distances between every pair of nodes, shown as a matrix
import { Graph } from '../graph';
import { GraphTracer, INF_DISTANCE, NodeMark, nextAt } from '../graph-state';
import { GraphAlgorithm, MinHeap, Run, complexity } from './common';

function* floydWarshall(t: GraphTracer, g: Graph): Run {
  const n = g.nodeCount();
  for (let i = 0; i < n; i++) yield t.setMatrix(i, i, 0, i, 0);
  for (let u = 0; u < n; u++) {
    for (const arc of g.neighbors(u)) {
      if (arc.cost < t.matrixAt(u, arc.to)) yield t.setMatrix(u, arc.to, arc.cost, arc.to, 0);
    }
  }
  for (let k = 0; k < n; k++) {
    t.beginStep();
    yield t.mark(k, NodeMark.Frontier, 1);
    yield t.message('Allow paths through ' + Graph.nodeName(k), 1);
    for (let i = 0; i < n; i++) {
      const ik = t.matrixAt(i, k);
      if (ik >= INF_DISTANCE) continue;
      for (let j = 0; j < n; j++) {
        const kj = t.matrixAt(k, j);
        if (kj < INF_DISTANCE && ik + kj < t.matrixAt(i, j)) {
          yield t.setMatrix(i, j, ik + kj, nextAt(t.state, i, k), 3);
        }
      }
    }
    yield t.mark(k, NodeMark.Visited, 1);
  }
  for (let i = 0; i < n; i++) {
    if (t.matrixAt(i, i) < 0) {
      t.negativeCycle = true;
      yield t.message('Negative cycle through ' + Graph.nodeName(i) + ': dist[i][i] < 0', 4);
      return;
    }
  }
  yield t.message('Done: every entry is a shortest distance', 4);
}

function* johnson(t: GraphTracer, g: Graph): Run {
  const n = g.nodeCount();
  // Bellman-Ford from an extra node q with a 0-weight edge to every node: h(v) = dist(q, v)
  yield t.message('Add a node q with 0-weight edges to every node', 0);
  for (let v = 0; v < n; v++) yield t.label(v, 0, 0);
  // With q there are n + 1 nodes: n passes settle everything, so a change in pass n + 1 means a
  // negative cycle
  let changed = true;
  for (let pass = 0; pass <= n && changed; pass++) {
    changed = false;
    for (let u = 0; u < n; u++) {
      for (const arc of g.neighbors(u)) {
        if (t.labelOf(u) + arc.cost < t.labelOf(arc.to)) {
          yield t.label(arc.to, t.labelOf(u) + arc.cost, 1);
          changed = true;
        }
      }
    }
  }
  if (changed) {
    // Still improving after n passes (n + 1 nodes with q): a negative cycle
    t.negativeCycle = true;
    yield t.message(
      'Negative cycle: Bellman-Ford never settles, so there are no shortest paths',
      1,
    );
    return;
  }
  t.beginStep();
  yield t.message("Reweight: w'(u, v) = w + h(u) - h(v) is never negative", 2);

  // Dijkstra from every node with the new weights, then undo the reweighting
  for (let s = 0; s < n; s++) {
    t.beginStep();
    yield t.mark(s, NodeMark.Frontier, 3);
    const dist = new Array<number>(n).fill(INF_DISTANCE);
    const parent = new Array<number>(n).fill(-1);
    const queue = new MinHeap(); // (distance, node)
    dist[s] = 0;
    queue.push(0, s);
    while (!queue.empty()) {
      const [d, u] = queue.pop();
      if (d !== dist[u]) continue;
      for (const arc of g.neighbors(u)) {
        const reweighted = arc.cost + t.labelOf(u) - t.labelOf(arc.to);
        if (d + reweighted < dist[arc.to]) {
          dist[arc.to] = d + reweighted;
          parent[arc.to] = u;
          queue.push(d + reweighted, arc.to);
        }
      }
    }
    for (let v = 0; v < n; v++) {
      if (dist[v] < INF_DISTANCE) {
        // The next hop: walk the Dijkstra tree back from v to the node right after s
        let hop = v;
        while (hop !== s && parent[hop] !== s) hop = parent[hop];
        yield t.setMatrix(s, v, dist[v] - t.labelOf(s) + t.labelOf(v), hop, 4);
      }
    }
    yield t.mark(s, NodeMark.Visited, 3);
  }
  yield t.message('Done: every entry is a shortest distance', 4);
}

export const allPairsAlgorithms: GraphAlgorithm[] = [
  {
    id: 'floyd_warshall',
    name: 'Floyd-Warshall',
    family: 'All pairs',
    description:
      'Fills a distance matrix for every pair of nodes. Round k allows paths through node k: dist[i][j] becomes dist[i][k] + dist[k][j] when that is shorter. Three nested loops; handles negative weights, and a negative entry on the diagonal means a negative cycle.',
    pseudocode: [
      'dist = edge weights; dist[i][i] = 0; else inf',
      'for each node k:',
      '  for each i, j:',
      '    if dist[i][k] + dist[k][j] < dist[i][j]: dist[i][j] = dist[i][k] + dist[k][j]',
      'negative cycle if some dist[i][i] < 0',
    ],
    complexity: complexity('O(V^3)', 'O(V^2)'),
    usesMatrix: true,
    stepUnit: 'round',
    run: floydWarshall,
  },
  {
    id: 'johnson',
    name: 'Johnson',
    family: 'All pairs',
    description:
      'All pairs for sparse graphs with negative weights: Bellman-Ford from an extra node gives every node a potential h (shown on the node); reweighting with it makes all weights non-negative without changing which paths are shortest, so Dijkstra can run from every node.',
    pseudocode: [
      'add node q with a 0-weight edge to every node',
      'h = Bellman-Ford distances from q (stop on a negative cycle)',
      "reweight: w'(u, v) = w(u, v) + h(u) - h(v) >= 0",
      "for each node s: Dijkstra with w'",
      "  dist[s][v] = d'(s, v) - h(s) + h(v)",
    ],
    complexity: complexity('O(V E log V)', 'O(V^2)'),
    usesMatrix: true,
    labelName: 'h',
    stepUnit: 'source',
    run: johnson,
  },
];
