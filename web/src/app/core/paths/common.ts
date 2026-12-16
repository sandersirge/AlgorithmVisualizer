import { CallSignature } from '../call-stack';
import { Event } from '../event';
import { GraphTracer, NodeMark } from '../graph-state';
import { DIAGONAL_COST, Grid, STRAIGHT_COST } from '../grid';
import { Heuristic, SearchProblem } from '../search-space';

export type Run = Generator<Event, void, undefined>;

/** What kind of path an algorithm guarantees */
export enum Optimality {
  Cost, // the cheapest path (weights count)
  Hops, // the path with the fewest steps (weights are ignored)
  None, // some path, not necessarily a short one
}

/** Everything the app shows about a path search algorithm, and the algorithm itself */
export interface PathAlgorithm {
  id: string;
  name: string;
  family: string;
  description: string;
  pseudocode: string[];
  time: string; // complexity, V = nodes, E = edges
  space: string;
  optimality: Optimality;
  usesHeuristic?: boolean;
  gridOnly?: boolean; // needs SearchProblem.grid (jump point search)
  ignoresWeights?: boolean; // treats every move as cost 1 step (BFS, JPS)
  negativeWeights?: boolean; // correct with negative edge weights (Bellman-Ford)
  /** Repairs its result when cell costs change during the run (SearchProblem.changes): LPA*, D* Lite */
  dynamic?: boolean;
  /**
   * Walks an agent along the path, replanning when its way gets blocked (D* Lite). The agent's cell
   * is node group 1, the cells it walked group 0.
   */
  walks?: boolean;
  /** Weighted A*: reads the weight w of f = g + w h (SearchProblem.weightTenths) */
  usesWeight?: boolean;
  /**
   * Theta*: consecutive path cells need not be neighbours, only see each other (lineOfSight); the
   * path is drawn as straight segments and costs segmentCost per segment
   */
  anyAngle?: boolean;
  /**
   * Runs on the grid's cell graph (GridGraph, core/grid-graph.ts) and marks its edges (spanning
   * trees, components): the tracer needs GridGraph.edgeCount() edges, and there is no path
   */
  cellGraph?: boolean;
  /** What one coarse step is ("expansion", "round", ...); empty = no coarse steps */
  stepUnit?: string;
  /** The recursive functions whose calls the run pushes and pops; empty = no call stack panel */
  calls?: CallSignature[];
  run: (t: GraphTracer, p: SearchProblem) => Run;
}

/** Follows the parents from node back to the start: returns start .. node */
export function chainTo(t: GraphTracer, node: number): number[] {
  const chain: number[] = [];
  for (let v = node; v !== -1; v = t.parentOf(v)) {
    chain.push(v);
    if (chain.length > t.nodeCount()) break; // a cycle in the parents would be a bug; do not loop forever
  }
  return chain.reverse();
}

/** Marks the nodes as the path (in order) and stores them in the tracer */
export function* markPath(t: GraphTracer, nodes: number[], line: number): Run {
  t.beginStep();
  t.path = nodes;
  yield t.message(`Path found: ${nodes.length} nodes`, line);
  for (const node of nodes) yield t.mark(node, NodeMark.Path, line);
}

/** Ends a search that found nothing */
export function* noPath(t: GraphTracer, line: number): Run {
  t.beginStep();
  t.path = [];
  yield t.message('No path: the goal cannot be reached', line);
}

/**
 * A binary min-heap of number tuples ordered lexicographically, like std::priority_queue with
 * std::greater over pairs/tuples (so ties break the same way as in the desktop app)
 */
export class MinHeap {
  private readonly items: number[][] = [];

  get size(): number {
    return this.items.length;
  }
  get empty(): boolean {
    return this.items.length === 0;
  }
  top(): number[] {
    return this.items[0];
  }

  push(...item: number[]): void {
    const a = this.items;
    a.push(item);
    let i = a.length - 1;
    while (i > 0) {
      const parent = (i - 1) >> 1;
      if (!less(a[i], a[parent])) break;
      [a[i], a[parent]] = [a[parent], a[i]];
      i = parent;
    }
  }

  pop(): number[] {
    const a = this.items;
    const top = a[0];
    const last = a.pop()!;
    if (a.length > 0) {
      a[0] = last;
      let i = 0;
      for (;;) {
        const l = 2 * i + 1;
        const r = l + 1;
        let smallest = i;
        if (l < a.length && less(a[l], a[smallest])) smallest = l;
        if (r < a.length && less(a[r], a[smallest])) smallest = r;
        if (smallest === i) break;
        [a[i], a[smallest]] = [a[smallest], a[i]];
        i = smallest;
      }
    }
    return top;
  }
}

function less(a: number[], b: number[]): boolean {
  for (let k = 0; k < a.length; k++) {
    if (a[k] !== b[k]) return a[k] < b[k];
  }
  return false;
}

// ---- Heuristics (SearchProblem.heuristic) ---------------------------------------------------------

export const ALL_HEURISTICS: readonly Heuristic[] = [
  Heuristic.Default,
  Heuristic.Manhattan,
  Heuristic.Euclidean,
  Heuristic.Chebyshev,
  Heuristic.Octile,
  Heuristic.Zero,
];

const HEURISTIC_NAMES = [
  'Default (octile / Manhattan)',
  'Manhattan',
  'Euclidean',
  'Chebyshev',
  'Octile',
  'Zero (Dijkstra)',
];
const HEURISTIC_IDS = ['default', 'manhattan', 'euclidean', 'chebyshev', 'octile', 'zero'];

export function heuristicName(heuristic: Heuristic): string {
  return HEURISTIC_NAMES[heuristic];
}

/** For settings and the address: "default", "manhattan", "euclidean", "chebyshev", "octile", "zero" */
export function heuristicId(heuristic: Heuristic): string {
  return HEURISTIC_IDS[heuristic];
}

export function heuristicFromId(id: string): Heuristic | undefined {
  const index = HEURISTIC_IDS.indexOf(id);
  return index < 0 ? undefined : (index as Heuristic);
}

/** floor(sqrt(n)), exact for the integers the grids use */
export function floorSqrt(n: number): number {
  let r = Math.floor(Math.sqrt(n));
  while (r * r > n) r--;
  while ((r + 1) * (r + 1) <= n) r++;
  return r;
}

/**
 * The estimate from u to target the problem asks for, in move costs (10 per straight step):
 *   Manhattan  10 (dx + dy)               admissible only without diagonal moves
 *   Euclidean  floor(sqrt(98 (dx^2 + dy^2))), the straight line at 9.9 per cell so a diagonal step (14)
 *              never costs less: admissible
 *   Chebyshev  10 max(dx, dy)             admissible
 *   Octile     10 max + 4 min             admissible (exact on an open grid with diagonal moves)
 *   Zero       0                          A* becomes Dijkstra
 * All of them are consistent where admissible (cells weigh at least 1).
 */
export function estimate(p: SearchProblem, u: number, target: number): number {
  const heuristic = p.heuristic ?? Heuristic.Default;
  if (heuristic === Heuristic.Zero) return 0;
  if (heuristic === Heuristic.Default || !p.grid) return p.space.heuristic(u, target);
  const g = p.grid;
  const dx = Math.abs(g.xOf(u) - g.xOf(target));
  const dy = Math.abs(g.yOf(u) - g.yOf(target));
  switch (heuristic) {
    case Heuristic.Manhattan:
      return STRAIGHT_COST * (dx + dy);
    case Heuristic.Euclidean:
      // sqrt(98) = 14 / sqrt(2): a diagonal step is estimated at 14, never more than it costs
      return floorSqrt(98 * (dx * dx + dy * dy));
    case Heuristic.Chebyshev:
      return STRAIGHT_COST * Math.max(dx, dy);
    case Heuristic.Octile:
      return STRAIGHT_COST * Math.max(dx, dy) + (DIAGONAL_COST - STRAIGHT_COST) * Math.min(dx, dy);
    default:
      return p.space.heuristic(u, target);
  }
}

// ---- Any-angle paths (Theta*) ---------------------------------------------------------------------

/**
 * Walks the cells the segment between the centres of a and b crosses (a itself excluded). Returns -1
 * when one of them, or a cell beside a corner it passes through, is a wall; else the largest weight
 * crossed (1 when a == b).
 */
function traverse(grid: Grid, a: number, b: number): number {
  let x = grid.xOf(a);
  let y = grid.yOf(a);
  const nx = Math.abs(grid.xOf(b) - x);
  const ny = Math.abs(grid.yOf(b) - y);
  const sx = grid.xOf(b) > x ? 1 : -1;
  const sy = grid.yOf(b) > y ? 1 : -1;
  let heaviest = 1;
  for (let ix = 0, iy = 0; ix < nx || iy < ny;) {
    // Which cell border the line crosses next: x = ix + 1/2 at t = (1 + 2 ix) / 2nx, y likewise
    const toX = (1 + 2 * ix) * ny;
    const toY = (1 + 2 * iy) * nx;
    if (toX === toY) {
      // Exactly through a corner: both cells beside it must be open
      if (!grid.open(x + sx, y) || !grid.open(x, y + sy)) return -1;
      x += sx;
      y += sy;
      ix++;
      iy++;
    } else if (toX < toY) {
      x += sx;
      ix++;
    } else {
      y += sy;
      iy++;
    }
    if (!grid.open(x, y)) return -1;
    heaviest = Math.max(heaviest, grid.weight(grid.index(x, y)));
  }
  return heaviest;
}

/**
 * The straight segment between the centres of cells a and b crosses only open cells. Where it passes
 * exactly through a corner, both cells beside the corner must be open (no corner cutting).
 */
export function lineOfSight(grid: Grid, a: number, b: number): boolean {
  return traverse(grid, a, b) >= 0;
}

/**
 * The cost of moving straight from a to b: the length min(ceil(10 * euclidean), octile), never more
 * than the grid moves, times the largest weight of the cells crossed after a. For neighbours this is
 * the cost of the move.
 */
export function segmentCost(grid: Grid, a: number, b: number): number {
  const heaviest = Math.max(1, traverse(grid, a, b));
  const dx = Math.abs(grid.xOf(a) - grid.xOf(b));
  const dy = Math.abs(grid.yOf(a) - grid.yOf(b));
  const squared = STRAIGHT_COST * STRAIGHT_COST * (dx * dx + dy * dy);
  const root = floorSqrt(squared);
  const length = root * root === squared ? root : root + 1;
  return Math.min(length, grid.lineCost(a, b)) * heaviest;
}

/** Sum of segmentCost along the path, or -1 when a segment has no line of sight */
export function anyAnglePathCost(grid: Grid, path: number[]): number {
  let cost = 0;
  for (let i = 1; i < path.length; i++) {
    if (!lineOfSight(grid, path[i - 1], path[i])) return -1;
    cost += segmentCost(grid, path[i - 1], path[i]);
  }
  return cost;
}
