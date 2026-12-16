import { Rng } from './random';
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

/** Ways to fill a grid */
export enum MazeKind {
  RecursiveBacktracker,
  RandomizedPrim,
  RandomizedKruskal,
  RecursiveDivision,
  Wilson,
  AldousBroder,
  GrowingTree,
  Sidewinder,
  BinaryTree,
  RandomWalls,
  RandomWeights,
}

export const ALL_MAZES: readonly MazeKind[] = [
  MazeKind.RecursiveBacktracker,
  MazeKind.RandomizedPrim,
  MazeKind.RandomizedKruskal,
  MazeKind.RecursiveDivision,
  MazeKind.Wilson,
  MazeKind.AldousBroder,
  MazeKind.GrowingTree,
  MazeKind.Sidewinder,
  MazeKind.BinaryTree,
  MazeKind.RandomWalls,
  MazeKind.RandomWeights,
];

const MAZE_NAMES: Record<MazeKind, string> = {
  [MazeKind.RecursiveBacktracker]: 'Recursive backtracker',
  [MazeKind.RandomizedPrim]: 'Randomized Prim',
  [MazeKind.RandomizedKruskal]: 'Randomized Kruskal',
  [MazeKind.RecursiveDivision]: 'Recursive division',
  [MazeKind.Wilson]: 'Wilson (loop-erased walks)',
  [MazeKind.AldousBroder]: 'Aldous-Broder (random walk)',
  [MazeKind.GrowingTree]: 'Growing tree',
  [MazeKind.Sidewinder]: 'Sidewinder',
  [MazeKind.BinaryTree]: 'Binary tree',
  [MazeKind.RandomWalls]: 'Random walls',
  [MazeKind.RandomWeights]: 'Random weights',
};

export function mazeName(kind: MazeKind): string {
  return MAZE_NAMES[kind] ?? '?';
}

/** True for the perfect mazes (every two open cells are connected by exactly one path) */
export function mazeIsPerfect(kind: MazeKind): boolean {
  return kind !== MazeKind.RandomWalls && kind !== MazeKind.RandomWeights;
}

type Room = [number, number];

// Perfect mazes use the cells with odd coordinates as rooms; the cells between them are walls or
// passages. lastX/lastY are the largest odd coordinates that fit.
class MazeFrame {
  constructor(
    readonly grid: Grid,
    readonly lastX: number,
    readonly lastY: number,
  ) {}
  set(x: number, y: number, weight: number): void {
    this.grid.setWeight(this.grid.index(x, y), weight);
  }
  isRoom(x: number, y: number): boolean {
    return x >= 1 && y >= 1 && x <= this.lastX && y <= this.lastY;
  }
}

const ROOM_STEPS = [
  [2, 0],
  [-2, 0],
  [0, 2],
  [0, -2],
] as const;

// Walls everywhere except the start and goal (setWeight never walls them)
function fillWalls(grid: Grid): void {
  for (let cell = 0; cell < grid.nodeCount(); cell++) grid.setWeight(cell, Grid.WALL);
}

function backtracker(m: MazeFrame, rng: Rng): void {
  const stack: Room[] = [[1, 1]];
  m.set(1, 1, 1);
  const carved = new Uint8Array(m.grid.nodeCount());
  carved[m.grid.index(1, 1)] = 1;
  while (stack.length > 0) {
    const [x, y] = stack[stack.length - 1];
    const options: Room[] = [];
    for (const [sx, sy] of ROOM_STEPS) {
      const nx = x + sx;
      const ny = y + sy;
      if (m.isRoom(nx, ny) && !carved[m.grid.index(nx, ny)]) options.push([nx, ny]);
    }
    if (options.length === 0) {
      stack.pop();
      continue;
    }
    const [nx, ny] = options[rng.uniform(0, options.length - 1)];
    m.set((x + nx) / 2, (y + ny) / 2, 1);
    m.set(nx, ny, 1);
    carved[m.grid.index(nx, ny)] = 1;
    stack.push([nx, ny]);
  }
}

function prim(m: MazeFrame, rng: Rng): void {
  const carved = new Uint8Array(m.grid.nodeCount());
  // (room, the carved room it would connect to)
  const frontier: [Room, Room][] = [];
  const carve = (x: number, y: number): void => {
    m.set(x, y, 1);
    carved[m.grid.index(x, y)] = 1;
    for (const [sx, sy] of ROOM_STEPS) {
      if (m.isRoom(x + sx, y + sy) && !carved[m.grid.index(x + sx, y + sy)]) {
        frontier.push([
          [x + sx, y + sy],
          [x, y],
        ]);
      }
    }
  };
  carve(1, 1);
  while (frontier.length > 0) {
    const pick = rng.uniform(0, frontier.length - 1);
    const [room, from] = frontier[pick];
    frontier[pick] = frontier[frontier.length - 1];
    frontier.pop();
    if (carved[m.grid.index(room[0], room[1])]) continue;
    m.set((room[0] + from[0]) / 2, (room[1] + from[1]) / 2, 1);
    carve(room[0], room[1]);
  }
}

function kruskal(m: MazeFrame, rng: Rng): void {
  const parent = Int32Array.from({ length: m.grid.nodeCount() }, (_, i) => i);
  const find = (c: number): number => {
    while (parent[c] !== c) {
      parent[c] = parent[parent[c]];
      c = parent[c];
    }
    return c;
  };
  // Walls between neighbouring rooms: (wall x, wall y)
  const walls: Room[] = [];
  for (let y = 1; y <= m.lastY; y += 2) {
    for (let x = 1; x <= m.lastX; x += 2) {
      m.set(x, y, 1);
      if (x + 2 <= m.lastX) walls.push([x + 1, y]);
      if (y + 2 <= m.lastY) walls.push([x, y + 1]);
    }
  }
  rng.shuffle(walls);
  for (const [wx, wy] of walls) {
    // The wall separates two rooms either horizontally (odd y) or vertically (odd x)
    const a = wx % 2 === 0 ? m.grid.index(wx - 1, wy) : m.grid.index(wx, wy - 1);
    const b = wx % 2 === 0 ? m.grid.index(wx + 1, wy) : m.grid.index(wx, wy + 1);
    const ra = find(a);
    const rb = find(b);
    if (ra !== rb) {
      parent[ra] = rb;
      m.set(wx, wy, 1);
    }
  }
}

function division(m: MazeFrame, rng: Rng): void {
  for (let y = 0; y < m.grid.height; y++) {
    for (let x = 0; x < m.grid.width; x++) {
      const border = x === 0 || y === 0 || x > m.lastX || y > m.lastY;
      m.set(x, y, border ? Grid.WALL : 1);
    }
  }
  // Chambers given by their first and last room coordinates (all odd)
  const chambers: [number, number, number, number][] = [[1, 1, m.lastX, m.lastY]];
  while (chambers.length > 0) {
    const [x0, y0, x1, y1] = chambers.pop()!;
    const roomsWide = (x1 - x0) / 2 + 1;
    const roomsHigh = (y1 - y0) / 2 + 1;
    if (roomsWide < 2 && roomsHigh < 2) continue;
    const horizontal = roomsHigh > roomsWide || (roomsHigh === roomsWide && rng.chance(0.5));
    if (horizontal) {
      const wallY = y0 + 1 + 2 * rng.uniform(0, roomsHigh - 2);
      const gapX = x0 + 2 * rng.uniform(0, roomsWide - 1);
      for (let x = x0; x <= x1; x++) m.set(x, wallY, x === gapX ? 1 : Grid.WALL);
      chambers.push([x0, y0, x1, wallY - 1]);
      chambers.push([x0, wallY + 1, x1, y1]);
    } else {
      const wallX = x0 + 1 + 2 * rng.uniform(0, roomsWide - 2);
      const gapY = y0 + 2 * rng.uniform(0, roomsHigh - 1);
      for (let y = y0; y <= y1; y++) m.set(wallX, y, y === gapY ? 1 : Grid.WALL);
      chambers.push([x0, y0, wallX - 1, y1]);
      chambers.push([wallX + 1, y0, x1, y1]);
    }
  }
  // Even/even corners inside are walls already; the corners on the outer frame too
}

// The rooms next to (x, y), two cells away
function roomNeighbours(m: MazeFrame, x: number, y: number): Room[] {
  const out: Room[] = [];
  for (const [sx, sy] of ROOM_STEPS) if (m.isRoom(x + sx, y + sy)) out.push([x + sx, y + sy]);
  return out;
}

function randomOf(items: Room[], rng: Rng): Room {
  return items[rng.uniform(0, items.length - 1)];
}

// Opens room (bx, by) and the wall between it and room (ax, ay)
function connect(m: MazeFrame, ax: number, ay: number, bx: number, by: number): void {
  m.set((ax + bx) / 2, (ay + by) / 2, 1);
  m.set(bx, by, 1);
}

// Wilson: from each room outside the maze, a random walk until it hits the maze; the walk with its
// loops erased is added. Every spanning tree is equally likely (a uniform spanning tree).
function wilson(m: MazeFrame, rng: Rng): void {
  const inMaze = new Uint8Array(m.grid.nodeCount());
  const next = new Int32Array(m.grid.nodeCount()).fill(-1); // the walk's last exit
  const rooms: Room[] = [];
  for (let y = 1; y <= m.lastY; y += 2) for (let x = 1; x <= m.lastX; x += 2) rooms.push([x, y]);
  const [fx, fy] = randomOf(rooms, rng);
  m.set(fx, fy, 1);
  inMaze[m.grid.index(fx, fy)] = 1;
  for (const [sx, sy] of rooms) {
    if (inMaze[m.grid.index(sx, sy)]) continue;
    // Walk; remembering only the last exit from each room erases the loops
    let x = sx;
    let y = sy;
    while (!inMaze[m.grid.index(x, y)]) {
      const [nx, ny] = randomOf(roomNeighbours(m, x, y), rng);
      next[m.grid.index(x, y)] = m.grid.index(nx, ny);
      x = nx;
      y = ny;
    }
    // Carve the loop-erased path
    x = sx;
    y = sy;
    m.set(x, y, 1);
    while (!inMaze[m.grid.index(x, y)]) {
      inMaze[m.grid.index(x, y)] = 1;
      const to = next[m.grid.index(x, y)];
      connect(m, x, y, m.grid.xOf(to), m.grid.yOf(to));
      x = m.grid.xOf(to);
      y = m.grid.yOf(to);
    }
  }
}

// Aldous-Broder: one random walk over the rooms; entering a room for the first time opens the wall
// it came through. Also a uniform spanning tree, but slow to finish the last rooms.
function aldousBroder(m: MazeFrame, rng: Rng): void {
  let roomsLeft = ((m.lastX + 1) / 2) * ((m.lastY + 1) / 2) - 1;
  const visited = new Uint8Array(m.grid.nodeCount());
  let x = 1;
  let y = 1;
  m.set(x, y, 1);
  visited[m.grid.index(x, y)] = 1;
  while (roomsLeft > 0) {
    const [nx, ny] = randomOf(roomNeighbours(m, x, y), rng);
    if (!visited[m.grid.index(nx, ny)]) {
      visited[m.grid.index(nx, ny)] = 1;
      connect(m, x, y, nx, ny);
      roomsLeft--;
    }
    x = nx;
    y = ny;
  }
}

// Growing tree: grows from a list of active rooms, taking the newest one half of the time (long
// corridors, like the backtracker) and a random one otherwise (short branches, like Prim)
function growingTree(m: MazeFrame, rng: Rng): void {
  const carved = new Uint8Array(m.grid.nodeCount());
  const active: Room[] = [[1, 1]];
  m.set(1, 1, 1);
  carved[m.grid.index(1, 1)] = 1;
  while (active.length > 0) {
    const newest = rng.chance(0.5);
    const pick = newest ? active.length - 1 : rng.uniform(0, active.length - 1);
    const [x, y] = active[pick];
    const options = roomNeighbours(m, x, y).filter(([rx, ry]) => !carved[m.grid.index(rx, ry)]);
    if (options.length === 0) {
      active.splice(pick, 1);
      continue;
    }
    const [nx, ny] = randomOf(options, rng);
    connect(m, x, y, nx, ny);
    carved[m.grid.index(nx, ny)] = 1;
    active.push([nx, ny]);
  }
}

// Sidewinder: row by row; the top row is one corridor. Elsewhere runs of rooms are joined eastwards,
// and each run ends with a passage north from one random room of it.
function sidewinder(m: MazeFrame, rng: Rng): void {
  for (let x = 1; x <= m.lastX; x += 2) {
    m.set(x, 1, 1);
    if (x > 1) m.set(x - 1, 1, 1);
  }
  for (let y = 3; y <= m.lastY; y += 2) {
    let runStart = 1;
    for (let x = 1; x <= m.lastX; x += 2) {
      m.set(x, y, 1);
      const closeRun = x === m.lastX || rng.chance(0.5);
      if (closeRun) {
        const count = (x - runStart) / 2 + 1;
        const north = runStart + 2 * rng.uniform(0, count - 1);
        m.set(north, y - 1, 1);
        runStart = x + 2;
      } else {
        m.set(x + 1, y, 1);
      }
    }
  }
}

// Binary tree: every room opens to the north or the west (whichever exist, at random). Simple and
// fast, but with a visible bias: long corridors along the top and left edges.
function binaryTree(m: MazeFrame, rng: Rng): void {
  for (let y = 1; y <= m.lastY; y += 2) {
    for (let x = 1; x <= m.lastX; x += 2) {
      m.set(x, y, 1);
      const north = y > 1;
      const west = x > 1;
      if (north && (!west || rng.chance(0.5))) m.set(x, y - 1, 1);
      else if (west) m.set(x - 1, y, 1);
    }
  }
}

function randomWalls(grid: Grid, rng: Rng): void {
  grid.clearWalls();
  for (let cell = 0; cell < grid.nodeCount(); cell++) {
    if (rng.chance(0.3)) grid.setWeight(cell, Grid.WALL); // ignored for start and goal
  }
}

function randomWeights(grid: Grid, rng: Rng): void {
  grid.clearWalls();
  grid.clearWeights();
  // Round "hills" of heavier terrain
  const hills = 6 + Math.trunc(grid.nodeCount() / 60);
  for (let k = 0; k < hills; k++) {
    const cx = rng.uniform(0, grid.width - 1);
    const cy = rng.uniform(0, grid.height - 1);
    const radius = rng.uniform(2, 5);
    const weight = rng.uniform(3, Grid.MAX_WEIGHT);
    for (let y = cy - radius; y <= cy + radius; y++) {
      for (let x = cx - radius; x <= cx + radius; x++) {
        const d2 = (x - cx) * (x - cx) + (y - cy) * (y - cy);
        if (grid.inside(x, y) && d2 <= radius * radius) {
          const cell = grid.index(x, y);
          // Lighter towards the edge of the hill
          const w = Math.max(2, weight - Math.trunc((d2 * (weight - 1)) / (radius * radius + 1)));
          grid.setWeight(cell, Math.max(grid.weight(cell), w));
        }
      }
    }
  }
}

/**
 * Replaces the walls (and for RandomWeights the weights). Mazes put the start in the top left and
 * the goal in the bottom right corner; RandomWalls and RandomWeights keep them.
 */
export function generateMaze(grid: Grid, kind: MazeKind, seed: number | bigint): void {
  const rng = new Rng(BigInt(seed));
  if (kind === MazeKind.RandomWalls) {
    randomWalls(grid, rng);
    return;
  }
  if (kind === MazeKind.RandomWeights) {
    randomWeights(grid, rng);
    return;
  }
  let lastX = (grid.width - 2) | 1;
  let lastY = (grid.height - 2) | 1;
  if (lastX > grid.width - 2) lastX -= 2;
  if (lastY > grid.height - 2) lastY -= 2;
  if (lastX < 1 || lastY < 1 || (lastX === 1 && lastY === 1)) {
    grid.clearWalls(); // too small for a maze
    return;
  }
  grid.clearWeights();
  grid.setStartAndGoal(grid.index(1, 1), grid.index(lastX, lastY));
  fillWalls(grid);
  const frame = new MazeFrame(grid, lastX, lastY);
  switch (kind) {
    case MazeKind.RecursiveBacktracker:
      backtracker(frame, rng);
      break;
    case MazeKind.RandomizedPrim:
      prim(frame, rng);
      break;
    case MazeKind.RandomizedKruskal:
      kruskal(frame, rng);
      break;
    case MazeKind.Wilson:
      wilson(frame, rng);
      break;
    case MazeKind.AldousBroder:
      aldousBroder(frame, rng);
      break;
    case MazeKind.GrowingTree:
      growingTree(frame, rng);
      break;
    case MazeKind.Sidewinder:
      sidewinder(frame, rng);
      break;
    case MazeKind.BinaryTree:
      binaryTree(frame, rng);
      break;
    default:
      division(frame, rng);
      break;
  }
}
