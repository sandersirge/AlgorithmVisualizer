// Maze solvers: dead-end filling and the wall followers (src/core/paths/maze_solvers.cpp)
import { GraphTracer, NodeMark } from '../graph-state';
import { STRAIGHT_COST } from '../grid';
import { SearchProblem } from '../search-space';
import { Optimality, PathAlgorithm, Run, markPath, noPath } from './common';

/**
 * Dead-end filling: a dead end (an open cell other than the start and goal with at most one open
 * neighbour) cannot lie on a path between them, so it is filled, which may turn its neighbour into a
 * dead end. Rounds fill all current dead ends at once until none are left. What stays open contains
 * every simple path from the start to the goal: the solution corridor in a perfect maze, plus the
 * loops of an imperfect one. A breadth-first search over it gives the path with the fewest steps.
 */
function* deadEndFilling(t: GraphTracer, p: SearchProblem): Run {
  const n = p.space.nodeCount();
  const filled = new Uint8Array(n);
  const isDeadEnd = (cell: number): boolean => {
    if (cell === p.start || cell === p.goal || filled[cell]) return false;
    if (p.grid && p.grid.isWall(cell)) return false;
    let open = 0;
    for (const arc of p.space.neighbors(cell)) open += filled[arc.to] ? 0 : 1;
    return open <= 1;
  };
  // Round 1 looks at every cell, later rounds at the neighbours of the cells just filled
  let candidates = Array.from({ length: n }, (_, i) => i);
  const queuedIn = new Int32Array(n); // the round a cell was last queued for
  let total = 0;
  for (let round = 1; ; round++) {
    const deadEnds = candidates.filter(isDeadEnd);
    t.beginStep();
    yield t.message(
      deadEnds.length === 0
        ? `Round ${round}: no dead ends left`
        : `Round ${round}: fill ${deadEnds.length} dead ends`,
      1,
    );
    if (deadEnds.length === 0) break;
    candidates = [];
    for (const cell of deadEnds) {
      filled[cell] = 1;
      total++;
      yield t.mark(cell, NodeMark.Visited, 2);
    }
    for (const cell of deadEnds) {
      for (const arc of p.space.neighbors(cell)) {
        if (!filled[arc.to] && queuedIn[arc.to] !== round) {
          queuedIn[arc.to] = round;
          candidates.push(arc.to);
        }
      }
    }
  }
  yield t.message(`${total} cells filled: what is left holds every path`, 3);
  // The fewest steps over the cells left open
  const parent = new Int32Array(n).fill(-2);
  const queue = [p.start];
  parent[p.start] = -1;
  for (let head = 0; head < queue.length && parent[p.goal] === -2; head++) {
    const u = queue[head];
    for (const arc of p.space.neighbors(u)) {
      if (!filled[arc.to] && parent[arc.to] === -2) {
        parent[arc.to] = u;
        queue.push(arc.to);
      }
    }
  }
  if (parent[p.goal] === -2) {
    yield* noPath(t, 5);
    return;
  }
  const nodes: number[] = [];
  for (let v = p.goal; v !== -1; v = parent[v]) nodes.push(v);
  nodes.reverse();
  yield* markPath(t, nodes, 4);
}

// The four directions clockwise from north, as Grid.neighbors lists the straight moves
const DX = [0, 1, 0, -1];
const DY = [-1, 0, 1, 0];

/**
 * Wall follower: an agent keeps one hand on the wall. Each move it turns towards that hand if it
 * can, else goes straight, else turns away, else back. In a perfect maze (and whenever the start and
 * goal are on the same connected wall) this reaches the goal. Otherwise it circles around an island
 * of walls forever: it stops when it stands in the same cell facing the same way a second time. The
 * path is the walk with its detours (loops) erased. Moves are straight only; group 1 is the agent,
 * group 0 the cells it walked.
 */
function* wallFollower(t: GraphTracer, p: SearchProblem, left: boolean): Run {
  if (!p.grid) {
    yield t.message('The wall follower works on grids only', -1);
    yield* noPath(t, 6);
    return;
  }
  const grid = p.grid;
  const n = grid.nodeCount();
  const seen = new Uint8Array(n * 4); // (cell, direction) states
  const walk = [p.start]; // loop-erased
  const indexInWalk = new Int32Array(n).fill(-1);
  indexInWalk[p.start] = 0;
  let cell = p.start;
  let facing = 0;
  let moves = 0;
  yield t.reach(p.start, -1, 0, 0);
  yield t.mark(p.start, NodeMark.Visited, 0);
  yield t.group(p.start, 1, 0);
  const turns = [left ? 3 : 1, 0, left ? 1 : 3, 2];
  while (cell !== p.goal) {
    const state = cell * 4 + facing;
    if (seen[state]) {
      t.beginStep();
      t.path = [];
      yield t.message(
        `Going in circles: ${moves} moves and back in the same cell facing the same way. The wall it follows does not lead to the goal`,
        2,
      );
      return;
    }
    seen[state] = 1;
    let next = -1;
    for (const turn of turns) {
      const d = (facing + turn) % 4;
      const x = grid.xOf(cell) + DX[d];
      const y = grid.yOf(cell) + DY[d];
      if (grid.open(x, y)) {
        next = grid.index(x, y);
        facing = d;
        break;
      }
    }
    if (next === -1) {
      t.beginStep();
      t.path = [];
      yield t.message('Walled in: the agent cannot move', 3);
      return;
    }
    t.beginStep();
    moves++;
    yield t.group(cell, 0, 4);
    if (t.markOf(next) === NodeMark.Unseen) {
      // A new cell: the cost of the walk so far, and visited
      yield t.reach(next, cell, t.distanceOf(cell) + STRAIGHT_COST * grid.weight(next), 4);
      yield t.mark(next, NodeMark.Visited, 4);
    }
    yield t.group(next, 1, 4);
    // Erase the loop when the walk comes back to a cell on it
    const at = indexInWalk[next];
    if (at !== -1) {
      while (walk.length > at + 1) indexInWalk[walk.pop()!] = -1;
    } else {
      indexInWalk[next] = walk.length;
      walk.push(next);
    }
    cell = next;
  }
  yield t.message(`At the goal after ${moves} moves; the path drops the detours`, 5);
  yield* markPath(t, walk, 5);
}

function wallFollowerEntry(left: boolean): PathAlgorithm {
  return {
    id: left ? 'wall_follower_left' : 'wall_follower_right',
    name: left ? 'Wall follower (left hand)' : 'Wall follower (right hand)',
    family: 'Maze solvers',
    description: left
      ? 'Walks with the left hand on the wall: turn left if possible, else straight, else right, else back. Solves every perfect maze, by walking its dead ends too; in a maze with loops it can circle an island forever, so it stops when it is back in a cell facing the same way. The path drops the detours.'
      : 'Walks with the right hand on the wall: turn right if possible, else straight, else left, else back. Solves every perfect maze, by walking its dead ends too; in a maze with loops it can circle an island forever, so it stops when it is back in a cell facing the same way. The path drops the detours.',
    pseudocode: [
      'face north at the start',
      'while not at the goal:',
      '  if here facing this way before: going in circles, stop',
      left
        ? '  turn left, else straight, else right, else back (walled in: stop)'
        : '  turn right, else straight, else left, else back (walled in: stop)',
      '  step forward',
      'path: the walk without its loops',
      'no path',
    ],
    time: 'O(V)',
    space: 'O(V)',
    optimality: Optimality.None,
    gridOnly: true,
    walks: true,
    stepUnit: 'move',
    run: (t, p) => wallFollower(t, p, left),
  };
}

export const MAZE_SOLVERS: PathAlgorithm[] = [
  {
    id: 'dead_end_filling',
    name: 'Dead-end filling',
    family: 'Maze solvers',
    description:
      "Fills the maze's dead ends (cells with one open neighbour) round by round; filling one can make its neighbour a dead end, so whole blind corridors fill up. What stays open holds every path: in a perfect maze exactly the solution. Looks at the maze, not at the goal's direction, and ignores weights.",
    pseudocode: [
      'repeat:',
      '  dead ends = open cells (not start or goal) with <= 1 open neighbour',
      '  fill them (stop when there are none)',
      'the open cells left hold every path',
      'path: breadth-first search over them',
      'no path',
    ],
    time: 'O(V + E)',
    space: 'O(V)',
    optimality: Optimality.Hops,
    gridOnly: true,
    ignoresWeights: true,
    stepUnit: 'round',
    run: deadEndFilling,
  },
];

/** The grid tab's extras (they can fail although there is a path, so they are not raced) */
export const WALL_FOLLOWERS: PathAlgorithm[] = [wallFollowerEntry(true), wallFollowerEntry(false)];
