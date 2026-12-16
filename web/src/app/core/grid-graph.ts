import { DIAGONAL_COST, Grid, STRAIGHT_COST } from './grid';

/** An edge between two cells: a < b */
export interface GridEdge {
  a: number;
  b: number;
  weight: number;
}

const STEPS = [
  [1, 0],
  [0, 1],
  [1, 1],
  [-1, 1],
] as const;

/**
 * The grid's open cells as an undirected graph, for graph algorithms on the grid (spanning trees,
 * components): an edge joins every two cells one move connects (straight, and diagonal when the grid
 * allows diagonal moves, never cutting a corner, as Grid.neighbors). Edge ids follow the cells in
 * index order, each with its edges to the right, down, down-right and down-left. An edge weighs the
 * move's cost averaged over both directions: 10 or 14 times the mean weight of its two cells (an
 * integer, as 10 and 14 are even). As src/core/grid_graph.cpp.
 */
export class GridGraph {
  readonly edges: GridEdge[] = [];
  private readonly incidentLists: number[][];
  readonly openCells: number = 0;

  constructor(grid: Grid) {
    this.incidentLists = Array.from({ length: grid.nodeCount() }, () => []);
    let open = 0;
    for (let cell = 0; cell < grid.nodeCount(); cell++) {
      if (grid.isWall(cell)) continue;
      open++;
      const x = grid.xOf(cell);
      const y = grid.yOf(cell);
      for (const [dx, dy] of STEPS) {
        const nx = x + dx;
        const ny = y + dy;
        const diagonal = dx !== 0 && dy !== 0;
        if (
          !grid.open(nx, ny) ||
          (diagonal && !(grid.diagonal && grid.open(nx, y) && grid.open(x, ny)))
        )
          continue;
        const to = grid.index(nx, ny);
        const base = diagonal ? DIAGONAL_COST : STRAIGHT_COST;
        const id = this.edges.length;
        this.edges.push({
          a: cell,
          b: to,
          weight: (base * (grid.weight(cell) + grid.weight(to))) / 2,
        });
        this.incidentLists[cell].push(id);
        this.incidentLists[to].push(id);
      }
    }
    this.openCells = open;
  }

  nodeCount(): number {
    return this.incidentLists.length;
  }
  edgeCount(): number {
    return this.edges.length;
  }
  edge(id: number): GridEdge {
    return this.edges[id];
  }
  /** The edges at a cell, by id */
  incident(cell: number): readonly number[] {
    return this.incidentLists[cell];
  }
  /** The other end of an edge */
  other(id: number, cell: number): number {
    const e = this.edges[id];
    return e.a === cell ? e.b : e.a;
  }
}
