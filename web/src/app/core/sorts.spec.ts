import { describe, expect, it } from 'vitest';
import { Player } from './player';
import { ALL_DISTRIBUTIONS, Rng, makeData } from './random';
import { SortTracer, applySort, initialSortState, sortStateOps, undoSort } from './sort-state';
import { Event } from './event';
import { SORT_ALGORITHMS } from './sorts';

const TAG = 1000; // values are key * TAG + original index, so stability can be checked

function run(id: string, input: number[]): { events: Event[]; tracer: SortTracer } {
  const algorithm = SORT_ALGORITHMS.find((a) => a.id === id)!;
  const tracer = new SortTracer(input, TAG);
  const events: Event[] = [];
  for (const e of algorithm.run(tracer)) {
    events.push(e);
    if (events.length > 3_000_000) throw new Error(`${id}: too many steps`);
  }
  return { events, tracer };
}

describe('sorting algorithms', () => {
  it('lists all 27 sorts with unique ids', () => {
    expect(SORT_ALGORITHMS.length).toBe(27);
    expect(new Set(SORT_ALGORITHMS.map((a) => a.id)).size).toBe(27);
  });

  for (const algorithm of SORT_ALGORITHMS) {
    it(`${algorithm.id}: sorts, replays and undoes`, () => {
      const max = algorithm.maxSize ?? 300;
      const sizes = [...new Set([0, 1, 2, 3, 5, 8, 13, 40].map((n) => Math.min(n, max)))];
      for (const size of sizes) {
        for (const distribution of ALL_DISTRIBUTIONS) {
          for (const seed of [1, 7]) {
            const keys = makeData(size, distribution, seed);
            const input = keys.map((k, i) => k * TAG + i);
            const { events, tracer } = run(algorithm.id, input);
            const expected = [...input].sort((a, b) => a - b);
            const result = [...tracer.values];
            if (algorithm.stable) {
              expect(result, `${algorithm.id} n=${size}`).toEqual(expected);
            } else {
              expect(result.map((v) => Math.trunc(v / TAG))).toEqual(
                expected.map((v) => Math.trunc(v / TAG)),
              );
              expect([...result].sort((a, b) => a - b)).toEqual(expected);
            }
            const state = initialSortState(input, TAG);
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
