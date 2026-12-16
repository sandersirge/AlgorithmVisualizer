// Theta*: A* whose paths may leave the grid's eight directions (src/core/paths/any_angle.cpp)
import { GraphTracer, INF_DISTANCE, NodeMark } from '../graph-state';
import { SearchProblem } from '../search-space';
import {
  MinHeap,
  Optimality,
  PathAlgorithm,
  Run,
  chainTo,
  estimate,
  lineOfSight,
  markPath,
  noPath,
  segmentCost,
} from './common';

/**
 * A* that, when it reaches v from u, also tries v's straight line to u's parent: with line of sight
 * that segment usually costs less than the two moves, and v takes u's parent as its own. Parents are
 * always closed cells, so the path is a chain of straight segments between them. Of the two ways the
 * cheaper one is kept, so every g stays at most the cost of a grid path: with an admissible heuristic
 * the path is never more expensive than A*'s (it is not always the shortest any-angle path).
 */
function* thetaStar(t: GraphTracer, p: SearchProblem): Run {
  if (!p.grid) {
    yield t.message('Theta* works on grids only', -1);
    yield* noPath(t, 8);
    return;
  }
  const grid = p.grid;
  const open = new MinHeap(); // (f, h, order, cell)
  let order = 0;
  yield t.reach(p.start, -1, 0, 0);
  const h0 = estimate(p, p.start, p.goal);
  open.push(h0, h0, order++, p.start);
  while (!open.empty) {
    const u = open.pop()[3];
    if (t.markOf(u) === NodeMark.Visited) continue; // outdated entry
    t.beginStep();
    yield t.mark(u, NodeMark.Visited, 3);
    if (u === p.goal) {
      yield* markPath(t, chainTo(t, u), 3);
      return;
    }
    const parent = t.parentOf(u);
    for (const arc of grid.neighbors(u)) {
      const v = arc.to;
      if (t.markOf(v) === NodeMark.Visited) continue;
      const viaU = t.distanceOf(u) + arc.cost;
      let viaParent = INF_DISTANCE;
      if (parent !== -1 && lineOfSight(grid, parent, v)) {
        viaParent = t.distanceOf(parent) + segmentCost(grid, parent, v);
      }
      const shortcut = viaParent <= viaU;
      const g = shortcut ? viaParent : viaU;
      if (g < t.distanceOf(v)) {
        yield t.reach(v, shortcut ? parent : u, g, shortcut ? 5 : 6);
        const h = estimate(p, v, p.goal);
        open.push(g + h, h, order++, v);
      }
    }
  }
  yield* noPath(t, 8);
}

export const ANY_ANGLE_SEARCHES: PathAlgorithm[] = [
  {
    id: 'theta_star',
    name: 'Theta*',
    family: 'Grid only',
    description:
      "Any-angle A*: when it reaches a cell, it checks whether the cell can see the parent of the cell it came from (a straight line over open cells). If so, it links straight to that parent, so the path is a few straight segments in any direction instead of steps in eight. Never costlier than A*'s path; segments cost their length times the heaviest cell they cross.",
    pseudocode: [
      'g[start] = 0; open = [start]',
      'while open is not empty:',
      '  u = pop lowest f = g + h (skip outdated entries)',
      '  close u; if u == goal: follow the parents back',
      '  for each neighbour v of u that is not closed:',
      "    if parent[u] sees v: g' = g[parent[u]] + line(parent[u], v); parent' = parent[u]",
      "    else: g' = g[u] + w(u, v); parent' = u",
      "    if g' < g[v]: g[v] = g'; parent[v] = parent'; push v",
      'no path',
    ],
    time: 'O(E log V + E L)',
    space: 'O(V)',
    optimality: Optimality.None, // at most A*'s cost, not the shortest any-angle path
    usesHeuristic: true,
    gridOnly: true,
    anyAngle: true,
    stepUnit: 'expansion',
    run: thetaStar,
  },
];
