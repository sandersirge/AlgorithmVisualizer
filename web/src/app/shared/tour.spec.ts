// The tour: its steps on every tab, the keys, when it starts by itself and where its card goes. Mirrors
// testTour in tests/gui_logic_test.cpp (the same table and hash).
import { describe, expect, it } from 'vitest';
import {
  TourLaunch,
  TourRect,
  parseTourOption,
  placeTourCard,
  tourKeyMove,
  tourListingHash,
  tourMoved,
  tourStarts,
  tourSteps,
} from './tour';

describe('tour', () => {
  it('has the texts of the desktop app', () => {
    expect(tourListingHash().toString(16)).toBe('efc55a17');
  });

  it("has five steps, with the tab's own tools when it has them", () => {
    const ids = (tab: string, toolbar: boolean): string =>
      tourSteps(tab, toolbar)
        .map((s) => (s.tab ? `${s.id}/${s.tab}` : s.id))
        .join(' ');
    expect(ids('sort', false)).toBe('choose play explain edit find');
    expect(ids('structures', false)).toBe('choose play explain edit find');
    expect(ids('grid', true)).toBe('choose play explain edit/grid find');
    expect(ids('grid', false)).toBe('choose play explain edit find');
    expect(ids('graph', true)).toBe('choose play explain edit/graph find');
    expect(tourSteps('sort', false)[0].parts).toEqual(['tabs', 'controls']);
  });

  it('moves with the keys', () => {
    expect(['Enter', 'ArrowRight', 'ArrowLeft', 'Escape', ' ', 'z', ''].map(tourKeyMove)).toEqual([
      'next',
      'next',
      'back',
      'skip',
      'none',
      'none',
      'none',
    ]);
    expect(tourMoved(0, 'next', 5)).toBe(1);
    expect(tourMoved(4, 'next', 5)).toBeNull();
    expect(tourMoved(3, 'back', 5)).toBe(2);
    expect(tourMoved(0, 'back', 5)).toBe(0);
    expect(tourMoved(2, 'skip', 5)).toBeNull();
    expect(tourMoved(2, 'none', 5)).toBe(2);
  });

  it('starts by itself only on the very first visit', () => {
    const starts = (change: Partial<TourLaunch> = {}): boolean =>
      tourStarts({
        keeps: true,
        saved: false,
        done: null,
        automated: false,
        content: false,
        ...change,
      });
    expect(starts()).toBe(true);
    expect(starts({ saved: true })).toBe(false); // settings of an earlier version
    // Not again once ended, again when the page was closed before its end
    expect(starts({ done: true })).toBe(false);
    expect(starts({ saved: true, done: true })).toBe(false);
    expect(starts({ saved: true, done: false })).toBe(true);
    // Never without settings, in automated runs or over opened content
    for (const never of [{ keeps: false }, { automated: true }, { content: true }]) {
      expect(starts(never)).toBe(false);
      expect(starts({ ...never, done: false })).toBe(false);
    }
  });

  it('reads the option on, off and a step', () => {
    expect(['on', 'off', '1', '5'].map((v) => parseTourOption(v, 5))).toEqual([0, -1, 0, 4]);
    for (const bad of ['', '0', '6', '-1', '2x', 'yes', '99999999999999999999'])
      expect(parseTourOption(bad, 5), bad).toBeNull();
  });

  it('puts the card beside its target', () => {
    const rect = (x: number, y: number, width: number, height: number): TourRect => ({
      x,
      y,
      width,
      height,
    });
    const put = (targets: TourRect[], window = rect(0, 0, 1000, 700)): [number, number] => {
      const r = placeTourCard(targets, { width: 300, height: 150 }, window, 10);
      expect([r.width, r.height]).toEqual([300, 150]);
      return [r.x, r.y];
    };
    expect(put([])).toEqual([350, 275]); // the middle
    expect(put([rect(200, 0, 600, 40)])).toEqual([350, 50]); // below a bar at the top
    expect(put([rect(200, 600, 600, 100)])).toEqual([350, 440]); // above one at the bottom
    expect(put([rect(0, 40, 250, 600)])).toEqual([260, 40]); // right of a left panel
    expect(put([rect(700, 0, 300, 700)])).toEqual([390, 10]); // left of a right panel
    expect(put([rect(960, 0, 40, 30)])).toEqual([690, 40]); // kept inside the window
    // Beside the last target, not over another one
    expect(put([rect(300, 100, 400, 60), rect(300, 300, 400, 60)])).toEqual([350, 370]);
    expect(put([rect(300, 400, 400, 60), rect(300, 300, 400, 60)])).toEqual([350, 140]);
    // No room beside it: at the edge with more room
    const phone = rect(0, 0, 320, 600);
    expect(put([rect(5, 90, 310, 505)], phone)).toEqual([10, 10]);
    expect(put([rect(5, 50, 310, 500)], phone)).toEqual([10, 440]);
    expect(put([], rect(0, 0, 200, 100))).toEqual([10, 10]); // smaller than the card
  });
});
