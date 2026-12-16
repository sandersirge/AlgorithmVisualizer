// Searches guided by a heuristic: an estimate of the remaining cost to the goal
import { CallRange } from '../call-stack';
import { GraphTracer, INF_DISTANCE, NodeMark } from '../graph-state';
import { Arc, SearchProblem } from '../search-space';
import { MinHeap, Optimality, PathAlgorithm, Run, chainTo, markPath, noPath } from './common';

// Priority queue entry: (priority, tie-break, order, node). Ties go to the entry with the smaller
// heuristic (closer to the goal), then to the older entry, so runs are deterministic.

function* greedyBestFirst(t: GraphTracer, p: SearchProblem): Run {
  const open = new MinHeap();
  let order = 0;
  yield t.reach(p.start, -1, 0, 0);
  open.push(p.space.heuristic(p.start, p.goal), 0, order++, p.start);
  while (!open.empty) {
    const u = open.pop()[3];
    if (t.markOf(u) === NodeMark.Visited) continue;
    t.beginStep();
    yield t.mark(u, NodeMark.Visited, 3);
    if (u === p.goal) {
      yield* markPath(t, chainTo(t, u), 3);
      return;
    }
    for (const arc of p.space.neighbors(u)) {
      if (t.markOf(arc.to) === NodeMark.Unseen) {
        yield t.reach(arc.to, u, t.distanceOf(u) + arc.cost, 4);
        open.push(p.space.heuristic(arc.to, p.goal), 0, order++, arc.to);
      }
    }
  }
  yield* noPath(t, 5);
}

// A* with f = g + weight * h. Weight 1 is plain A*; a larger weight trusts the estimate more: fewer
// expansions, but the path can cost up to weight times the cheapest.
function* weightedAStar(t: GraphTracer, p: SearchProblem, weight: number): Run {
  const open = new MinHeap();
  let order = 0;
  yield t.reach(p.start, -1, 0, 0);
  const h0 = p.space.heuristic(p.start, p.goal);
  open.push(weight * h0, h0, order++, p.start);
  while (!open.empty) {
    const u = open.pop()[3];
    if (t.markOf(u) === NodeMark.Visited) continue; // outdated entry
    t.beginStep();
    yield t.mark(u, NodeMark.Visited, 4);
    if (u === p.goal) {
      yield* markPath(t, chainTo(t, u), 4);
      return;
    }
    const g = t.distanceOf(u);
    for (const arc of p.space.neighbors(u)) {
      // With a consistent heuristic a closed node never gets cheaper
      if (t.markOf(arc.to) !== NodeMark.Visited && g + arc.cost < t.distanceOf(arc.to)) {
        yield t.reach(arc.to, u, g + arc.cost, 6);
        const h = p.space.heuristic(arc.to, p.goal);
        open.push(g + arc.cost + weight * h, h, order++, arc.to);
      }
    }
  }
  yield* noPath(t, 7);
}

// IDA*: depth-first searches with a growing bound on f = g + h. The depth-first search is iterative
// (an explicit stack). Per iteration it remembers the best g of each node and prunes worse arrivals;
// this keeps the result optimal and stops the search from re-exploring the same cells exponentially often.
function* iterativeDeepeningAStar(t: GraphTracer, p: SearchProblem): Run {
  interface Frame {
    node: number;
    arcs: Arc[];
    next: number;
  }
  const n = p.space.nodeCount();
  let bound = p.space.heuristic(p.start, p.goal);
  const bestG = new Float64Array(n);
  let touched: number[] = [];
  for (let iteration = 1; ; iteration++) {
    t.beginStep();
    yield t.message(`Iteration ${iteration}: bound f <= ${bound}`, 0);
    // Clear the previous iteration's marks
    for (const node of touched) {
      if (t.markOf(node) !== NodeMark.Unseen) yield t.mark(node, NodeMark.Unseen, 1);
    }
    touched = [];
    bestG.fill(INF_DISTANCE);

    let nextBound = INF_DISTANCE;
    const stack: Frame[] = [];
    const enter = (node: number, parent: number, g: number) => {
      bestG[node] = g;
      touched.push(node);
      stack.push({ node, arcs: p.space.neighbors(node), next: 0 });
      return t.reach(node, parent, g, 8);
    };
    yield t.call(0, p.start, 0, bound, 2);
    yield enter(p.start, -1, 0);
    while (stack.length > 0) {
      const top = stack[stack.length - 1];
      const u = top.node;
      if (u === p.goal) {
        yield* markPath(
          t,
          stack.map((f) => f.node),
          7,
        );
        return;
      }
      if (top.next === top.arcs.length) {
        // All neighbours tried: back up
        stack.pop();
        yield t.mark(u, NodeMark.Visited, 9);
        yield t.ret(stack.length === 0 ? 2 : 8);
        continue;
      }
      const arc = top.arcs[top.next++];
      const g = t.distanceOf(u) + arc.cost;
      const f = g + p.space.heuristic(arc.to, p.goal);
      if (f > bound) {
        nextBound = Math.min(nextBound, f);
        continue; // over the bound: remember the smallest f that was cut off
      }
      if (g >= bestG[arc.to]) continue; // reached before in this iteration at least as cheaply (or it is on the path)
      yield t.call(0, arc.to, g, bound, 8);
      yield enter(arc.to, u, g);
    }
    if (nextBound === INF_DISTANCE) {
      yield* noPath(t, 3);
      return;
    }
    bound = nextBound;
  }
}

export const INFORMED_SEARCHES: PathAlgorithm[] = [
  {
    id: 'greedy',
    name: 'Greedy best-first search',
    family: 'Informed (heuristic)',
    description:
      'Always expands the node that looks closest to the goal by the heuristic alone, ignoring the cost so far. Often very fast, but the path can be far from the cheapest one.',
    pseudocode: [
      'open = [(h(start), start)]',
      'while open is not empty:',
      '  u = pop lowest h',
      '  if u visited: skip; visit u (stop at the goal)',
      '  for each unseen neighbour v: parent[v] = u; push (h(v), v)',
      'no path',
    ],
    time: 'O(E log V)',
    space: 'O(V)',
    optimality: Optimality.None,
    usesHeuristic: true,
    stepUnit: 'expansion',
    run: greedyBestFirst,
  },
  {
    id: 'astar',
    name: 'A*',
    family: 'Informed (heuristic)',
    description:
      'Dijkstra guided by a heuristic: expands the node with the smallest f = g + h, the cost so far plus an estimate of the rest (octile/Manhattan distance on grids, straight-line distance on graphs). The estimate never overestimates, so the path is the cheapest.',
    pseudocode: [
      'g[start] = 0; open = [(h(start), start)]',
      'while open is not empty:',
      '  u = pop lowest f = g + h',
      '  if u closed: skip (outdated entry)',
      '  close u; if u == goal: follow the parents back',
      '  for each neighbour v, cost w:',
      '    if g[u] + w < g[v]: g[v] = g[u] + w; parent[v] = u; push',
      'no path',
    ],
    time: 'O(E log V)',
    space: 'O(V)',
    optimality: Optimality.Cost,
    usesHeuristic: true,
    stepUnit: 'expansion',
    run: (t, p) => weightedAStar(t, p, 1),
  },
  {
    id: 'weighted_astar',
    name: 'Weighted A* (w = 2)',
    family: 'Informed (heuristic)',
    description:
      'A* that counts the estimate twice: f = g + 2h. It heads for the goal much more directly and expands far fewer nodes, but gives up the guarantee: the path can cost up to twice the cheapest. Between A* (w = 1) and greedy best-first (w = infinity).',
    pseudocode: [
      'g[start] = 0; open = [(2 h(start), start)]',
      'while open is not empty:',
      '  u = pop lowest f = g + 2 h',
      '  if u closed: skip (outdated entry)',
      '  close u; if u == goal: follow the parents back',
      '  for each neighbour v, cost w:',
      '    if g[u] + w < g[v]: g[v] = g[u] + w; parent[v] = u; push',
      'no path',
    ],
    time: 'O(E log V)',
    space: 'O(V)',
    optimality: Optimality.None, // at most twice the cheapest cost
    usesHeuristic: true,
    stepUnit: 'expansion',
    run: (t, p) => weightedAStar(t, p, 2),
  },
  {
    id: 'idastar',
    name: 'IDA*',
    family: 'Informed (heuristic)',
    description:
      'Iterative deepening A*: depth-first searches that stop where f = g + h exceeds a bound; each iteration raises the bound to the smallest f that was cut off. Needs memory only for the current path (purple), but repeats work; many different weights mean many iterations.',
    pseudocode: [
      'bound = h(start)',
      'loop:',
      '  t = search(start, 0, bound)',
      '  if t == INF: no path',
      '  bound = t',
      'search(u, g, bound):',
      '  f = g + h(u); if f > bound: return f',
      '  if u == goal: found',
      '  for each neighbour v: t = search(v, g + w, bound)',
      '  return the smallest t',
    ],
    time: 'O(b^d)',
    space: 'O(d)',
    optimality: Optimality.Cost,
    usesHeuristic: true,
    stepUnit: 'iteration',
    calls: [{ name: 'search', params: ['u', 'g', 'bound'], nodeParams: 1, range: CallRange.None }],
    run: iterativeDeepeningAStar,
  },
];
