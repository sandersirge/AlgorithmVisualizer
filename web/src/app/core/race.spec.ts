// Races and the sorting benchmark. Mirrors tests/race_test.cpp and tests/benchmark_test.cpp: one
// operation per racer per tick, seeking from either side gives the same states, totals and places
// match full runs; benchmark counts match a replay, sizes, the limit and the axis number format.
import { describe, expect, it } from 'vitest';
import {
  BenchmarkMetric,
  SortBenchmark,
  SortCounts,
  benchmarkSizes,
  metricValue,
  shortCount,
} from './benchmark';
import { GraphTracer } from './graph-state';
import { ALL_MAZES, Grid, MazeKind, generateMaze } from './grid';
import { PATH_ALGORITHMS, PathAlgorithm, findPath } from './paths';
import { PathRace, SortRace } from './race';
import { Distribution, Rng, makeData } from './random';
import { SortTracer, applySort, initialSortState } from './sort-state';
import { SORT_ALGORITHMS, SortAlgorithm, findSort } from './sorts';

function sorts(...ids: string[]): SortAlgorithm[] {
  return ids.map((id) => findSort(id)!);
}

function fullWork(algorithm: SortAlgorithm, input: number[]): number {
  let work = 0;
  for (const e of algorithm.run(new SortTracer(input))) work += SortRace.isWork(e) ? 1 : 0;
  return work;
}

describe('SortRace', () => {
  it('moves every racer one operation per tick', () => {
    const input = makeData(24, Distribution.Random, 5);
    const algorithms = sorts('bubble', 'insertion', 'merge', 'quick');
    const race = new SortRace();
    race.start(algorithms, input);
    race.prefetch(10_000_000);
    expect(race.lengthKnown()).toBe(true);
    let longest = 0;
    algorithms.forEach((a, i) => {
      const expected = fullWork(a, input);
      expect(race.total(i), a.id).toBe(expected);
      longest = Math.max(longest, expected);
    });
    expect(race.length()).toBe(longest);
    for (let tick = 0; tick <= longest + 3; tick++) {
      race.seek(tick);
      for (let i = 0; i < race.laneCount; i++) {
        expect(SortRace.work(race.lane(i).player.state)).toBe(Math.min(tick, race.total(i)));
      }
    }
    race.seek(longest);
    for (let i = 0; i < race.laneCount; i++) {
      const values = race.lane(i).player.state.values;
      expect(values).toEqual([...values].sort((x, y) => x - y));
      expect(race.finished(i)).toBe(true);
    }
  });

  it('gives the same states when seeking from either side', () => {
    const input = makeData(20, Distribution.Reversed, 2);
    const algorithms = sorts('selection', 'heap', 'counting');
    const forward = new SortRace();
    const jumping = new SortRace();
    forward.start(algorithms, input);
    jumping.start(algorithms, input);
    forward.prefetch(10_000_000);
    jumping.prefetch(10_000_000);
    const rng = new Rng(9n);
    for (let k = 0; k < 60; k++) {
      const tick = rng.uniform(0, forward.length() + 2);
      forward.seek(0);
      for (let t = 0; t <= tick; t++) forward.seek(t);
      jumping.seek(tick);
      for (let i = 0; i < forward.laneCount; i++) {
        expect(jumping.lane(i).player.cursor).toBe(forward.lane(i).player.cursor);
        expect(jumping.lane(i).player.state.values).toEqual(forward.lane(i).player.state.values);
      }
    }
  });

  it('gives places, sharing ties', () => {
    const input = makeData(30, Distribution.Sorted, 1);
    const race = new SortRace();
    race.start(sorts('selection', 'insertion', 'bubble'), input);
    race.prefetch(10_000_000);
    expect(race.place(0)).toBe(0);
    race.seek(race.length());
    expect(race.total(1)).toBe(29);
    expect(race.total(2)).toBe(29);
    expect([race.place(1), race.place(2), race.place(0)]).toEqual([1, 1, 3]);
    race.seek(29);
    expect([race.finished(1), race.finished(2), race.finished(0)]).toEqual([true, true, false]);
  });

  it('stops a long racer at the step limit', () => {
    const race = new SortRace();
    race.start(sorts('bogo', 'insertion'), makeData(7, Distribution.Reversed, 1), 50);
    race.prefetch(1000);
    expect(race.limitReached(0)).toBe(true);
    expect(race.lengthKnown()).toBe(true);
  });
});

describe('PathRace', () => {
  it('runs every path search on random grids and mazes', () => {
    const all: readonly PathAlgorithm[] = PATH_ALGORITHMS;
    const rng = new Rng(17n);
    for (let round = 0; round < 12; round++) {
      const grid = new Grid(rng.uniform(4, 16), rng.uniform(4, 12));
      grid.diagonal = round % 2 === 0;
      if (round % 3 === 0) generateMaze(grid, ALL_MAZES[Math.trunc(round / 3) % 4], round);
      else generateMaze(grid, MazeKind.RandomWalls, round);
      const racers = [0, 1, 2, 3].map((k) => all[(round * 4 + k) % all.length]);
      const race = new PathRace();
      race.start(racers, grid);
      race.prefetch(10_000_000);
      racers.forEach((algorithm, i) => {
        const tracer = new GraphTracer(grid.nodeCount());
        const problem = { space: grid, grid, start: grid.start, goal: grid.goal };
        let work = 0;
        for (const e of algorithm.run(tracer, problem)) work += PathRace.isWork(e) ? 1 : 0;
        expect(race.total(i), algorithm.id).toBe(work);
      });
      const step = 1 + Math.trunc(race.length() / 40);
      for (let tick = 0; tick <= race.length() + 2; tick += step) {
        race.seek(tick);
        for (let i = 0; i < race.laneCount; i++) {
          expect(race.work(i)).toBe(Math.min(tick, race.total(i)));
        }
      }
      race.seek(race.length());
      const found = race.path(0).length > 0;
      for (let i = 0; i < race.laneCount; i++) {
        expect(race.finished(i)).toBe(true);
        expect(race.path(i).length > 0).toBe(found);
      }
      const middle = Math.trunc(race.length() / 2);
      race.seek(middle);
      const fromEnd = racers.map((_, i) => [...race.lane(i).player.state.marks]);
      race.seek(0);
      race.seek(middle);
      racers.forEach((_, i) => expect([...race.lane(i).player.state.marks]).toEqual(fromEnd[i]));
    }
  });

  it('lets A* beat Dijkstra on an open grid with the same path cost', () => {
    const race = new PathRace();
    race.start([findPath('dijkstra')!, findPath('astar')!], new Grid(20, 14));
    race.prefetch(10_000_000);
    expect(race.total(1)).toBeLessThanOrEqual(race.total(0));
    race.seek(race.length());
    expect(race.pathCost(0)).toBeGreaterThan(0);
    expect(race.pathCost(1)).toBe(race.pathCost(0));
    expect(race.place(1)).toBe(1);
  });
});

describe('SortBenchmark', () => {
  it('makes sizes about sqrt(2) apart', () => {
    expect(benchmarkSizes(2048)).toEqual([
      8, 11, 16, 23, 32, 45, 64, 91, 128, 181, 256, 362, 512, 724, 1024, 1448, 2048,
    ]);
    expect(benchmarkSizes(100).at(-1)).toBe(91);
    expect(benchmarkSizes(5)).toEqual([]);
  });

  it('writes short counts', () => {
    expect([0, 950, 4321, 12_345, 1_234_567, 999_999, 1000, 9960].map(shortCount)).toEqual([
      '0',
      '950',
      '4.3k',
      '12k',
      '1.2M',
      '1M',
      '1k',
      '10k',
    ]);
  });

  it('counts what a replay counts', () => {
    const algorithms = SORT_ALGORITHMS.filter((a) => a.id !== 'bogo');
    const sizes = [8, 16, 40];
    const benchmark = new SortBenchmark(algorithms, sizes, Distribution.Random, 7);
    while (benchmark.run(10_000)) {
      /* measure */
    }
    expect(benchmark.finished() && benchmark.progress() === 1 && benchmark.current() === '').toBe(
      true,
    );
    for (const series of benchmark.series) {
      expect(series.points.length, series.algorithm.id).toBe(sizes.length);
      for (const point of series.points) {
        const input = makeData(point.size, Distribution.Random, 7);
        const state = initialSortState(input);
        let steps = 0;
        for (const e of series.algorithm.run(new SortTracer(input))) {
          applySort(state, e);
          steps++;
        }
        const c = point.counts;
        expect([c.comparisons, c.swaps, c.writes, c.helperWrites, c.steps]).toEqual([
          state.comparisons,
          state.swaps,
          state.writes,
          state.auxWrites,
          steps,
        ]);
      }
    }
  });

  it('stops a series at the limit', () => {
    const benchmark = new SortBenchmark(
      sorts('bubble', 'merge'),
      benchmarkSizes(256),
      Distribution.Reversed,
      1,
      1500,
    );
    while (benchmark.run(100)) {
      /* measure */
    }
    const [bubble, merge] = benchmark.series;
    expect(bubble.stoppedAt).toBeGreaterThan(0);
    expect(bubble.stoppedAt).toBeLessThanOrEqual(64);
    expect(bubble.points.at(-1)!.size).toBeLessThan(bubble.stoppedAt);
    expect(bubble.points.every((p) => p.counts.steps < 1500)).toBe(true);
    expect(merge.stoppedAt === 0 || merge.stoppedAt > bubble.stoppedAt).toBe(true);
  });

  it('works in small slices', () => {
    const benchmark = new SortBenchmark(sorts('insertion'), [8, 16, 32], Distribution.Random, 3);
    let last = benchmark.progress();
    let calls = 0;
    while (benchmark.run(7)) {
      expect(benchmark.progress()).toBeGreaterThanOrEqual(last);
      expect(benchmark.current()).not.toBe('');
      last = benchmark.progress();
      calls++;
    }
    expect(calls).toBeGreaterThan(10);
    const empty = new SortBenchmark([], [], Distribution.Random, 1);
    expect(empty.finished() && !empty.run(100) && empty.progress() === 1).toBe(true);
  });

  it('computes metric values', () => {
    const c = Object.assign(new SortCounts(), {
      comparisons: 5,
      swaps: 2,
      writes: 3,
      helperWrites: 4,
      steps: 20,
    });
    expect(
      [BenchmarkMetric.Comparisons, BenchmarkMetric.Moves, BenchmarkMetric.Steps].map((m) =>
        metricValue(c, m),
      ),
    ).toEqual([5, 9, 20]);
  });
});
