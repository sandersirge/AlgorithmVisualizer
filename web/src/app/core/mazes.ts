// Maze generation as a run that the player steps through, like an algorithm (as inc/core/mazes.hpp and
// src/core/mazes.cpp, line for line). generateMaze() prepares the grid and runs the generator to its
// end, so a watched build and an instant one give the same grid.
//
// A generation run's events, all on cells of the grid:
//   CellWeight  a cell is carved, walled or weighted (value = new weight, 0 = wall; old = previous)
//   Mark        Frontier = active (on the backtracker's stack, in Prim's frontier, on Wilson's walk,
//               in a sidewinder run), Visited = done, Scanned = a wall Kruskal looked at and kept
//   NodeGroup   the set a cell belongs to (Kruskal, Eller), drawn as a colour; -1 = none
//
// grid.ts re-exports MazeKind, ALL_MAZES, mazeName, mazeIsPerfect and generateMaze. This file needs
// Grid only as a type, so the two files do not import each other at run time.
import { Event, EventType, event } from './event';
import { GraphState, NodeMark, applyGraph, initialGraphState } from './graph-state';
import type { Grid } from './grid';
import { Rng } from './random';

export type MazeRun = Generator<Event, void, undefined>;

const WALL = 0; // Grid.WALL
const MAX_WEIGHT = 9; // Grid.MAX_WEIGHT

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
  Eller, // appended: the indexes above are saved in settings and used by the parity fixture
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
  MazeKind.Eller,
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
  [MazeKind.Eller]: 'Eller (row by row)',
};

export function mazeName(kind: MazeKind): string {
  return MAZE_NAMES[kind];
}

/** True for the perfect mazes (every two open cells are connected by exactly one path) */
export function mazeIsPerfect(kind: MazeKind): boolean {
  return kind !== MazeKind.RandomWalls && kind !== MazeKind.RandomWeights;
}

/**
 * The data of a generation run: like GraphTracer, each method applies its event to the tracer's own
 * state (GraphState with the cells' weights) and returns it for the generator to yield
 */
export class MazeTracer {
  readonly state: GraphState;
  private beginNext = false;

  /** Starts from the grid's weights (prepare the grid first) */
  constructor(grid: Grid) {
    this.state = initialGraphState(grid.nodeCount());
    this.state.cells = new Uint8Array(grid.nodeCount());
    for (let cell = 0; cell < grid.nodeCount(); cell++) this.state.cells[cell] = grid.weight(cell);
  }

  markOf(cell: number): NodeMark {
    return this.state.marks[cell];
  }
  groupOf(cell: number): number {
    return this.state.group[cell];
  }

  /** The next event starts a larger step (a room, a row, a walk) */
  beginStep(): void {
    this.beginNext = true;
  }

  private record(e: Event): Event {
    applyGraph(this.state, e);
    e.begins = this.beginNext;
    this.beginNext = false;
    return e;
  }

  /**
   * Sets the cell's weight in the grid. No event when the weight stays (also when the start or goal
   * would become a wall: they never do). An array, so a generator can `yield*` it.
   */
  set(grid: Grid, cell: number, weight: number, line: number): Event[] {
    const old = grid.weight(cell);
    grid.setWeight(cell, weight);
    if (grid.weight(cell) === old) return [];
    return [
      this.record(
        event({ type: EventType.CellWeight, line, a: cell, value: grid.weight(cell), old }),
      ),
    ];
  }

  mark(cell: number, mark: NodeMark, line: number): Event {
    return this.record(
      event({ type: EventType.Mark, line, a: cell, value: mark, old: this.markOf(cell) }),
    );
  }

  group(cell: number, group: number, line: number): Event {
    return this.record(
      event({ type: EventType.NodeGroup, line, a: cell, value: group, old: this.groupOf(cell) }),
    );
  }
}

/** What the app shows about a maze generator */
export interface MazeInfo {
  kind: MazeKind;
  id: string; // "maze_eller", ... (exported file names)
  description: string;
  pseudocode: string[];
  /** Per pseudocode line: what an event on that line does, before the cell ("Carve", "Walk to", ...) */
  captions: string[];
  time: string; // R = rooms, n = cells
  space: string;
  stepUnit: string; // what one coarse step is ("room", "row", "walk", ...)
}

const MAZE_INFOS: MazeInfo[] = [
  {
    kind: MazeKind.RecursiveBacktracker,
    id: 'maze_backtracker',
    description:
      'A depth-first search that carves as it goes: from the room on top of the stack it carves ' +
      'into a random uncarved neighbour and pushes it; at a dead end it pops back to the last room ' +
      'with a way on. Long winding corridors, few branches.',
    pseudocode: [
      'carve the first room, push it',
      'while the stack is not empty:',
      '    room = the top of the stack',
      '    choices = uncarved rooms next to room',
      '    if choices is empty: pop room',
      '    else: next = a random choice',
      '        carve the wall between, and next',
      '        push next',
    ],
    captions: ['Start at', '', '', '', 'Dead end: back up from', '', 'Carve', 'Push'],
    time: 'O(R)',
    space: 'O(R) (the stack)',
    stepUnit: 'move',
  },
  {
    kind: MazeKind.RandomizedPrim,
    id: 'maze_prim',
    description:
      "Prim's minimum spanning tree with random weights: the maze grows from one room, and each " +
      'step carves a random room of the frontier (the uncarved rooms next to the maze) into it. ' +
      'Many short dead ends around the start.',
    pseudocode: [
      'carve(the first room)',
      'while the frontier is not empty:',
      '    (room, from) = a random entry, taken out',
      '    if room is carved already: skip it',
      '    carve the wall between from and room',
      '    carve(room)',
      'carve(room): open it, it is in the maze',
      '    its uncarved neighbours join the frontier',
    ],
    captions: ['', '', '', '', 'Carve the passage at', '', 'Carve', 'Add to the frontier'],
    time: 'O(R)',
    space: 'O(R) (the frontier)',
    stepUnit: 'room',
  },
  {
    kind: MazeKind.RandomizedKruskal,
    id: 'maze_kruskal',
    description:
      "Kruskal's minimum spanning tree with random weights: every room starts as a set of its own " +
      '(the colours show the sets). The walls are taken in random order, and a wall goes when the ' +
      'rooms on its sides are in different sets, which then join. A wall between rooms of one set ' +
      'stays, or it would close a loop.',
    pseudocode: [
      'every room is a set of its own',
      'shuffle the walls between neighbouring rooms',
      'for each wall:',
      '    if the rooms on its two sides are in different sets:',
      '        remove the wall',
      '        join the two sets',
      '    else keep it: removing it would close a loop',
    ],
    captions: ['', '', '', '', 'Remove the wall at', 'Join the bigger set:', 'Keep the wall at'],
    time: 'O(R log R)',
    space: 'O(R)',
    stepUnit: 'wall',
  },
  {
    kind: MazeKind.RecursiveDivision,
    id: 'maze_division',
    description:
      'Builds walls instead of carving: an open chamber is cut in two by a wall with one gap, ' +
      'across its longer side, and each half is divided the same way until the chambers are one ' +
      'room wide. Long straight walls, a boxy look.',
    pseudocode: [
      'open the inside, walls around it',
      'one chamber: the whole inside',
      'while there is a chamber:',
      '    take a chamber; one room: done with it',
      '    cut it across the longer way (square: a coin flip)',
      '    build a wall along the cut',
      '    leave a random gap in it',
      '    the two halves are chambers',
    ],
    captions: ['', '', '', '', '', 'Wall at', '', ''],
    time: 'O(n log n)',
    space: 'O(R) (the chambers)',
    stepUnit: 'wall',
  },
  {
    kind: MazeKind.Wilson,
    id: 'maze_wilson',
    description:
      'Random walks with their loops erased: from a room outside the maze a walk wanders until it ' +
      'hits the maze, a loop in the walk is erased as soon as it closes, and the loop-free walk is ' +
      'carved in. Every possible maze is equally likely (a uniform spanning tree); slow at first, ' +
      'fast at the end.',
    pseudocode: [
      'a random room is the maze',
      'for each room not in the maze: walk from it',
      '    step to a random neighbour until the walk hits the maze',
      '    a walk that crosses itself erases the loop',
      '    carve the walk into the maze',
    ],
    captions: [
      'First room in the maze:',
      'Start a walk at',
      'Walk to',
      'Erase the loop at',
      'Carve',
    ],
    time: 'O(R log R) expected',
    space: 'O(R)',
    stepUnit: 'walk',
  },
  {
    kind: MazeKind.AldousBroder,
    id: 'maze_aldous_broder',
    description:
      'One random walk over the rooms: entering a room for the first time carves the wall it came ' +
      "through. A uniform spanning tree like Wilson's, but the walk takes long to find the last few " +
      'rooms.',
    pseudocode: [
      'start the walk in the first room',
      'while some room is not in the maze:',
      '    step to a random neighbour room',
      '    if it is new: carve the wall between, and it',
    ],
    captions: ['Start at', '', 'Walk to', 'Carve'],
    time: 'O(R log² R) expected',
    space: 'O(R)',
    stepUnit: 'move',
  },
  {
    kind: MazeKind.GrowingTree,
    id: 'maze_growing_tree',
    description:
      'A list of active rooms: half of the time it grows from the newest one (long corridors, like ' +
      'the backtracker), otherwise from a random one (short branches, like Prim). A room with no ' +
      'uncarved neighbour leaves the list.',
    pseudocode: [
      'carve the first room, it is active',
      'while some room is active:',
      '    room = the newest active room, or (a coin flip) a random one',
      '    choices = uncarved rooms next to room',
      '    if choices is empty: room retires',
      '    else: carve the wall to a random choice, and it',
      '        the choice is active',
    ],
    captions: ['Start at', '', '', '', 'No way on: retire', 'Carve', 'Activate'],
    time: 'O(R) to O(R²)',
    space: 'O(R)',
    stepUnit: 'move',
  },
  {
    kind: MazeKind.Sidewinder,
    id: 'maze_sidewinder',
    description:
      'Row by row: the top row is one corridor. In the other rows a run of rooms grows eastwards ' +
      'until a coin flip (or the edge) ends it; then one random room of the run opens to the north. ' +
      'Only one row is needed at a time.',
    pseudocode: [
      'the top row is one corridor',
      'for each row below it:',
      '    for each room: carve it, it joins the run',
      '        if at the east edge or a coin flip says so:',
      '            carve north from a random room of the run',
      '            the run ends',
      '        else carve east',
    ],
    captions: ['Corridor:', '', 'Carve', '', 'Carve north at', 'Run ends:', 'Carve east at'],
    time: 'O(R)',
    space: 'O(1) besides the grid',
    stepUnit: 'row',
  },
  {
    kind: MazeKind.BinaryTree,
    id: 'maze_binary_tree',
    description:
      'Every room opens to the north or the west, by a coin flip (rooms on the top row or left ' +
      'column have only one choice). The simplest maze, with a visible bias: corridors along the ' +
      'top and left edges, and every way leads up-left.',
    pseudocode: [
      'for each room, row by row:',
      '    carve it',
      '    carve north or west (a coin flip; one choice at an edge)',
    ],
    captions: ['', 'Carve', 'Carve the passage at'],
    time: 'O(R)',
    space: 'O(1) besides the grid',
    stepUnit: 'room',
  },
  {
    kind: MazeKind.RandomWalls,
    id: 'maze_random_walls',
    description:
      'Not a maze: each cell becomes a wall with probability 0.3. There can be loops, open areas ' +
      'and cells that cannot be reached; the start and goal stay where they are.',
    pseudocode: ['clear the walls', 'for each cell:', '    with probability 0.3 it becomes a wall'],
    captions: ['', '', 'Wall at'],
    time: 'O(n)',
    space: 'O(1) besides the grid',
    stepUnit: 'row',
  },
  {
    kind: MazeKind.RandomWeights,
    id: 'maze_random_weights',
    description:
      'Terrain instead of walls: round hills of heavier cells (weights up to 9, lighter towards the ' +
      'edge of each hill), so the cheapest path goes around them.',
    pseudocode: [
      'clear the walls and weights',
      'repeat for 6 + cells / 60 hills:',
      '    pick a centre, a radius 2..5 and a peak weight 3..9',
      '    for each cell within the radius:',
      "        raise it to the hill's weight there (lighter at the edge)",
    ],
    captions: ['', '', '', '', 'Raise the weight of'],
    time: 'O(hills · r²)',
    space: 'O(1) besides the grid',
    stepUnit: 'hill',
  },
  {
    kind: MazeKind.Eller,
    id: 'maze_eller',
    description:
      'Row by row, remembering only the sets of the current row (the colours): neighbours in ' +
      'different sets are joined at random, then every set carves down at least once, so nothing ' +
      'gets cut off. The last row joins all sets that are left. A perfect maze of any height with ' +
      'memory for one row.',
    pseudocode: [
      'for each row of rooms, top to bottom:',
      "    carve the row's rooms",
      '    a room not joined from above gets a new set',
      '    for each two neighbours in different sets:',
      '        join them (a coin flip; always in the last row)',
      '        carve the wall between them',
      '    if this is not the last row:',
      '        each set carves down from a random room, and maybe more',
      '        the room below joins the set',
      '    the row is done: forget its sets',
    ],
    captions: [
      '',
      'Carve',
      'New set for',
      '',
      'Join the set:',
      'Carve the wall at',
      '',
      'Carve down at',
      'Joins the set from above:',
      'Row done:',
    ],
    time: 'O(R)',
    space: 'O(row) besides the grid',
    stepUnit: 'row',
  },
];

export function mazeInfo(kind: MazeKind): MazeInfo {
  return MAZE_INFOS.find((info) => info.kind === kind)!;
}

type Room = [number, number];

/**
 * Perfect mazes use the cells with odd coordinates as rooms; the cells between them are walls or
 * passages. lastX/lastY are the largest odd coordinates that fit. Null when the grid is too small.
 */
function mazeBounds(grid: Grid): [number, number] | null {
  let lastX = (grid.width - 2) | 1;
  let lastY = (grid.height - 2) | 1;
  if (lastX > grid.width - 2) lastX -= 2;
  if (lastY > grid.height - 2) lastY -= 2;
  if (lastX < 1 || lastY < 1 || (lastX === 1 && lastY === 1)) return null;
  return [lastX, lastY];
}

class MazeFrame {
  constructor(
    readonly t: MazeTracer,
    readonly grid: Grid,
    readonly lastX: number,
    readonly lastY: number,
  ) {}
  cell(x: number, y: number): number {
    return this.grid.index(x, y);
  }
  set(x: number, y: number, weight: number, line: number): Event[] {
    return this.t.set(this.grid, this.grid.index(x, y), weight, line);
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

// The rooms next to (x, y), two cells away
function roomNeighbours(m: MazeFrame, x: number, y: number): Room[] {
  const out: Room[] = [];
  for (const [sx, sy] of ROOM_STEPS) if (m.isRoom(x + sx, y + sy)) out.push([x + sx, y + sy]);
  return out;
}

function randomOf(items: Room[], rng: Rng): Room {
  return items[rng.uniform(0, items.length - 1)];
}

function* backtracker(m: MazeFrame, rng: Rng): MazeRun {
  const stack: Room[] = [[1, 1]];
  m.t.beginStep();
  yield* m.set(1, 1, 1, 0);
  yield m.t.mark(m.cell(1, 1), NodeMark.Frontier, 0);
  const carved = new Uint8Array(m.grid.nodeCount());
  carved[m.cell(1, 1)] = 1;
  while (stack.length > 0) {
    const [x, y] = stack[stack.length - 1];
    const options: Room[] = [];
    for (const [sx, sy] of ROOM_STEPS) {
      const nx = x + sx;
      const ny = y + sy;
      if (m.isRoom(nx, ny) && !carved[m.cell(nx, ny)]) options.push([nx, ny]);
    }
    m.t.beginStep();
    if (options.length === 0) {
      stack.pop();
      yield m.t.mark(m.cell(x, y), NodeMark.Visited, 4);
      continue;
    }
    const [nx, ny] = randomOf(options, rng);
    yield* m.set((x + nx) / 2, (y + ny) / 2, 1, 6);
    yield* m.set(nx, ny, 1, 6);
    carved[m.cell(nx, ny)] = 1;
    stack.push([nx, ny]);
    yield m.t.mark(m.cell(nx, ny), NodeMark.Frontier, 7);
  }
}

/** (room, the carved room it would connect to) */
type Frontier = [Room, Room][];

/** Prim's carve(): opens the room and adds its uncarved neighbours to the frontier */
function* primCarve(
  m: MazeFrame,
  carved: Uint8Array,
  frontier: Frontier,
  x: number,
  y: number,
): MazeRun {
  yield* m.set(x, y, 1, 6);
  yield m.t.mark(m.cell(x, y), NodeMark.Visited, 6);
  carved[m.cell(x, y)] = 1;
  for (const [sx, sy] of ROOM_STEPS) {
    const nx = x + sx;
    const ny = y + sy;
    if (m.isRoom(nx, ny) && !carved[m.cell(nx, ny)]) {
      frontier.push([
        [nx, ny],
        [x, y],
      ]);
      if (m.t.markOf(m.cell(nx, ny)) !== NodeMark.Frontier) {
        yield m.t.mark(m.cell(nx, ny), NodeMark.Frontier, 7);
      }
    }
  }
}

function* prim(m: MazeFrame, rng: Rng): MazeRun {
  const carved = new Uint8Array(m.grid.nodeCount());
  const frontier: Frontier = [];
  m.t.beginStep();
  yield* primCarve(m, carved, frontier, 1, 1);
  while (frontier.length > 0) {
    const pick = rng.uniform(0, frontier.length - 1);
    const [room, from] = frontier[pick];
    frontier[pick] = frontier[frontier.length - 1];
    frontier.pop();
    if (carved[m.cell(room[0], room[1])]) continue;
    m.t.beginStep();
    yield* m.set((room[0] + from[0]) / 2, (room[1] + from[1]) / 2, 1, 4);
    yield* primCarve(m, carved, frontier, room[0], room[1]);
  }
}

/** The rooms are open already (prepareMaze); the walls between them go in random order */
function* kruskal(m: MazeFrame, rng: Rng): MazeRun {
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
      if (x + 2 <= m.lastX) walls.push([x + 1, y]);
      if (y + 2 <= m.lastY) walls.push([x, y + 1]);
    }
  }
  rng.shuffle(walls);
  // The sets as drawn: members by set (a set is named after its first room), and each cell's set.
  // Joining recolours the smaller set.
  const members: number[][] = Array.from({ length: m.grid.nodeCount() }, () => []);
  const setOf = new Int32Array(m.grid.nodeCount()).fill(-1);
  for (let y = 1; y <= m.lastY; y += 2) {
    for (let x = 1; x <= m.lastX; x += 2) {
      members[m.cell(x, y)] = [m.cell(x, y)];
      setOf[m.cell(x, y)] = m.cell(x, y);
    }
  }
  for (const [wx, wy] of walls) {
    // The wall separates two rooms either horizontally (odd y) or vertically (odd x)
    const a = wx % 2 === 0 ? m.cell(wx - 1, wy) : m.cell(wx, wy - 1);
    const b = wx % 2 === 0 ? m.cell(wx + 1, wy) : m.cell(wx, wy + 1);
    const ra = find(a);
    const rb = find(b);
    m.t.beginStep();
    if (ra === rb) {
      yield m.t.mark(m.cell(wx, wy), NodeMark.Scanned, 6);
      continue;
    }
    parent[ra] = rb;
    yield* m.set(wx, wy, 1, 4);
    let big = setOf[a];
    let small = setOf[b];
    if (members[small].length > members[big].length) [big, small] = [small, big];
    const into = members[big];
    if (into.length === 1) yield m.t.group(into[0], big, 5); // a single room gets its colour now
    const moved = members[small];
    members[small] = [];
    moved.push(m.cell(wx, wy)); // the passage belongs to the joined set too
    for (const cell of moved) {
      setOf[cell] = big;
      into.push(cell);
      yield m.t.group(cell, big, 5);
    }
  }
}

/** The inside is open already (prepareMaze); walls go up */
function* division(m: MazeFrame, rng: Rng): MazeRun {
  // Chambers given by their first and last room coordinates (all odd)
  const chambers: [number, number, number, number][] = [[1, 1, m.lastX, m.lastY]];
  while (chambers.length > 0) {
    const [x0, y0, x1, y1] = chambers.pop()!;
    const roomsWide = (x1 - x0) / 2 + 1;
    const roomsHigh = (y1 - y0) / 2 + 1;
    if (roomsWide < 2 && roomsHigh < 2) continue;
    m.t.beginStep();
    const horizontal = roomsHigh > roomsWide || (roomsHigh === roomsWide && rng.chance(0.5));
    if (horizontal) {
      const wallY = y0 + 1 + 2 * rng.uniform(0, roomsHigh - 2);
      const gapX = x0 + 2 * rng.uniform(0, roomsWide - 1);
      for (let x = x0; x <= x1; x++) {
        yield* m.set(x, wallY, x === gapX ? 1 : WALL, x === gapX ? 6 : 5);
      }
      chambers.push([x0, y0, x1, wallY - 1]);
      chambers.push([x0, wallY + 1, x1, y1]);
    } else {
      const wallX = x0 + 1 + 2 * rng.uniform(0, roomsWide - 2);
      const gapY = y0 + 2 * rng.uniform(0, roomsHigh - 1);
      for (let y = y0; y <= y1; y++) {
        yield* m.set(wallX, y, y === gapY ? 1 : WALL, y === gapY ? 6 : 5);
      }
      chambers.push([x0, y0, wallX - 1, y1]);
      chambers.push([wallX + 1, y0, x1, y1]);
    }
  }
  // Even/even corners inside are walls already; the corners on the outer frame too
}

/** Opens the wall between rooms (ax, ay) and (bx, by), then room (bx, by) */
function* connect(
  m: MazeFrame,
  ax: number,
  ay: number,
  bx: number,
  by: number,
  line: number,
): MazeRun {
  yield* m.set((ax + bx) / 2, (ay + by) / 2, 1, line);
  yield* m.set(bx, by, 1, line);
}

// Wilson: from each room outside the maze, a random walk until it hits the maze; the walk with its
// loops erased is added. Every spanning tree is equally likely (a uniform spanning tree).
function* wilson(m: MazeFrame, rng: Rng): MazeRun {
  const inMaze = new Uint8Array(m.grid.nodeCount());
  const next = new Int32Array(m.grid.nodeCount()).fill(-1); // the walk's last exit
  const rooms: Room[] = [];
  for (let y = 1; y <= m.lastY; y += 2) for (let x = 1; x <= m.lastX; x += 2) rooms.push([x, y]);
  const [fx, fy] = randomOf(rooms, rng);
  m.t.beginStep();
  yield* m.set(fx, fy, 1, 0);
  yield m.t.mark(m.cell(fx, fy), NodeMark.Visited, 0);
  inMaze[m.cell(fx, fy)] = 1;
  for (const [sx, sy] of rooms) {
    if (inMaze[m.cell(sx, sy)]) continue;
    // Walk; remembering only the last exit from each room erases the loops. The walk as drawn
    // (Frontier marks) drops a loop as soon as it closes, which leaves the same loop-erased walk.
    m.t.beginStep();
    const walk = [m.cell(sx, sy)];
    yield m.t.mark(m.cell(sx, sy), NodeMark.Frontier, 1);
    let x = sx;
    let y = sy;
    while (!inMaze[m.cell(x, y)]) {
      const [nx, ny] = randomOf(roomNeighbours(m, x, y), rng);
      next[m.cell(x, y)] = m.cell(nx, ny);
      x = nx;
      y = ny;
      const cell = m.cell(x, y);
      if (inMaze[cell]) break;
      if (!walk.includes(cell)) {
        walk.push(cell);
        yield m.t.mark(cell, NodeMark.Frontier, 2);
        continue;
      }
      while (walk[walk.length - 1] !== cell) {
        yield m.t.mark(walk[walk.length - 1], NodeMark.Unseen, 3);
        walk.pop();
      }
    }
    // Carve the loop-erased path
    x = sx;
    y = sy;
    yield* m.set(x, y, 1, 4);
    while (!inMaze[m.cell(x, y)]) {
      inMaze[m.cell(x, y)] = 1;
      yield m.t.mark(m.cell(x, y), NodeMark.Visited, 4);
      const to = next[m.cell(x, y)];
      yield* connect(m, x, y, m.grid.xOf(to), m.grid.yOf(to), 4);
      x = m.grid.xOf(to);
      y = m.grid.yOf(to);
    }
  }
}

// Aldous-Broder: one random walk over the rooms; entering a room for the first time opens the wall
// it came through. Also a uniform spanning tree, but slow to finish the last rooms.
function* aldousBroder(m: MazeFrame, rng: Rng): MazeRun {
  let roomsLeft = ((m.lastX + 1) / 2) * ((m.lastY + 1) / 2) - 1;
  const visited = new Uint8Array(m.grid.nodeCount());
  let x = 1;
  let y = 1;
  m.t.beginStep();
  yield* m.set(x, y, 1, 0);
  yield m.t.mark(m.cell(x, y), NodeMark.Visited, 0);
  visited[m.cell(x, y)] = 1;
  while (roomsLeft > 0) {
    const [nx, ny] = randomOf(roomNeighbours(m, x, y), rng);
    // The walker is where the last event is (the current step's cell)
    m.t.beginStep();
    yield m.t.mark(m.cell(nx, ny), NodeMark.Visited, 2);
    if (!visited[m.cell(nx, ny)]) {
      visited[m.cell(nx, ny)] = 1;
      yield* connect(m, x, y, nx, ny, 3);
      roomsLeft--;
    }
    x = nx;
    y = ny;
  }
}

// Growing tree: grows from a list of active rooms, taking the newest one half of the time (long
// corridors, like the backtracker) and a random one otherwise (short branches, like Prim)
function* growingTree(m: MazeFrame, rng: Rng): MazeRun {
  const carved = new Uint8Array(m.grid.nodeCount());
  const active: Room[] = [[1, 1]];
  m.t.beginStep();
  yield* m.set(1, 1, 1, 0);
  yield m.t.mark(m.cell(1, 1), NodeMark.Frontier, 0);
  carved[m.cell(1, 1)] = 1;
  while (active.length > 0) {
    const newest = rng.chance(0.5);
    const pick = newest ? active.length - 1 : rng.uniform(0, active.length - 1);
    const [x, y] = active[pick];
    const options = roomNeighbours(m, x, y).filter(([rx, ry]) => !carved[m.cell(rx, ry)]);
    m.t.beginStep();
    if (options.length === 0) {
      active.splice(pick, 1);
      yield m.t.mark(m.cell(x, y), NodeMark.Visited, 4);
      continue;
    }
    const [nx, ny] = randomOf(options, rng);
    yield* connect(m, x, y, nx, ny, 5);
    carved[m.cell(nx, ny)] = 1;
    active.push([nx, ny]);
    yield m.t.mark(m.cell(nx, ny), NodeMark.Frontier, 6);
  }
}

// Sidewinder: row by row; the top row is one corridor. Elsewhere runs of rooms are joined eastwards,
// and each run ends with a passage north from one random room of it.
function* sidewinder(m: MazeFrame, rng: Rng): MazeRun {
  m.t.beginStep();
  for (let x = 1; x <= m.lastX; x += 2) {
    yield* m.set(x, 1, 1, 0);
    if (x > 1) yield* m.set(x - 1, 1, 1, 0);
    yield m.t.mark(m.cell(x, 1), NodeMark.Visited, 0);
  }
  for (let y = 3; y <= m.lastY; y += 2) {
    m.t.beginStep();
    let runStart = 1;
    for (let x = 1; x <= m.lastX; x += 2) {
      yield* m.set(x, y, 1, 2);
      yield m.t.mark(m.cell(x, y), NodeMark.Frontier, 2);
      const closeRun = x === m.lastX || rng.chance(0.5);
      if (closeRun) {
        const count = (x - runStart) / 2 + 1;
        const north = runStart + 2 * rng.uniform(0, count - 1);
        yield* m.set(north, y - 1, 1, 4);
        for (let r = runStart; r <= x; r += 2) yield m.t.mark(m.cell(r, y), NodeMark.Visited, 5);
        runStart = x + 2;
      } else {
        yield* m.set(x + 1, y, 1, 6);
      }
    }
  }
}

// Binary tree: every room opens to the north or the west (whichever exist, at random). Simple and
// fast, but with a visible bias: long corridors along the top and left edges.
function* binaryTree(m: MazeFrame, rng: Rng): MazeRun {
  for (let y = 1; y <= m.lastY; y += 2) {
    for (let x = 1; x <= m.lastX; x += 2) {
      m.t.beginStep();
      yield* m.set(x, y, 1, 1);
      const north = y > 1;
      const west = x > 1;
      if (north && (!west || rng.chance(0.5))) yield* m.set(x, y - 1, 1, 2);
      else if (west) yield* m.set(x - 1, y, 1, 2);
    }
  }
}

// Eller: one row at a time, keeping only that row's sets. Neighbours in different sets join at
// random; every set carves down at least once, so no set is cut off; the last row joins all sets.
function* eller(m: MazeFrame, rng: Rng): MazeRun {
  const columns = (m.lastX + 1) / 2;
  let setOf = new Array<number>(columns).fill(-1); // by column, -1 = not joined from above
  let nextSet = 0;
  const roomX = (column: number): number => 1 + 2 * column;
  for (let y = 1; y <= m.lastY; y += 2) {
    const last = y === m.lastY;
    m.t.beginStep();
    for (let i = 0; i < columns; i++) {
      yield* m.set(roomX(i), y, 1, 1);
      if (setOf[i] < 0) {
        setOf[i] = nextSet++;
        yield m.t.group(m.cell(roomX(i), y), setOf[i], 2);
      }
    }
    for (let i = 0; i + 1 < columns; i++) {
      const keep = setOf[i];
      const gone = setOf[i + 1];
      if (keep === gone || !(last || rng.chance(0.5))) continue;
      for (let j = 0; j < columns; j++) {
        if (setOf[j] === gone) {
          setOf[j] = keep;
          yield m.t.group(m.cell(roomX(j), y), keep, 4);
        }
      }
      yield* m.set(roomX(i) + 1, y, 1, 5);
    }
    if (last) break;
    // Each set, in the order it first appears in the row: one random room carves down, the others
    // each by a coin flip
    const below = new Array<number>(columns).fill(-1);
    const done = new Array<boolean>(columns).fill(false);
    for (let i = 0; i < columns; i++) {
      if (done[i]) continue;
      const set = setOf[i];
      const members: number[] = [];
      for (let j = i; j < columns; j++) {
        if (setOf[j] === set) {
          members.push(j);
          done[j] = true;
        }
      }
      const forced = members[rng.uniform(0, members.length - 1)];
      for (const j of members) {
        if (j === forced || rng.chance(0.5)) {
          yield* m.set(roomX(j), y + 1, 1, 7);
          yield* m.set(roomX(j), y + 2, 1, 7);
          below[j] = set;
          yield m.t.group(m.cell(roomX(j), y + 2), set, 8);
        }
      }
    }
    for (let i = 0; i < columns; i++) yield m.t.group(m.cell(roomX(i), y), -1, 9);
    setOf = below;
  }
}

function* randomWalls(t: MazeTracer, grid: Grid, rng: Rng): MazeRun {
  for (let cell = 0; cell < grid.nodeCount(); cell++) {
    if (grid.xOf(cell) === 0) t.beginStep();
    if (rng.chance(0.3)) yield* t.set(grid, cell, WALL, 2); // ignored for start and goal
  }
}

function* randomWeights(t: MazeTracer, grid: Grid, rng: Rng): MazeRun {
  // Round "hills" of heavier terrain
  const hills = 6 + Math.trunc(grid.nodeCount() / 60);
  for (let k = 0; k < hills; k++) {
    t.beginStep();
    const cx = rng.uniform(0, grid.width - 1);
    const cy = rng.uniform(0, grid.height - 1);
    const radius = rng.uniform(2, 5);
    const weight = rng.uniform(3, MAX_WEIGHT);
    for (let y = cy - radius; y <= cy + radius; y++) {
      for (let x = cx - radius; x <= cx + radius; x++) {
        const d2 = (x - cx) * (x - cx) + (y - cy) * (y - cy);
        if (grid.inside(x, y) && d2 <= radius * radius) {
          const cell = grid.index(x, y);
          // Lighter towards the edge of the hill
          const w = Math.max(2, weight - Math.trunc((d2 * (weight - 1)) / (radius * radius + 1)));
          yield* t.set(grid, cell, Math.max(grid.weight(cell), w), 4);
        }
      }
    }
  }
}

/**
 * Gets the grid ready for the generator, without randomness: start and goal in the corners, and the
 * canvas it starts from (all walls for the carving mazes, open rooms for Kruskal, an open inside for
 * recursive division, no walls for random walls, no walls or weights for random weights). A grid too
 * small for a maze only loses its walls.
 */
export function prepareMaze(grid: Grid, kind: MazeKind): void {
  if (kind === MazeKind.RandomWalls) {
    grid.clearWalls();
    return;
  }
  if (kind === MazeKind.RandomWeights) {
    grid.clearWalls();
    grid.clearWeights();
    return;
  }
  const bounds = mazeBounds(grid);
  if (!bounds) {
    grid.clearWalls(); // too small for a maze
    return;
  }
  const [lastX, lastY] = bounds;
  grid.clearWeights();
  grid.setStartAndGoal(grid.index(1, 1), grid.index(lastX, lastY));
  // Walls everywhere except the start and goal (setWeight never walls them)
  for (let cell = 0; cell < grid.nodeCount(); cell++) grid.setWeight(cell, WALL);
  if (kind === MazeKind.RandomizedKruskal) {
    for (let y = 1; y <= lastY; y += 2)
      for (let x = 1; x <= lastX; x += 2) grid.setWeight(grid.index(x, y), 1);
  } else if (kind === MazeKind.RecursiveDivision) {
    for (let y = 1; y <= lastY; y++)
      for (let x = 1; x <= lastX; x++) grid.setWeight(grid.index(x, y), 1);
  }
}

/**
 * The generation of a prepared grid as events; it changes `grid` as it goes (every change is a
 * CellWeight event) and makes the same random choices in the same order as before the generators
 * were runs, so the finished grid stays the same.
 */
export function* mazeRun(
  t: MazeTracer,
  grid: Grid,
  kind: MazeKind,
  seed: number | bigint,
): MazeRun {
  const rng = new Rng(BigInt(seed));
  if (kind === MazeKind.RandomWalls) {
    yield* randomWalls(t, grid, rng);
    return;
  }
  if (kind === MazeKind.RandomWeights) {
    yield* randomWeights(t, grid, rng);
    return;
  }
  const bounds = mazeBounds(grid);
  if (!bounds) return;
  const frame = new MazeFrame(t, grid, bounds[0], bounds[1]);
  switch (kind) {
    case MazeKind.RecursiveBacktracker:
      yield* backtracker(frame, rng);
      break;
    case MazeKind.RandomizedPrim:
      yield* prim(frame, rng);
      break;
    case MazeKind.RandomizedKruskal:
      yield* kruskal(frame, rng);
      break;
    case MazeKind.Wilson:
      yield* wilson(frame, rng);
      break;
    case MazeKind.AldousBroder:
      yield* aldousBroder(frame, rng);
      break;
    case MazeKind.GrowingTree:
      yield* growingTree(frame, rng);
      break;
    case MazeKind.Sidewinder:
      yield* sidewinder(frame, rng);
      break;
    case MazeKind.BinaryTree:
      yield* binaryTree(frame, rng);
      break;
    case MazeKind.Eller:
      yield* eller(frame, rng);
      break;
    default:
      yield* division(frame, rng);
      break;
  }
}

/**
 * Replaces the walls (and for RandomWeights the weights). Mazes put the start in the top left and
 * the goal in the bottom right corner; RandomWalls and RandomWeights keep them. Runs the generator to
 * its end.
 */
export function generateMaze(grid: Grid, kind: MazeKind, seed: number | bigint): void {
  prepareMaze(grid, kind);
  const tracer = new MazeTracer(grid);
  const run = mazeRun(tracer, grid, kind, seed);
  while (!run.next().done) {
    // the run changes the grid as it goes
  }
}
