// Searches guided by a heuristic: an estimate of the remaining cost to the goal
import { CallRange } from '../call-stack';
import { GraphTracer, INF_DISTANCE, NodeMark } from '../graph-state';
import { Arc, SearchProblem } from '../search-space';
import {
  MinHeap,
  Optimality,
  PathAlgorithm,
  Run,
  chainTo,
  estimate,
  markPath,
  noPath,
} from './common';

// Priority queue entry: (priority, tie-break, order, node). Ties go to the entry with the smaller
// heuristic (closer to the goal), then to the older entry, so runs are deterministic.

function* greedyBestFirst(t: GraphTracer, p: SearchProblem): Run {
  const open = new MinHeap();
  let order = 0;
  yield t.reach(p.start, -1, 0, 0);
  open.push(estimate(p, p.start, p.goal), 0, order++, p.start);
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
        open.push(estimate(p, arc.to, p.goal), 0, order++, arc.to);
      }
    }
  }
  yield* noPath(t, 5);
}

// A* with f = g + w h, w = tenths / 10, ordered by 10 f = 10 g + tenths h (integers). w = 1 is plain
// A*; a larger weight trusts the estimate more: fewer expansions, but the path can cost up to w times
// the cheapest.
function* weightedAStar(t: GraphTracer, p: SearchProblem, tenths: number): Run {
  const open = new MinHeap();
  let order = 0;
  yield t.reach(p.start, -1, 0, 0);
  const h0 = estimate(p, p.start, p.goal);
  open.push(tenths * h0, h0, order++, p.start);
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
        const h = estimate(p, arc.to, p.goal);
        open.push(10 * (g + arc.cost) + tenths * h, h, order++, arc.to);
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
  let bound = estimate(p, p.start, p.goal);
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
      const f = g + estimate(p, arc.to, p.goal);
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

/**
 * Bidirectional A* with the average potential (Ikeda et al. 1994; Goldberg and Harrelson 2005):
 * p(v) = (h(v, goal) - h(start, v)) / 2. With consistent estimates the reduced edge costs
 * w(u, v) - p(u) + p(v) are >= 0, and the forward search on them is ordered by d_f(v) + p(v), the
 * backward search (reduced by -p) by d_b(v) - p(v). That is bidirectional Dijkstra on the reduced
 * costs, so its stopping rule stays exact: once the two smallest keys add up to at least mu (the best
 * path seen, in real costs: the potentials cancel along a whole path), no path can be cheaper. Keys
 * are doubled to stay integers. Like bidirectional Dijkstra, a finished node keeps its parent.
 */
function* bidirectionalAStar(t: GraphTracer, p: SearchProblem): Run {
  if (p.start === p.goal) {
    yield t.reach(p.start, -1, 0, 0);
    yield* markPath(t, [p.start], 7);
    return;
  }
  const n = p.space.nodeCount();
  const makeSide = () => ({
    dist: new Float64Array(n).fill(INF_DISTANCE),
    parent: new Int32Array(n).fill(-1),
    done: new Uint8Array(n),
    queue: new MinHeap(), // (doubled key, node)
  });
  const sides = [makeSide(), makeSide()]; // 0 = from the start, 1 = from the goal (along reversed edges)
  // 2 p(v), and the doubled key of v on side s
  const potential = (v: number) => estimate(p, v, p.goal) - estimate(p, p.start, v);
  const key = (s: number, d: number, v: number) => 2 * d + (s === 0 ? 1 : -1) * potential(v);
  const owner = new Int32Array(n).fill(-1); // which side the drawing shows for a node
  sides[0].dist[p.start] = 0;
  sides[1].dist[p.goal] = 0;
  sides[0].queue.push(key(0, 0, p.start), p.start);
  sides[1].queue.push(key(1, 0, p.goal), p.goal);
  owner[p.start] = 0;
  owner[p.goal] = 1;
  yield t.reach(p.start, -1, 0, 0);
  yield t.reach(p.goal, -1, 0, 0, NodeMark.FrontierB);

  let mu = INF_DISTANCE;
  let meetFrom = -1; // the best path so far: start .. meetFrom -> meetTo .. goal
  let meetTo = -1;
  for (;;) {
    for (const side of sides) {
      while (!side.queue.empty && side.done[side.queue.top()[1]]) side.queue.pop();
    }
    if (sides[0].queue.empty || sides[1].queue.empty) break;
    const top0 = sides[0].queue.top()[0];
    const top1 = sides[1].queue.top()[0];
    if (mu < INF_DISTANCE && top0 + top1 >= 2 * mu) {
      yield t.message(
        `Stop: the smallest keys add up to ${((top0 + top1) / 2).toFixed(1)}, no cheaper than the best path ${mu}`,
        6,
      );
      break;
    }
    const s = top0 <= top1 ? 0 : 1;
    const side = sides[s];
    const other = sides[1 - s];
    const u = side.queue.pop()[1];
    side.done[u] = 1;
    t.beginStep();
    if (owner[u] === s) yield t.mark(u, s === 0 ? NodeMark.Visited : NodeMark.VisitedB, 3);
    const arcs = s === 0 ? p.space.neighbors(u) : p.space.predecessors(u);
    const d = side.dist[u];
    for (const arc of arcs) {
      const v = arc.to;
      if (!side.done[v] && d + arc.cost < side.dist[v]) {
        side.dist[v] = d + arc.cost;
        side.parent[v] = u;
        side.queue.push(key(s, d + arc.cost, v), v);
        if (owner[v] === -1 || owner[v] === s) {
          owner[v] = s;
          yield t.reach(v, u, d + arc.cost, 4, s === 0 ? NodeMark.Frontier : NodeMark.FrontierB);
        }
      }
      if (other.dist[v] < INF_DISTANCE && d + arc.cost + other.dist[v] < mu) {
        mu = d + arc.cost + other.dist[v];
        meetFrom = s === 0 ? u : v;
        meetTo = s === 0 ? v : u;
        yield t.message(`The searches meet: a path of cost ${mu}`, 5);
      }
    }
  }
  if (meetFrom === -1) {
    yield* noPath(t, 8);
    return;
  }
  const nodes: number[] = [];
  for (let v = meetFrom; v !== -1; v = sides[0].parent[v]) nodes.push(v);
  nodes.reverse();
  for (let v = meetTo; v !== -1; v = sides[1].parent[v]) nodes.push(v);
  yield* markPath(t, nodes, 7);
}

/**
 * Beam search: breadth-first by layers, but each layer keeps only the BEAM_WIDTH cells with the
 * lowest h; the rest are dropped for good. Little memory, often fast, but not complete: when every
 * way to the goal has been dropped it fails although a path exists.
 */
const BEAM_WIDTH = 4;

function* beamSearch(t: GraphTracer, p: SearchProblem): Run {
  yield t.reach(p.start, -1, 0, 0);
  let layer = [p.start];
  for (let depth = 0; layer.length > 0; depth++) {
    t.beginStep();
    yield t.message(`Layer ${depth}: ${layer.length} cells in the beam`, 1);
    const next: [number, number][] = []; // (h, cell) in the order found
    for (const u of layer) {
      yield t.mark(u, NodeMark.Visited, 2);
      if (u === p.goal) {
        yield* markPath(t, chainTo(t, u), 2);
        return;
      }
      for (const arc of p.space.neighbors(u)) {
        if (t.markOf(arc.to) === NodeMark.Unseen) {
          yield t.reach(arc.to, u, t.distanceOf(u) + arc.cost, 3);
          next.push([estimate(p, arc.to, p.goal), arc.to]);
        }
      }
    }
    next.sort((a, b) => a[0] - b[0]); // stable, as std::ranges::stable_sort
    layer = [];
    for (let i = 0; i < next.length; i++) {
      if (i < BEAM_WIDTH) layer.push(next[i][1]);
      else yield t.mark(next[i][1], NodeMark.Scanned, 4);
    }
  }
  t.beginStep();
  t.path = [];
  yield t.message(
    'Beam search failed: every way to the goal fell out of the beam (it is not complete)',
    5,
  );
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
    run: (t, p) => weightedAStar(t, p, 10),
  },
  {
    id: 'weighted_astar',
    name: 'Weighted A*',
    family: 'Informed (heuristic)',
    description:
      'A* that counts the estimate w times: f = g + w h (w from 1 to 5, 2 by default). It heads for the goal more directly and expands far fewer nodes, but gives up the guarantee: the path can cost up to w times the cheapest. Between A* (w = 1) and greedy best-first (w = infinity).',
    pseudocode: [
      'g[start] = 0; open = [(w h(start), start)]',
      'while open is not empty:',
      '  u = pop lowest f = g + w h',
      '  if u closed: skip (outdated entry)',
      '  close u; if u == goal: follow the parents back',
      '  for each neighbour v, cost w:',
      '    if g[u] + w < g[v]: g[v] = g[u] + w; parent[v] = u; push',
      'no path',
    ],
    time: 'O(E log V)',
    space: 'O(V)',
    optimality: Optimality.None, // at most w times the cheapest cost
    usesHeuristic: true,
    usesWeight: true,
    stepUnit: 'expansion',
    run: (t, p) => weightedAStar(t, p, Math.min(50, Math.max(10, p.weightTenths ?? 20))),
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
  {
    id: 'bidirectional_astar',
    name: 'Bidirectional A*',
    family: 'Informed (heuristic)',
    description:
      'A* from the start and from the goal at once (orange: from the goal), each guided towards the other end by the average of the two estimates, p(v) = (h(v, goal) - h(start, v)) / 2. That turns it into bidirectional Dijkstra on costs adjusted by p, so the usual rule stops it exactly: when the two smallest keys add up to the best path found. Cheapest path with a consistent heuristic.',
    pseudocode: [
      'dist_f[start] = dist_b[goal] = 0; mu = infinity',
      'p(v) = (h(v, goal) - h(start, v)) / 2; keys: d_f + p forward, d_b - p backward',
      'while both queues are not empty:',
      '  side = the smaller key; u = pop it; visit u',
      '  for each edge u -> v (reversed for the goal side): relax dist_side[v]',
      '    if v was reached from the other side: mu = min(mu, path through u, v)',
      '  stop when min key_f + min key_b >= mu',
      'path: start .. meeting edge .. goal',
      'no path',
    ],
    time: 'O((V + E) log V)',
    space: 'O(V)',
    optimality: Optimality.Cost,
    usesHeuristic: true,
    stepUnit: 'expansion',
    run: bidirectionalAStar,
  },
];

/** The grid tab's extra (not a complete search, so not raced) */
export const BEAM_SEARCHES: PathAlgorithm[] = [
  {
    id: 'beam',
    name: 'Beam search (width 4)',
    family: 'Informed (heuristic)',
    description:
      'Breadth-first by layers, but every layer keeps only the 4 cells with the lowest heuristic and drops the rest for good (grey). Needs little memory and often finds a path quickly, but it is not complete: when every way to the goal fell out of the beam it fails although there is a path.',
    pseudocode: [
      'beam = [start]',
      'while the beam is not empty:',
      '  visit each cell of the beam (stop at the goal)',
      '  add their unseen neighbours to the next layer',
      '  keep the 4 with the lowest h, drop the rest for good',
      'failed: the goal fell out of the beam',
    ],
    time: 'O(d b log b)',
    space: 'O(b)',
    optimality: Optimality.None,
    usesHeuristic: true,
    gridOnly: true,
    stepUnit: 'layer',
    run: beamSearch,
  },
];
