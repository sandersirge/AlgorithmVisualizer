import { describe, expect, it } from 'vitest';
import { Player } from './player';
import { ALL_DISTRIBUTIONS, Distribution, Rng, makeData } from './random';
import { SortTracer, applySort, initialSortState, sortStateOps, undoSort } from './sort-state';
import { Event, EventType } from './event';
import { SORT_ALGORITHMS } from './sorts';

const TAG = 1000; // values are key * TAG + original index, so stability can be checked
/*
 * A permutation of 1..100 on which pdqsort runs out of bad partitions (log2 100 = 6), found by a
 * hill climb that swapped values while the number of bad partitions did not drop (as sort_test)
 */
const PDQ_KILLER = [
  50, 64, 94, 41, 24, 82, 29, 89, 57, 96, 27, 76, 56, 31, 48, 2, 8, 5, 25, 11, 26, 30, 93, 10, 47,
  46, 81, 92, 51, 16, 84, 42, 23, 58, 74, 80, 21, 12, 71, 43, 28, 40, 87, 19, 55, 49, 70, 9, 99, 14,
  52, 7, 63, 65, 53, 34, 22, 13, 95, 4, 33, 1, 86, 88, 35, 83, 98, 32, 97, 90, 78, 36, 73, 75, 69,
  67, 61, 54, 60, 18, 77, 38, 59, 100, 85, 3, 37, 79, 39, 62, 91, 72, 20, 66, 68, 44, 45, 15, 6, 17,
];

function run(id: string, input: number[], tag = TAG): { events: Event[]; tracer: SortTracer } {
  const algorithm = SORT_ALGORITHMS.find((a) => a.id === id)!;
  const tracer = new SortTracer(input, tag);
  const events: Event[] = [];
  for (const e of algorithm.run(tracer)) {
    events.push(e);
    if (events.length > 3_000_000) throw new Error(`${id}: too many steps`);
  }
  return { events, tracer };
}

describe('sorting algorithms', () => {
  it('lists all 32 sorts with unique ids', () => {
    expect(SORT_ALGORITHMS.length).toBe(32);
    expect(new Set(SORT_ALGORITHMS.map((a) => a.id)).size).toBe(32);
  });

  for (const algorithm of SORT_ALGORITHMS) {
    it(`${algorithm.id}: sorts, replays and undoes`, () => {
      const max = algorithm.maxSize ?? 300;
      const sizes = [...new Set([0, 1, 2, 3, 5, 8, 13, 40].map((n) => Math.min(n, max)))];
      for (const size of sizes) {
        for (const distribution of ALL_DISTRIBUTIONS) {
          for (const seed of [1, 7]) {
            // Sorts that write back numbers they worked out (bead sort) get the plain keys
            const tag = algorithm.rebuildsValues ? 1 : TAG;
            const keys = makeData(size, distribution, seed);
            const input = keys.map((k, i) => (tag === 1 ? k : k * TAG + i));
            const { events, tracer } = run(algorithm.id, input, tag);
            const expected = [...input].sort((a, b) => a - b);
            const result = [...tracer.values];
            if (algorithm.stable) {
              expect(result, `${algorithm.id} n=${size}`).toEqual(expected);
            } else {
              expect(result.map((v) => Math.trunc(v / tag))).toEqual(
                expected.map((v) => Math.trunc(v / tag)),
              );
              expect([...result].sort((a, b) => a - b)).toEqual(expected);
            }
            const state = initialSortState(input, tag);
            for (const e of events) {
              applySort(state, e);
              expect(e.line).toBeLessThan(algorithm.pseudocode.length);
            }
            expect(state.values).toEqual(tracer.values);
            expect(state.frames.length).toBe(0);
            for (let i = events.length - 1; i >= 0; i--) undoSort(state, events[i]);
            expect(state.values).toEqual(input);
            expect(state.comparisons + state.swaps + state.writes + state.calls).toBe(0);
          }
        }
      }
    }, 30_000);
  }
});

const countType = (events: Event[], type: EventType): number =>
  events.filter((e) => e.type === type).length;
const hasMessage = (tracer: SortTracer, start: string): boolean =>
  tracer.messages.some((m) => m.startsWith(start));

describe('the 3.1 sorts', () => {
  it('pdqsort: linear on sorted and equal input, heap sort on a killer input', () => {
    // Sorted input: one partition that needs no swap, then insertion sort finishes both sides
    const sorted = Array.from({ length: 200 }, (_, i) => i + 1);
    let { events, tracer } = run('pdq', sorted, 1);
    expect(countType(events, EventType.Compare)).toBeLessThan(3 * 200);
    expect(countType(events, EventType.Call)).toBe(1);
    expect(hasMessage(tracer, 'already partitioned')).toBe(true);
    expect(hasMessage(tracer, 'too many bad')).toBe(false);

    // All equal: the values equal to a[lo-1] are put aside, no heap sort
    ({ events, tracer } = run('pdq', new Array(300).fill(7), 1));
    expect(countType(events, EventType.Compare)).toBeLessThan(4 * 300);
    expect(hasMessage(tracer, 'too many bad')).toBe(false);

    // A killer input: the bad partitions use up the limit and the range is heap sorted
    ({ tracer } = run('pdq', PDQ_KILLER, 1));
    expect(hasMessage(tracer, 'bad partition')).toBe(true);
    expect(hasMessage(tracer, 'too many bad partitions: heap sort')).toBe(true);
    expect(tracer.values).toEqual([...PDQ_KILLER].sort((a, b) => a - b));
  });

  it('in-place merge sort uses no helper array', () => {
    const input = makeData(100, Distribution.Random, 3);
    const { events, tracer } = run('inplace_merge', input, 1);
    const state = initialSortState(input);
    for (const e of events) applySort(state, e);
    expect(tracer.values).toEqual([...input].sort((a, b) => a - b));
    expect(state.auxWrites).toBe(0);
    expect(countType(events, EventType.AuxSet)).toBe(0);
  });

  it('bead sort: zeros and duplicates, two counter writes per bead', () => {
    const { events, tracer } = run('bead', [3, 0, 2, 0, 3, 1, 5, 2], 1);
    expect(tracer.values).toEqual([0, 0, 1, 2, 2, 3, 3, 5]);
    expect(tracer.counts.every((c) => c === 0)).toBe(true);
    // Every bead falls once and is taken off once; one write per row
    expect(countType(events, EventType.CountSet)).toBe(2 * 16);
    expect(countType(events, EventType.Set)).toBe(8);
    expect(countType(events, EventType.Compare)).toBe(0);
    expect(run('bead', [0, 0, 0, 0, 0], 1).tracer.values).toEqual([0, 0, 0, 0, 0]);
  });

  it('sleep sort: zeros and duplicates, stable, one tick per value up to the largest', () => {
    const input = [3, 0, 2, 0, 3, 1].map((k, i) => k * TAG + i);
    const { events, tracer } = run('sleep', input);
    expect(tracer.values).toEqual([...input].sort((a, b) => a - b));
    expect(tracer.messages.filter((m) => m.startsWith('tick')).length).toBe(4);
    expect(countType(events, EventType.AuxSet)).toBe(6);
    expect(countType(events, EventType.Set)).toBe(6);
    const slow = run('sleep', [999, 1], 1).tracer;
    expect(slow.messages.filter((m) => m.startsWith('tick')).length).toBe(1000);
  });

  it('radix sort in base 256: one pass below 256, two up to 999', () => {
    const passes = (input: number[]): number => {
      const { tracer } = run('radix_lsd_256', input, 1);
      expect(tracer.values).toEqual([...input].sort((a, b) => a - b));
      return tracer.messages.filter((m) => m.startsWith('sorting by')).length;
    };
    expect(passes([200, 3, 255, 0, 17])).toBe(1);
    expect(passes([999, 256, 3, 0, 512, 255])).toBe(2);
  });
});

describe('player', () => {
  it('seeks match a plain replay, also across keyframes', () => {
    const input = makeData(200, ALL_DISTRIBUTIONS[0], 3);
    const algorithm = SORT_ALGORITHMS.find((a) => a.id === 'insertion')!;
    const events = [...algorithm.run(new SortTracer(input))];
    const player = new Player(sortStateOps);
    player.load(initialSortState(input), algorithm.run(new SortTracer(input)));
    const rng = new Rng(5);
    for (let k = 0; k < 30; k++) {
      const target = rng.uniform(0, events.length);
      player.seek(target);
      const expected = initialSortState(input);
      for (let i = 0; i < target; i++) applySort(expected, events[i]);
      expect(player.cursor).toBe(target);
      expect(player.state.values).toEqual(expected.values);
    }
  });

  it('coarse steps stop at step starts', () => {
    const input = makeData(30, ALL_DISTRIBUTIONS[0], 1);
    const algorithm = SORT_ALGORITHMS.find((a) => a.id === 'bubble')!;
    const player = new Player(sortStateOps);
    player.load(initialSortState(input), algorithm.run(new SortTracer(input)));
    player.stepUnitForward();
    player.stepUnitForward();
    const at = player.cursor;
    expect(player.peek()?.begins).toBe(true);
    player.stepUnitBack();
    expect(player.cursor).toBeLessThan(at);
  });

  it('the gate holds playback until opened', () => {
    const input = makeData(10, ALL_DISTRIBUTIONS[0], 1);
    const algorithm = SORT_ALGORITHMS.find((a) => a.id === 'selection')!;
    const player = new Player(sortStateOps);
    player.load(initialSortState(input), algorithm.run(new SortTracer(input)));
    player.setGate((e) => e.type === 0);
    let guard = 0;
    while (player.stepForward() && guard++ < 100) {
      /* until the first compare */
    }
    expect(player.waitingAtGate()).toBe(true);
    expect(player.stepForward()).toBe(false);
    player.openGate();
    expect(player.stepForward()).toBe(true);
  });
});

describe('random data', () => {
  it('matches the desktop generator', () => {
    // SplitMix64 from seed 1, first value (known reference value)
    expect(new Rng(1).next()).toBe(0x910a2dec89025cc1n);
  });
});
