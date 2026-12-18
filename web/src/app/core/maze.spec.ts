// Maze generators as runs (mazes.ts): the same grids as before they were generators, events that
// replay and undo, perfect mazes that are trees. tests/maze_test.cpp checks the same.
import { describe, expect, it, vi } from 'vitest';
import { Event, EventType } from './event';
import { GraphState, applyGraph, cloneGraphState, undoGraph } from './graph-state';
import { Grid } from './grid';
import {
  ALL_MAZES,
  MazeKind,
  MazeTracer,
  generateMaze,
  mazeInfo,
  mazeIsPerfect,
  mazeName,
  mazeRun,
  prepareMaze,
} from './mazes';

// Many random rounds: slow machines (and a busy CI runner) need more than the default 5 s
vi.setConfig({ testTimeout: 60_000 });

/** FNV-1a over 32-bit words (as in maze_test.cpp) */
class Fnv {
  value = 2166136261;
  add(word: number): void {
    for (let k = 0; k < 4; k++) {
      this.value ^= (word >>> (8 * k)) & 0xff;
      this.value = Math.imul(this.value, 16777619) >>> 0;
    }
  }
}

const HASH_SIZES = [
  [5, 5],
  [6, 4],
  [7, 5],
  [15, 11],
  [16, 12],
  [24, 9],
  [41, 37],
];
const HASH_SEEDS = [1, 2, 5, 77];

/** Every maze on HASH_SIZES x HASH_SEEDS, hashed: weights, start and goal */
function mazeHash(kind: MazeKind): number {
  const hash = new Fnv();
  for (const [w, h] of HASH_SIZES) {
    for (const seed of HASH_SEEDS) {
      const grid = new Grid(w, h);
      generateMaze(grid, kind, seed);
      for (let cell = 0; cell < grid.nodeCount(); cell++) hash.add(grid.weight(cell));
      hash.add(grid.start);
      hash.add(grid.goal);
    }
  }
  return hash.value;
}

// The grids generateMaze made before the generators became runs (and Eller's since it was added), in
// the order of ALL_MAZES. The same numbers are in maze_test.cpp.
const EXPECTED_HASHES = [
  0x5ee2ed7d, 0xccf12afd, 0x8b3f815d, 0xb0d6c6bd, 0xf792d3fd, 0xc1c5279d, 0xd934f64d, 0xa7d0f91d,
  0x7612e7fd, 0x4d36f00d, 0x1ebf4df8, 0x2f49e37d,
];

/** Open cells all connected, and as many straight passages between them as open cells - 1 */
function isTree(grid: Grid): boolean {
  let open = 0;
  let edges = 0;
  let first = -1;
  for (let cell = 0; cell < grid.nodeCount(); cell++) {
    if (grid.isWall(cell)) continue;
    open++;
    if (first < 0) first = cell;
    if (grid.open(grid.xOf(cell) + 1, grid.yOf(cell))) edges++;
    if (grid.open(grid.xOf(cell), grid.yOf(cell) + 1)) edges++;
  }
  if (first < 0) return false;
  const seen = new Uint8Array(grid.nodeCount());
  const queue = [first];
  seen[first] = 1;
  let reached = 0;
  while (queue.length > 0) {
    const cell = queue.shift()!;
    reached++;
    for (const [dx, dy] of [
      [1, 0],
      [-1, 0],
      [0, 1],
      [0, -1],
    ]) {
      const x = grid.xOf(cell) + dx;
      const y = grid.yOf(cell) + dy;
      if (grid.open(x, y) && !seen[grid.index(x, y)]) {
        seen[grid.index(x, y)] = 1;
        queue.push(grid.index(x, y));
      }
    }
  }
  return reached === open && edges === open - 1;
}

/** No room for two rooms (see mazeBounds in mazes.ts) */
function tooSmall(grid: Grid): boolean {
  return grid.width === 2 || grid.height === 2 || (grid.width <= 4 && grid.height <= 4);
}

const SIZES = [
  [2, 2],
  [2, 9],
  [3, 3],
  [3, 9],
  [9, 3],
  [4, 4],
  [5, 5],
  [6, 7],
  [12, 8],
  [15, 11],
  [20, 13],
  [31, 21],
];

function sameGrid(a: Grid, b: Grid): boolean {
  if (a.width !== b.width || a.height !== b.height || a.start !== b.start || a.goal !== b.goal)
    return false;
  for (let cell = 0; cell < a.nodeCount(); cell++)
    if (a.weight(cell) !== b.weight(cell)) return false;
  return a.diagonal === b.diagonal;
}

describe('maze generators', () => {
  it('make the same grids as before (hashes shared with the desktop app)', () => {
    expect(ALL_MAZES.map((kind) => mazeHash(kind))).toEqual(EXPECTED_HASHES);
  });

  for (const kind of ALL_MAZES) {
    it(`${mazeName(kind)}: the run builds generateMaze's grid, and its events replay and undo`, () => {
      const info = mazeInfo(kind);
      for (const [w, h] of SIZES) {
        for (const seed of [1, 4, 9]) {
          const name = `${mazeName(kind)} ${w}x${h} seed ${seed}`;
          // A grid with some walls and weights to start from (random walls keep the weights)
          const start = new Grid(w, h);
          for (let cell = 0; cell < start.nodeCount(); cell += 3)
            start.setWeight(cell, cell % 2 === 0 ? Grid.WALL : 4);
          const expected = start.clone();
          generateMaze(expected, kind, seed);

          const canvas = start.clone();
          prepareMaze(canvas, kind);
          const built = canvas.clone();
          const tracer = new MazeTracer(built);
          const initial = cloneGraphState(tracer.state);
          const events: Event[] = [...mazeRun(tracer, built, kind, seed)];
          expect(sameGrid(built, expected), name).toBe(true);
          expect([canvas.start, canvas.goal], name).toEqual([expected.start, expected.goal]);

          // Replaying the events gives the tracer's state and the finished grid's weights
          const state: GraphState = cloneGraphState(initial);
          for (const e of events) {
            expect(
              [EventType.CellWeight, EventType.Mark, EventType.NodeGroup].includes(e.type),
              name,
            ).toBe(true);
            expect(e.line >= 0 && e.line < info.pseudocode.length, name).toBe(true);
            expect(info.captions[e.line], name).not.toBe('');
            if (e.type === EventType.CellWeight) {
              expect(e.value !== e.old && e.old === state.cells[e.a], name).toBe(true);
              if (e.value === Grid.WALL) expect([expected.start, expected.goal]).not.toContain(e.a);
            }
            applyGraph(state, e);
          }
          expect(state, name).toEqual(tracer.state);
          expect(Array.from(state.cells), name).toEqual(
            Array.from({ length: expected.nodeCount() }, (_, c) => expected.weight(c)),
          );
          for (const e of [...events].reverse()) undoGraph(state, e);
          expect(state, name + ': undoing every event gives the empty canvas again').toEqual(
            initial,
          );

          expect(expected.isWall(expected.start) || expected.isWall(expected.goal), name).toBe(
            false,
          );
          if (mazeIsPerfect(kind)) {
            if (tooSmall(expected)) {
              let walls = 0;
              for (let cell = 0; cell < expected.nodeCount(); cell++)
                if (expected.isWall(cell)) walls++;
              expect([walls, events.length], name + ': too small for a maze').toEqual([0, 0]);
            } else {
              expect(isTree(expected), name + ': a perfect maze (a tree)').toBe(true);
            }
          }
        }
      }
    });
  }

  it('have their info: unique ids, descriptions, a caption per pseudocode line', () => {
    const ids = new Set<string>();
    for (const kind of ALL_MAZES) {
      const info = mazeInfo(kind);
      expect(info.kind).toBe(kind);
      expect(info.id.startsWith('maze_') && !ids.has(info.id)).toBe(true);
      ids.add(info.id);
      expect(info.description && info.time && info.space && info.stepUnit).toBeTruthy();
      expect(info.pseudocode.length).toBeGreaterThan(0);
      expect(info.captions.length).toBe(info.pseudocode.length);
    }
    expect(ALL_MAZES[ALL_MAZES.length - 1]).toBe(MazeKind.Eller);
    expect(mazeIsPerfect(MazeKind.Eller)).toBe(true);
  });

  it("Eller's: one column, one row, tall and wide grids are perfect mazes, the same per seed", () => {
    for (const [w, h] of [
      [3, 25],
      [25, 3],
      [4, 30],
      [61, 5],
      [45, 45],
    ]) {
      for (let seed = 1; seed <= 20; seed++) {
        const a = new Grid(w, h);
        const b = new Grid(w, h);
        generateMaze(a, MazeKind.Eller, seed);
        generateMaze(b, MazeKind.Eller, seed);
        expect(isTree(a), `Eller ${w}x${h} seed ${seed}`).toBe(true);
        expect(sameGrid(a, b)).toBe(true);
      }
    }
    const a = new Grid(31, 21);
    const b = new Grid(31, 21);
    generateMaze(a, MazeKind.Eller, 1);
    generateMaze(b, MazeKind.Eller, 2);
    expect(sameGrid(a, b)).toBe(false);
  });
});
