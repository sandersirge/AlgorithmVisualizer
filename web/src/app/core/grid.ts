import { Arc, SearchSpace } from './search-space';

// Move costs are integers: 10 for a straight step and 14 (~10 * sqrt 2) for a diagonal step,
// times the weight of the cell entered. The app shows costs divided by 10.
export const STRAIGHT_COST = 10;
export const DIAGONAL_COST = 14;

const STRAIGHT = [
  [0, -1],
  [1, 0],
  [0, 1],
  [-1, 0],
] as const;
const DIAGONAL = [
  [1, -1],
  [1, 1],
  [-1, 1],
  [-1, -1],
] as const;

/** A grid of cells for path searches: walls, cells with a weight 1..9, a start and a goal */
export class Grid implements SearchSpace {
  static readonly WALL = 0;
  static readonly MAX_WEIGHT = 9;

  readonly width: number;
  readonly height: number;
  private readonly weights: Uint8Array;
  private startCell: number;
  private goalCell: number;
  diagonal = true;

  constructor(width: number, height: number) {
    this.width = Math.max(2, width);
    this.height = Math.max(2, height);
    this.weights = new Uint8Array(this.width * this.height).fill(1);
    this.startCell = this.index(Math.trunc(this.width / 4), Math.trunc(this.height / 2));
    this.goalCell = this.index(
      this.width - 1 - Math.trunc(this.width / 4),
      Math.trunc(this.height / 2),
    );
  }

  clone(): Grid {
    const copy = new Grid(this.width, this.height);
    copy.weights.set(this.weights);
    copy.startCell = this.startCell;
    copy.goalCell = this.goalCell;
    copy.diagonal = this.diagonal;
    return copy;
  }

  /** A copy of another size; cells outside are dropped, new cells are open, start and goal are kept inside */
  resized(width: number, height: number): Grid {
    const copy = new Grid(width, height);
    for (let y = 0; y < Math.min(this.height, copy.height); y++) {
      for (let x = 0; x < Math.min(this.width, copy.width); x++) {
        copy.weights[copy.index(x, y)] = this.weights[this.index(x, y)];
      }
    }
    const clampCell = (cell: number): number =>
      copy.index(
        Math.min(this.xOf(cell), copy.width - 1),
        Math.min(this.yOf(cell), copy.height - 1),
      );
    const start = clampCell(this.startCell);
    let goal = clampCell(this.goalCell);
    if (goal === start) goal = start === 0 ? 1 : 0;
    copy.diagonal = this.diagonal;
    copy.setStartAndGoal(start, goal);
    return copy;
  }

  index(x: number, y: number): number {
    return y * this.width + x;
  }
  xOf(cell: number): number {
    return cell % this.width;
  }
  yOf(cell: number): number {
    return Math.trunc(cell / this.width);
  }
  inside(x: number, y: number): boolean {
    return x >= 0 && y >= 0 && x < this.width && y < this.height;
  }
  /** Inside and not a wall */
  open(x: number, y: number): boolean {
    return this.inside(x, y) && this.weights[this.index(x, y)] !== Grid.WALL;
  }
  isWall(cell: number): boolean {
    return this.weights[cell] === Grid.WALL;
  }
  weight(cell: number): number {
    return this.weights[cell];
  }
  /** Sets a cell's weight (WALL = 0). The start and goal cells cannot become walls. */
  setWeight(cell: number, weight: number): void {
    if (weight === Grid.WALL && (cell === this.startCell || cell === this.goalCell)) return;
    this.weights[cell] = Math.min(Grid.MAX_WEIGHT, Math.max(0, weight));
  }
  /** True when every open cell has weight 1 */
  uniform(): boolean {
    return this.weights.every((w) => w === Grid.WALL || w === 1);
  }

  get start(): number {
    return this.startCell;
  }
  get goal(): number {
    return this.goalCell;
  }
  /** Moves the start (the cell is opened if it was a wall; start and goal never coincide) */
  setStart(cell: number): void {
    if (cell === this.goalCell) return;
    this.startCell = cell;
    if (this.isWall(cell)) this.weights[cell] = 1;
  }
  setGoal(cell: number): void {
    if (cell === this.startCell) return;
    this.goalCell = cell;
    if (this.isWall(cell)) this.weights[cell] = 1;
  }
  setStartAndGoal(start: number, goal: number): void {
    if (start === goal) return;
    this.startCell = start;
    this.goalCell = goal;
    for (const cell of [start, goal]) {
      if (this.isWall(cell)) this.weights[cell] = 1;
    }
  }

  clearWalls(): void {
    for (let i = 0; i < this.weights.length; i++)
      if (this.weights[i] === Grid.WALL) this.weights[i] = 1;
  }
  clearWeights(): void {
    for (let i = 0; i < this.weights.length; i++)
      if (this.weights[i] !== Grid.WALL) this.weights[i] = 1;
  }

  /** Same size, cells, start, goal and diagonal setting */
  equals(other: Grid): boolean {
    return (
      this.width === other.width &&
      this.height === other.height &&
      this.startCell === other.startCell &&
      this.goalCell === other.goalCell &&
      this.diagonal === other.diagonal &&
      this.weights.every((w, i) => w === other.weights[i])
    );
  }

  // SearchSpace
  nodeCount(): number {
    return this.width * this.height;
  }

  neighbors(u: number): Arc[] {
    const out: Arc[] = [];
    if (this.isWall(u)) return out;
    const x = this.xOf(u);
    const y = this.yOf(u);
    for (const [dx, dy] of STRAIGHT) {
      if (this.open(x + dx, y + dy)) {
        const v = this.index(x + dx, y + dy);
        out.push({ to: v, cost: STRAIGHT_COST * this.weight(v), edge: -1 });
      }
    }
    if (!this.diagonal) return out;
    // Diagonal steps are allowed only when both straight cells beside them are open (no corner cutting)
    for (const [dx, dy] of DIAGONAL) {
      if (this.open(x + dx, y + dy) && this.open(x + dx, y) && this.open(x, y + dy)) {
        const v = this.index(x + dx, y + dy);
        out.push({ to: v, cost: DIAGONAL_COST * this.weight(v), edge: -1 });
      }
    }
    return out;
  }

  /** The cells that can move to u, with the cost of that move (entering u): searches from the goal */
  predecessors(u: number): Arc[] {
    // Moves are allowed both ways, so the predecessors are the neighbours; only the cost differs
    const out = this.neighbors(u);
    for (const arc of out) arc.cost = (arc.cost / this.weight(arc.to)) * this.weight(u);
    return out;
  }

  /** The cost of a straight or diagonal line from a to b over cells of weight 1 */
  lineCost(a: number, b: number): number {
    const dx = Math.abs(this.xOf(a) - this.xOf(b));
    const dy = Math.abs(this.yOf(a) - this.yOf(b));
    return STRAIGHT_COST * Math.max(dx, dy) + (DIAGONAL_COST - STRAIGHT_COST) * Math.min(dx, dy);
  }

  /** Octile distance with diagonal moves, Manhattan distance without (both times the minimum weight 1) */
  heuristic(u: number, goal: number): number {
    if (this.diagonal) return this.lineCost(u, goal);
    return (
      STRAIGHT_COST *
      (Math.abs(this.xOf(u) - this.xOf(goal)) + Math.abs(this.yOf(u) - this.yOf(goal)))
    );
  }
}

// ---- Mazes ---------------------------------------------------------------------------------------

// The mazes are in mazes.ts (generators the player can step through); these names stay here
export { ALL_MAZES, MazeKind, generateMaze, mazeIsPerfect, mazeName } from './mazes';
