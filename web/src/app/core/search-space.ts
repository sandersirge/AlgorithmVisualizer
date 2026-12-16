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

/** One search: where from, where to, and on what */
export interface SearchProblem {
  space: SearchSpace;
  /** Set for grid searches (jump point search needs the grid itself) */
  grid?: import('./grid').Grid;
  start: number;
  goal: number;
}
