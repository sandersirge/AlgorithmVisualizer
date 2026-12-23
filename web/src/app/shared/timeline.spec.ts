// The marks on the step slider: the same table as testTimeline and testStepSlider in
// tests/gui_logic_test.cpp
import { describe, expect, it } from 'vitest';
import { Event, EventType, event } from '../core/event';
import { Player } from '../core/player';
import {
  Marks,
  TimelineIndex,
  hoverText,
  layout,
  position,
  snap,
  stepAt,
  tickStride,
  unitNumber,
} from './timeline';

function range(first: number, last: number, by: number): number[] {
  const steps: number[] = [];
  for (let s = first; s <= last; s += by) steps.push(s);
  return steps;
}

/** 100 events, a unit every 10, line 1 at events 29 and 59 (steps 30 and 60) */
function* countRun(): Generator<Event> {
  for (let i = 0; i < 100; i++) {
    yield event({
      type: EventType.Message,
      begins: i % 10 === 0,
      line: i === 29 || i === 59 ? 1 : 0,
    });
  }
}

describe('timeline', () => {
  const cases: [string, number[], number[], number, number, Marks][] = [
    ['room for all', [0, 3, 6], [], 10, 100, { ticks: [0, 3, 6], breakpoints: [] }],
    [
      'breakpoints merge and win over ticks',
      [0, 3, 6],
      [3, 4, 9],
      10,
      100,
      { ticks: [0, 6], breakpoints: [3, 9] },
    ],
    [
      'a squeezed end',
      [0, 50, 80, 95, 97, 99],
      [],
      100,
      100,
      { ticks: [0, 50, 80, 95], breakpoints: [] },
    ],
    [
      'every 20th of a dense run',
      range(0, 999, 1),
      [],
      1000,
      300,
      { ticks: range(19, 999, 20), breakpoints: [] },
    ],
    [
      'a breakpoint on every step',
      [],
      range(1, 1000, 1),
      1000,
      300,
      { ticks: [], breakpoints: range(1, 1000, 40) },
    ],
    [
      'breakpoints hide only the ticks under them',
      range(0, 999, 1),
      range(1, 1000, 1),
      1000,
      300,
      { ticks: [...range(19, 979, 40), 999], breakpoints: range(1, 1000, 40) },
    ],
    ['the ends', [0], [100], 100, 50, { ticks: [0], breakpoints: [100] }],
    ['an empty run', [], [], 0, 100, { ticks: [], breakpoints: [] }],
    ['no width', [0, 5], [3], 10, 0, { ticks: [], breakpoints: [] }],
  ];
  for (const [name, starts, breaks, total, width, expected] of cases) {
    it(`marks: ${name}`, () => {
      expect(layout(starts, breaks, total, width)).toEqual(expected);
    });
  }

  it('marks at twice the scale and in a capped run', () => {
    expect(layout([0, 3, 6], [3, 4, 9], 10, 200, 12, 24)).toEqual({
      ticks: [0, 6],
      breakpoints: [3, 9],
    });
    expect(layout(range(0, 299_999, 1), [], 2_000_000, 900).ticks.length).toBeLessThan(150);
  });

  it('thins ticks to every 1st, 2nd, 5th, 10th, ...', () => {
    const strides: [number, number, number][] = [
      [0, 100, 1],
      [16, 100, 1],
      [17, 100, 2],
      [40, 100, 5],
      [100, 100, 10],
      [5, 0, 5],
    ];
    for (const [count, width, stride] of strides) expect(tickStride(count, width, 6)).toBe(stride);
  });

  it('finds the step under a pixel and the pixel of a step', () => {
    expect(stepAt(-5, 10, 100)).toBe(0);
    expect(stepAt(14, 10, 100)).toBe(1);
    expect(stepAt(15, 10, 100)).toBe(2);
    expect(stepAt(400, 10, 100)).toBe(10);
    expect(stepAt(5, 0, 100)).toBe(0);
    expect(stepAt(5, 10, 0)).toBe(0);
    expect(position(5, 10, 100)).toBe(50);
    expect(position(0, 0, 100)).toBe(0);
  });

  it('snaps clicks to the nearest mark within reach', () => {
    const marks = [20, 26, 80];
    expect(snap(16, marks, 100, 100)).toBe(20);
    expect(snap(14.9, marks, 100, 100)).toBeNull();
    expect(snap(15, marks, 100, 100)).toBe(20);
    expect(snap(24, marks, 100, 100)).toBe(26);
    expect(snap(23, marks, 100, 100)).toBe(20);
    expect(snap(85, marks, 100, 100)).toBe(80);
    expect(snap(90, marks, 100, 100, 10)).toBe(80);
    expect(snap(20, [], 100, 100)).toBeNull();
  });

  it('counts units and writes the hover text', () => {
    const starts = [2, 10, 20];
    expect([0, 2, 9, 10, 500].map((step) => unitNumber(starts, step))).toEqual([0, 1, 1, 2, 3]);
    expect(hoverText(12, starts, 'pass', 4, '    swap a, b', false)).toEqual({
      title: 'Step 12 · pass 2',
      detail: 'Line 5: swap a, b',
    });
    expect(hoverText(10, starts, 'pass', 4, 'swap', true)).toEqual({
      title: 'Step 10 · start of pass 2',
      detail: 'Breakpoint, line 5: swap',
    });
    expect(hoverText(1, starts, 'pass', -1, '', false)).toEqual({ title: 'Step 1', detail: '' });
    expect(hoverText(12, starts, '', -1, '', false)).toEqual({ title: 'Step 12', detail: '' });
  });

  it('follows the recording without recording anything itself', () => {
    const player = new Player<{ value: number }>({
      apply: (s) => void s.value++,
      undo: (s) => void s.value--,
      clone: (s) => ({ ...s }),
    });
    const index = new TimelineIndex();
    player.load({ value: 0 }, countRun());
    player.prefetch(35);
    index.update(player, [false, true]);
    expect(index.starts).toEqual([0, 10, 20, 30]);
    expect(index.breaks).toEqual([30]);
    expect(player.recorded).toBe(35);
    player.prefetch(1000);
    index.update(player, [false, true]);
    expect(index.starts.length).toBe(10);
    expect(index.breaks).toEqual([30, 60]);
    expect(index.isBreak(60)).toBe(true);
    expect(index.isBreak(59)).toBe(false);
    const revision = index.revision;
    index.update(player, [false, true]);
    expect(index.revision).toBe(revision);
    index.update(player, [false, false]);
    expect(index.breaks).toEqual([]);
    expect(index.starts.length).toBe(10);
    player.load({ value: 0 }, countRun());
    index.update(player, [false, true]);
    expect(index.starts).toEqual([]);
    expect(index.breaks).toEqual([]);
  });
});
