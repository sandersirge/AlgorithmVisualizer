// Searches that know nothing about where the goal is
import { GraphTracer, INF_DISTANCE, NodeMark } from '../graph-state';
import { SearchProblem } from '../search-space';
import { MinHeap, Optimality, PathAlgorithm, Run, chainTo, markPath, noPath } from './common';

function* breadthFirst(t: GraphTracer, p: SearchProblem): Run {
  const queue = [p.start];
  let head = 0;
  yield t.reach(p.start, -1, 0, 0);
  while (head < queue.length) {
    const u = queue[head++];
    t.beginStep();
    yield t.mark(u, NodeMark.Visited, 2);
    if (u === p.goal) {
      yield* markPath(t, chainTo(t, u), 3);
      return;
    }
    for (const arc of p.space.neighbors(u)) {
      if (t.markOf(arc.to) === NodeMark.Unseen) {
        yield t.reach(arc.to, u, t.distanceOf(u) + 1, 5);
        queue.push(arc.to);
      }
    }
  }
  yield* noPath(t, 6);
}

function* depthFirst(t: GraphTracer, p: SearchProblem): Run {
  const stack = [p.start];
  yield t.reach(p.start, -1, 0, 0);
  while (stack.length > 0) {
    const u = stack.pop()!;
    if (t.markOf(u) === NodeMark.Visited) continue;
    t.beginStep();
    yield t.mark(u, NodeMark.Visited, 3);
    if (u === p.goal) {
      yield* markPath(t, chainTo(t, u), 3);
      return;
    }
    // Pushed in reverse so the first neighbour is explored first
    const arcs = p.space.neighbors(u);
    for (let k = arcs.length - 1; k >= 0; k--) {
      const arc = arcs[k];
      if (t.markOf(arc.to) !== NodeMark.Visited) {
        yield t.reach(arc.to, u, t.distanceOf(u) + 1, 4);
        stack.push(arc.to);
      }
    }
  }
  yield* noPath(t, 5);
}

function* bidirectionalBreadthFirst(t: GraphTracer, p: SearchProblem): Run {
  if (p.start === p.goal) {
    yield t.reach(p.start, -1, 0, 0);
    yield* markPath(t, [p.start], 6);
    return;
  }
  // Forward search from the start (Frontier/Visited) and backward from the goal (FrontierB/VisitedB).
  // A backward node's parent is its next node towards the goal.
  let forward = [p.start];
  let backward = [p.goal];
  yield t.reach(p.start, -1, 0, 0);
  yield t.reach(p.goal, -1, 0, 0, NodeMark.FrontierB);
  const seenForward = (v: number): boolean =>
    t.markOf(v) === NodeMark.Frontier || t.markOf(v) === NodeMark.Visited;
  const seenBackward = (v: number): boolean =>
    t.markOf(v) === NodeMark.FrontierB || t.markOf(v) === NodeMark.VisitedB;
  while (forward.length > 0 && backward.length > 0) {
    const fromStart = forward.length <= backward.length;
    const level = fromStart ? forward : backward;
    const next: number[] = [];
    let best = INF_DISTANCE;
    let meeting: [number, number] = [-1, -1]; // (forward node, backward node)
    t.beginStep();
    for (const u of level) {
      yield t.mark(u, fromStart ? NodeMark.Visited : NodeMark.VisitedB, 2);
      const arcs = fromStart ? p.space.neighbors(u) : p.space.predecessors(u);
      for (const arc of arcs) {
        const v = arc.to;
        const otherSide = fromStart ? seenBackward(v) : seenForward(v);
        if (otherSide) {
          const total = t.distanceOf(u) + 1 + t.distanceOf(v);
          if (total < best) {
            best = total;
            meeting = fromStart ? [u, v] : [v, u];
            yield t.message('The searches meet', 4);
          }
        } else if (t.markOf(v) === NodeMark.Unseen) {
          yield t.reach(
            v,
            u,
            t.distanceOf(u) + 1,
            5,
            fromStart ? NodeMark.Frontier : NodeMark.FrontierB,
          );
          next.push(v);
        }
      }
    }
    if (meeting[0] !== -1) {
      const nodes = chainTo(t, meeting[0]);
      // The backward half: follow the parents from the meeting node to the goal
      for (let v = meeting[1]; v !== -1; v = t.parentOf(v)) nodes.push(v);
      yield* markPath(t, nodes, 6);
      return;
    }
    if (fromStart) forward = next;
    else backward = next;
  }
  yield* noPath(t, 7);
}

function* dijkstra(t: GraphTracer, p: SearchProblem): Run {
  const queue = new MinHeap(); // (distance, node)
  yield t.reach(p.start, -1, 0, 0);
  queue.push(0, p.start);
  while (!queue.empty) {
    const [d, u] = queue.pop();
    if (t.markOf(u) === NodeMark.Visited) continue; // an outdated entry: u was reached more cheaply since
    t.beginStep();
    yield t.mark(u, NodeMark.Visited, 4);
    if (u === p.goal) {
      yield* markPath(t, chainTo(t, u), 4);
      return;
    }
    for (const arc of p.space.neighbors(u)) {
      if (t.markOf(arc.to) !== NodeMark.Visited && d + arc.cost < t.distanceOf(arc.to)) {
        yield t.reach(arc.to, u, d + arc.cost, 6);
        queue.push(d + arc.cost, arc.to);
      }
    }
  }
  yield* noPath(t, 7);
}

// Dijkstra from both ends at once; each round the side whose queue holds the smaller distance
// expands. Every edge scanned between the two sides is a candidate path (mu = its total cost); the
// search stops once the two queue minimums together cannot beat mu. The distances of each side are
// kept here (a node can be reached from both), the tracer shows the side that reached it first.
function* bidirectionalDijkstra(t: GraphTracer, p: SearchProblem): Run {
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
    queue: new MinHeap(),
  });
  const sides = [makeSide(), makeSide()]; // 0 = from the start, 1 = from the goal (along reversed edges)
  const owner = new Int32Array(n).fill(-1); // which side the drawing shows for a node
  sides[0].dist[p.start] = 0;
  sides[1].dist[p.goal] = 0;
  sides[0].queue.push(0, p.start);
  sides[1].queue.push(0, p.goal);
  owner[p.start] = 0;
  owner[p.goal] = 1;
  yield t.reach(p.start, -1, 0, 0);
  yield t.reach(p.goal, -1, 0, 0, NodeMark.FrontierB);

  let mu = INF_DISTANCE;
  let meetFrom = -1; // the best path so far: start .. meetFrom -> meetTo .. goal
  let meetTo = -1;
  for (;;) {
    // Drop outdated queue entries
    for (const side of sides) {
      while (!side.queue.empty && side.done[side.queue.top()[1]]) side.queue.pop();
    }
    if (sides[0].queue.empty || sides[1].queue.empty) break;
    const top0 = sides[0].queue.top()[0];
    const top1 = sides[1].queue.top()[0];
    if (top0 + top1 >= mu) {
      yield t.message(
        `Stop: the queues' minimums ${top0} + ${top1} cannot beat the best path ${mu}`,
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
      // A node this side has finished keeps its parent: with a negative edge it could get a cheaper
      // distance, and its parents would form a cycle that the path could not be read back from
      if (!side.done[v] && d + arc.cost < side.dist[v]) {
        side.dist[v] = d + arc.cost;
        side.parent[v] = u;
        side.queue.push(d + arc.cost, v);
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

export const UNINFORMED_SEARCHES: PathAlgorithm[] = [
  {
    id: 'bfs',
    name: 'Breadth-first search',
    family: 'Uninformed',
    description:
      'Explores in rings: first every node one step away, then two steps, and so on, using a queue. Finds the path with the fewest steps but ignores the weights.',
    pseudocode: [
      'queue = [start]; mark start seen',
      'while queue is not empty:',
      '  u = queue.pop_front()',
      '  if u == goal: follow the parents back',
      '  for each neighbour v of u:',
      '    if v not seen: parent[v] = u; queue.push(v)',
      'no path',
    ],
    time: 'O(V + E)',
    space: 'O(V)',
    optimality: Optimality.Hops,
    ignoresWeights: true,
    stepUnit: 'expansion',
    run: breadthFirst,
  },
  {
    id: 'dfs',
    name: 'Depth-first search',
    family: 'Uninformed',
    description:
      'Follows one direction as deep as it can with a stack and backtracks at dead ends. Finds a path if there is one, but usually a long, winding one.',
    pseudocode: [
      'stack = [start]',
      'while stack is not empty:',
      '  u = stack.pop()',
      '  if u visited: skip; else visit u (stop at the goal)',
      '  for each neighbour v not visited: parent[v] = u; stack.push(v)',
      'no path',
    ],
    time: 'O(V + E)',
    space: 'O(V)',
    optimality: Optimality.None,
    ignoresWeights: true,
    stepUnit: 'expansion',
    run: depthFirst,
  },
  {
    id: 'bidirectional_bfs',
    name: 'Bidirectional BFS',
    family: 'Uninformed',
    description:
      'Two breadth-first searches, one from the start and one from the goal (other colour), always growing the smaller one by a whole ring. They stop when they meet; two small circles cover far fewer nodes than one big one.',
    pseudocode: [
      'front = [start], back = [goal]',
      'while both are not empty:',
      '  expand the smaller side by one level',
      '  for each neighbour v:',
      '    if the other side has seen v: they meet',
      '    elif v unseen: add v to this side',
      '  after a meeting: join both halves into the path',
      'no path',
    ],
    time: 'O(b^(d/2))',
    space: 'O(b^(d/2))',
    optimality: Optimality.Hops,
    ignoresWeights: true,
    stepUnit: 'level',
    run: bidirectionalBreadthFirst,
  },
  {
    id: 'dijkstra',
    name: 'Dijkstra',
    family: 'Uninformed',
    description:
      'Always expands the unvisited node with the smallest known distance (a priority queue), so every visited node has its final, cheapest distance. Finds the cheapest path with non-negative weights.',
    pseudocode: [
      'dist[start] = 0; queue = [(0, start)]',
      'while queue is not empty:',
      '  (d, u) = queue.pop_min()',
      '  if u visited: skip (outdated entry)',
      '  visit u; if u == goal: follow the parents back',
      '  for each neighbour v, cost w:',
      '    if d + w < dist[v]: dist[v] = d + w; parent[v] = u; push',
      'no path',
    ],
    time: 'O((V + E) log V)',
    space: 'O(V)',
    optimality: Optimality.Cost,
    stepUnit: 'expansion',
    run: dijkstra,
  },
  {
    id: 'bidijkstra',
    name: 'Bidirectional Dijkstra',
    family: 'Uninformed',
    description:
      'Dijkstra from the start and from the goal at the same time (orange: from the goal), always growing the side with the smaller distance. When the two meet, the best connection found is not yet final: the search stops only once the two smallest queue distances add up to at least its cost. Explores about half the area of Dijkstra.',
    pseudocode: [
      'dist_f[start] = dist_b[goal] = 0; mu = infinity',
      'while both queues are not empty:',
      '  side = the queue with the smaller minimum; u = its pop_min()',
      '  visit u from that side',
      '  for each edge u -> v (reversed for the goal side): relax dist_side[v]',
      '    if v was reached from the other side: mu = min(mu, path through u, v)',
      '  stop when min_f + min_b >= mu',
      'path: start .. meeting edge .. goal',
      'no path',
    ],
    time: 'O((V + E) log V)',
    space: 'O(V)',
    optimality: Optimality.Cost,
    stepUnit: 'expansion',
    run: bidirectionalDijkstra,
  },
];
