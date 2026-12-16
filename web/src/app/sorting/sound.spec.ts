// The sorting tab's sound: pitch, tone length, which events sound, the throttle and the finish
// sweep. Mirrors testSound() in tests/gui_logic_test.cpp.
import { describe, expect, it } from 'vitest';
import { Event, EventType } from '../core/event';
import { initialSortState } from '../core/sort-state';
import {
  SOUND,
  Throttle,
  audibleAdvance,
  newestTone,
  pitch,
  sweep,
  toneFraction,
  toneSeconds,
} from './sound';

function event(type: EventType, a: number, value = 0): Event {
  return { type, flags: 0, begins: false, line: -1, a, b: -1, c: -1, value, old: 0, old2: 0 };
}

describe('sorting sound', () => {
  it('maps values to pitch on a log scale', () => {
    expect(pitch(0)).toBeCloseTo(120, 6);
    expect(pitch(1)).toBeCloseTo(1200, 6);
    expect(pitch(0.5)).toBeCloseTo(379.4733, 3);
    expect(pitch(-1)).toBeCloseTo(120, 6);
    expect(pitch(2)).toBeCloseTo(1200, 6);
  });

  it('shortens tones at fast playback', () => {
    expect(toneSeconds(4)).toBeCloseTo(0.1, 6);
    expect(toneSeconds(20)).toBeCloseTo(0.05, 6);
    expect(toneSeconds(1000)).toBeCloseTo(0.03, 6);
  });

  it('gives compares and writes a tone, markers none', () => {
    const state = initialSortState([10, 20, 30]);
    const compare = { ...event(EventType.Compare, 1), b: 2 };
    const set = event(EventType.Set, 0, 30);
    const count = event(EventType.CountSet, 3, 1);
    const marker = event(EventType.MarkSorted, 2);
    expect(toneFraction(compare, state, 10, 30)).toBeCloseTo(0.5, 6);
    expect(toneFraction(set, state, 10, 30)).toBeCloseTo(1, 6);
    expect(toneFraction(count, state, 10, 30)).toBeCloseTo(3 / (state.counts.length - 1), 6);
    expect(toneFraction(marker, state, 10, 30)).toBeNull();
    expect(toneFraction(compare, state, 5, 5)).toBeCloseTo(0.5, 6);
    expect(newestTone([compare, set, marker], state, 10, 30)).toBeCloseTo(1, 6);
    expect(newestTone([marker], state, 10, 30)).toBeNull();
  });

  it('sounds when stepping or playing forward, not when seeking', () => {
    expect(audibleAdvance(5, 6, false, 4, 1 / 60)).toBe(true);
    expect(audibleAdvance(5, 9, false, 4, 1 / 60)).toBe(false);
    expect(audibleAdvance(6, 5, true, 4, 1 / 60)).toBe(false);
    expect(audibleAdvance(5, 5, true, 4, 1 / 60)).toBe(false);
    expect(audibleAdvance(0, 12, true, 600, 1 / 60)).toBe(true);
    expect(audibleAdvance(0, 100, true, 600, 1 / 60)).toBe(false);
  });

  it('plays about 45 tones a second at 60 frames a second', () => {
    const throttle = new Throttle();
    let admitted = 0;
    for (let frame = 0; frame < 600; frame++) if (throttle.admit(frame / 60)) admitted++;
    expect(admitted).toBeGreaterThanOrEqual(420);
    expect(admitted).toBeLessThanOrEqual(460);
  });

  it('ends with a rising sweep over the sorted values', () => {
    const sorted = Array.from({ length: 100 }, (_, i) => i);
    const fractions = sweep(sorted, 0, 99);
    expect(fractions.length).toBe(SOUND.sweepTones);
    expect(fractions[0]).toBeCloseTo(0, 6);
    expect(fractions[fractions.length - 1]).toBeCloseTo(1, 6);
    expect([...fractions].sort((a, b) => a - b)).toEqual(fractions);
    expect(sweep([1, 2, 3], 1, 3).length).toBe(3);
  });
});
