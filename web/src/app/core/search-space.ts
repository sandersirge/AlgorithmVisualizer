/** A move from one node to another and what it costs */
export interface Arc {
  to: number;
  cost: number;
  /** The graph's edge id (graphs only), so the view can highlight it; -1 on grids */
  edge: number;
}

/**
 * What a path search needs to know about a grid or a graph. Path algorithms are written against
 * this interface, so the grid view and the graph view share them.
 */
export interface SearchSpace {
  nodeCount(): number;
  /** The moves leaving node u */
  neighbors(u: number): Arc[];
  /** The moves arriving at node u (bidirectional search walks them backwards); = neighbors on undirected graphs and grids */
  predecessors(u: number): Arc[];
  /** A lower bound for the cost from u to goal (admissible and consistent); 0 if unknown */
  heuristic(u: number, goal: number): number;
}

/**
 * The estimate the informed searches use (SearchProblem.heuristic). Default is the space's own:
 * octile distance on grids with diagonal moves, Manhattan without, straight-line on graphs. The others
 * measure on the grid's cells (SearchProblem.grid); graphs keep Default for them (Zero works anywhere).
 */
export enum Heuristic {
  Default,
  Manhattan,
  Euclidean,
  Chebyshev,
  Octile,
  Zero,
}

/**
 * Dynamic pathfinding (LPA*, D* Lite): cells whose weight the user changed while the run played.
 * The run applies a change at its first check (before an expansion, after a move) once it has
 * emitted `at` events, so replaying the same changes gives the same events: the player can record,
 * undo and seek a run with changes like any other.
 */
export interface CellChange {
  cell: number;
  /** Grid.WALL = 0, or 1..9 */
  weight: number;
}
export interface CostChange {
  /** The step (events emitted) at which the user made the change */
  at: number;
  cells: CellChange[];
}

/** One search: where from, where to, and on what */
export interface SearchProblem {
  space: SearchSpace;
  /** Set for grid searches (jump point search needs the grid itself) */
  grid?: import('./grid').Grid;
  start: number;
  goal: number;
  /**
   * Dynamic runs only (PathAlgorithm.dynamic): the changes, ordered by `at`, and the grid they are
   * applied to. That grid is the run's own copy, the same object as space and grid.
   */
  changes?: readonly CostChange[];
  editable?: import('./grid').Grid;
  /** Default when missing */
  heuristic?: Heuristic;
  /** Weighted A*: f = g + w h with w = weightTenths / 10 (10..50; integers keep both apps exact); 20 when missing */
  weightTenths?: number;
}
