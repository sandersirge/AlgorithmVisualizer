// Jump point search: A* on a uniform-cost grid that skips over cells in straight lines
import { GraphTracer, NodeMark } from '../graph-state';
import { Grid } from '../grid';
import { SearchProblem } from '../search-space';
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

const sign = (v: number): number => (v > 0 ? 1 : 0) - (v < 0 ? 1 : 0);

// Scans from (x, y), arriving from (px, py), in that direction until it finds a jump point (a cell
// with a forced neighbour, or the goal) or hits a wall. Records every scanned cell. Diagonal moves
// follow the grid's rule: only when both straight cells beside the move are open.
class Jumper {
  constructor(
    private readonly g: Grid,
    private readonly goal: number,
    private readonly scanned: number[],
  ) {}

  jump(x: number, y: number, px: number, py: number): number {
    const g = this.g;
    for (;;) {
      const dx = x - px;
      const dy = y - py;
      if (!g.open(x, y)) return -1;
      const cell = g.index(x, y);
      this.scanned.push(cell);
      if (cell === this.goal) return cell;
      if (g.diagonal) {
        if (dx !== 0 && dy !== 0) {
          // Moving diagonally: a jump point if a straight scan from here finds one
          if (this.jump(x + dx, y, x, y) !== -1 || this.jump(x, y + dy, x, y) !== -1) return cell;
        } else if (dx !== 0) {
          if (
            (g.open(x, y - 1) && !g.open(x - dx, y - 1)) ||
            (g.open(x, y + 1) && !g.open(x - dx, y + 1))
          ) {
            return cell;
          }
        } else if (
          (g.open(x - 1, y) && !g.open(x - 1, y - dy)) ||
          (g.open(x + 1, y) && !g.open(x + 1, y - dy))
        ) {
          return cell;
        }
        // Continue only if the next move is allowed (a straight move needs just the next cell)
        if (!(g.open(x + dx, y) && g.open(x, y + dy))) return -1;
      } else if (dx !== 0) {
        if (
          (g.open(x, y - 1) && !g.open(x - dx, y - 1)) ||
          (g.open(x, y + 1) && !g.open(x - dx, y + 1))
        ) {
          return cell;
        }
      } else {
        if (
          (g.open(x - 1, y) && !g.open(x - 1, y - dy)) ||
          (g.open(x + 1, y) && !g.open(x + 1, y - dy))
        ) {
          return cell;
        }
        // Moving vertically: a jump point if a horizontal scan finds one
        if (this.jump(x + 1, y, x, y) !== -1 || this.jump(x - 1, y, x, y) !== -1) return cell;
      }
      px = x;
      py = y;
      x += dx;
      y += dy;
    }
  }
}

// The directions worth scanning from a cell reached from its parent (pruned neighbours);
// all directions at the start
function prunedNeighbors(g: Grid, cell: number, parent: number): [number, number][] {
  const x = g.xOf(cell);
  const y = g.yOf(cell);
  const out: [number, number][] = [];
  const add = (nx: number, ny: number): void => {
    if (g.open(nx, ny)) out.push([nx, ny]);
  };
  if (parent === -1) {
    for (const arc of g.neighbors(cell)) out.push([g.xOf(arc.to), g.yOf(arc.to)]);
    return out;
  }
  const dx = sign(x - g.xOf(parent));
  const dy = sign(y - g.yOf(parent));
  if (g.diagonal) {
    if (dx !== 0 && dy !== 0) {
      const openY = g.open(x, y + dy);
      const openX = g.open(x + dx, y);
      add(x, y + dy);
      add(x + dx, y);
      if (openX && openY) add(x + dx, y + dy);
    } else if (dx !== 0) {
      if (g.open(x + dx, y)) {
        add(x + dx, y);
        if (g.open(x, y - 1)) add(x + dx, y - 1);
        if (g.open(x, y + 1)) add(x + dx, y + 1);
      }
      add(x, y - 1);
      add(x, y + 1);
    } else {
      if (g.open(x, y + dy)) {
        add(x, y + dy);
        if (g.open(x - 1, y)) add(x - 1, y + dy);
        if (g.open(x + 1, y)) add(x + 1, y + dy);
      }
      add(x - 1, y);
      add(x + 1, y);
    }
  } else if (dx !== 0) {
    add(x, y - 1);
    add(x, y + 1);
    add(x + dx, y);
  } else {
    add(x - 1, y);
    add(x + 1, y);
    add(x, y + dy);
  }
  return out;
}

// The cells on the straight or diagonal lines between consecutive jump points
function fillIn(g: Grid, jumpPoints: number[]): number[] {
  const cells: number[] = [];
  for (let i = 0; i < jumpPoints.length; i++) {
    if (i === 0) {
      cells.push(jumpPoints[0]);
      continue;
    }
    let x = g.xOf(jumpPoints[i - 1]);
    let y = g.yOf(jumpPoints[i - 1]);
    const tx = g.xOf(jumpPoints[i]);
    const ty = g.yOf(jumpPoints[i]);
    while (x !== tx || y !== ty) {
      x += sign(tx - x);
      y += sign(ty - y);
      cells.push(g.index(x, y));
    }
  }
  return cells;
}

function* jumpPointSearch(t: GraphTracer, p: SearchProblem): Run {
  if (!p.grid) {
    yield t.message('Jump point search works on grids only', -1);
    yield* noPath(t, 7);
    return;
  }
  const g = p.grid;
  const open = new MinHeap();
  let order = 0;
  yield t.reach(p.start, -1, 0, 0);
  open.push(estimate(p, p.start, p.goal), 0, order++, p.start);
  const scanned: number[] = [];
  const jumper = new Jumper(g, p.goal, scanned);
  while (!open.empty) {
    const u = open.pop()[3];
    if (t.markOf(u) === NodeMark.Visited) continue;
    t.beginStep();
    yield t.mark(u, NodeMark.Visited, 2);
    if (u === p.goal) {
      yield* markPath(t, fillIn(g, chainTo(t, u)), 3);
      return;
    }
    for (const [nx, ny] of prunedNeighbors(g, u, t.parentOf(u))) {
      scanned.length = 0;
      const jumpPoint = jumper.jump(nx, ny, g.xOf(u), g.yOf(u));
      for (const cell of scanned) {
        if (t.markOf(cell) === NodeMark.Unseen && cell !== jumpPoint)
          yield t.mark(cell, NodeMark.Scanned, 5);
      }
      if (jumpPoint === -1 || t.markOf(jumpPoint) === NodeMark.Visited) continue;
      const gCost = t.distanceOf(u) + g.lineCost(u, jumpPoint);
      if (gCost < t.distanceOf(jumpPoint)) {
        yield t.reach(jumpPoint, u, gCost, 6);
        const h = estimate(p, jumpPoint, p.goal);
        open.push(gCost + h, h, order++, jumpPoint);
      }
    }
  }
  yield* noPath(t, 7);
}

export const GRID_SEARCHES: PathAlgorithm[] = [
  {
    id: 'jps',
    name: 'Jump point search',
    family: 'Grid only',
    description:
      'A* for uniform-cost grids that does not add every neighbour: it scans in straight and diagonal lines (light cells) and only stops at jump points, cells where a wall forces a turn. Same shortest path as A*, far fewer queue operations. Ignores weights.',
    pseudocode: [
      'open = [start]',
      'while open is not empty:',
      '  u = pop lowest f = g + h',
      '  if u == goal: fill in the cells between the jump points',
      '  for each pruned neighbour direction d of u:',
      '    jp = jump(u, d): scan to a forced neighbour, goal or wall',
      '    if g[u] + dist(u, jp) < g[jp]: parent[jp] = u; push jp',
      'no path',
    ],
    time: 'O(E log V)',
    space: 'O(V)',
    optimality: Optimality.Cost, // when every weight is 1
    usesHeuristic: true,
    gridOnly: true,
    ignoresWeights: true,
    stepUnit: 'expansion',
    run: jumpPointSearch,
  },
];
