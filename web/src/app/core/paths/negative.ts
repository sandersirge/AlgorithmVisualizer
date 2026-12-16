// Shortest paths that allow negative edge weights
import { GraphTracer, INF_DISTANCE, NodeMark } from '../graph-state';
import { SearchProblem } from '../search-space';
import { Optimality, PathAlgorithm, Run, chainTo, markPath, noPath } from './common';

function* bellmanFord(t: GraphTracer, p: SearchProblem): Run {
  const n = p.space.nodeCount();
  yield t.reach(p.start, -1, 0, 0);
  for (let pass = 1; pass < n; pass++) {
    t.beginStep();
    yield t.message(`Pass ${pass} of at most ${n - 1}`, 1);
    let changed = false;
    for (let u = 0; u < n; u++) {
      const du = t.distanceOf(u);
      if (du >= INF_DISTANCE) continue; // not reached yet: its edges cannot improve anything
      for (const arc of p.space.neighbors(u)) {
        if (du + arc.cost < t.distanceOf(arc.to)) {
          yield t.reach(arc.to, u, du + arc.cost, 4);
          changed = true;
        }
      }
    }
    if (!changed) {
      yield t.message('No distance changed: done early', 5);
      break;
    }
  }
  // One more round: anything that still improves lies on or behind a negative cycle
  for (let u = 0; u < n; u++) {
    const du = t.distanceOf(u);
    if (du >= INF_DISTANCE) continue;
    for (const arc of p.space.neighbors(u)) {
      if (du + arc.cost < t.distanceOf(arc.to)) {
        t.negativeCycle = true;
        yield t.mark(arc.to, NodeMark.Visited, 6);
        yield t.message(
          'Negative cycle: distances can always get cheaper, so there is no shortest path',
          6,
        );
        t.path = [];
        return;
      }
    }
  }
  if (t.distanceOf(p.goal) >= INF_DISTANCE) {
    yield* noPath(t, 7);
    return;
  }
  yield* markPath(t, chainTo(t, p.goal), 7);
}

export const NEGATIVE_WEIGHT_SEARCHES: PathAlgorithm[] = [
  {
    id: 'bellman_ford',
    name: 'Bellman-Ford',
    family: 'Uninformed',
    description:
      'Relaxes every edge, V-1 times over (stopping early when nothing changes). Slower than Dijkstra, but works with negative weights, and one extra round detects a negative cycle (a loop that makes paths cheaper forever).',
    pseudocode: [
      'dist[start] = 0',
      'repeat V-1 times:',
      '  changed = false',
      '  for each edge u -> v, cost w:',
      '    if dist[u] + w < dist[v]: dist[v] = dist[u] + w; parent[v] = u',
      '  if nothing changed: stop early',
      'for each edge: if it still improves: negative cycle!',
      'follow the parents back from the goal',
    ],
    time: 'O(V E)',
    space: 'O(V)',
    optimality: Optimality.Cost,
    negativeWeights: true,
    stepUnit: 'round',
    run: bellmanFord,
  },
];
