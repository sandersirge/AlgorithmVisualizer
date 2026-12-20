// The side panels' widths, drag, fit and motion. Mirrors testPanelLayout in tests/gui_logic_test.cpp
// (the same inputs and results; the desktop defaults 330 and 420 are passed where it uses them).
import { describe, expect, it } from 'vitest';
import {
  COLLAPSED,
  DURATION,
  LIMITS,
  PanelState,
  Tween,
  clampWidth,
  drag,
  easeOut,
  escapeLeaves,
  fit,
  loadPanels,
  panelKey,
  room,
  savePanels,
  shownWidth,
} from './panel-layout';
import { Settings } from './settings';

const DESKTOP = { left: LIMITS.left.initial, right: LIMITS.right.initial };

describe('panel layout', () => {
  it('keeps the widths to their limits', () => {
    expect(clampWidth('left', 100)).toBe(240);
    expect(clampWidth('left', 900)).toBe(520);
    expect(clampWidth('left', 300)).toBe(300);
    expect(clampWidth('right', 100)).toBe(300);
    expect(clampWidth('right', 900)).toBe(640);
  });

  it('leaves the drawing area 40% of the window', () => {
    expect(room('left', 420, 1500)).toBe(480);
    expect(room('left', 420, 1000)).toBe(240);
    expect(room('left', 420, 3000)).toBe(520);
    expect(room('right', 330, 1500)).toBe(570);
  });

  it('resizes within the limits when the edge is dragged', () => {
    expect(drag('left', 400, 330, 420, 1500)).toEqual({ open: true, width: 400 });
    expect(drag('left', 600, 330, 420, 1500)).toEqual({ open: true, width: 480 });
    expect(drag('left', 200, 330, 420, 1500)).toEqual({ open: true, width: 240 });
  });

  it('snaps shut 80 px below the minimum and opens a strip pulled far enough', () => {
    expect(drag('left', 150, 330, 420, 1500)).toEqual({ open: false, width: 330 });
    expect(drag('left', COLLAPSED + 50, 330, 420, 1500).open).toBe(false);
    expect(drag('right', 210, 420, 330, 1500).open).toBe(false);
    expect(drag('right', 230, 420, 330, 1500)).toEqual({ open: true, width: 300 });
  });

  it('shrinks both panels together in a narrow window', () => {
    expect(fit(330, 420, 1500)).toBe(1);
    expect(fit(330, 420, 1000)).toBeCloseTo(0.8, 5);
    expect(fit(0, 0, 0)).toBe(1);
  });

  it('eases out', () => {
    expect(easeOut(0)).toBe(0);
    expect(easeOut(1)).toBe(1);
    expect(easeOut(2)).toBe(1);
    expect(easeOut(0.5)).toBe(0.875);
  });

  it('eases down to the strip in 180 ms, never past it', () => {
    const closing = new Tween(330);
    closing.retarget(COLLAPSED);
    let monotonic = true;
    let last = closing.value;
    let frames = 0;
    while (closing.step(1 / 60) && frames < 100) {
      monotonic &&= closing.value < last && closing.value >= COLLAPSED;
      last = closing.value;
      frames++;
    }
    expect(monotonic).toBe(true);
    expect(closing.value).toBe(COLLAPSED);
    expect(closing.moving).toBe(false);
    expect(frames + 1).toBe(11);
  });

  it('is 87.5% of the way at half time, and turns around without overshooting', () => {
    const half = new Tween(330);
    half.retarget(COLLAPSED);
    half.step(DURATION / 2);
    expect(half.value).toBeCloseTo(95.5, 3);
    half.retarget(330);
    let below = true;
    for (let i = 0; i < 30; i++) {
      half.step(1 / 144);
      below &&= half.value <= 330;
    }
    expect(below).toBe(true);
    expect(half.value).toBe(330);
  });

  it('does not move without time, lands on the target after a long frame, and jumps', () => {
    const still = new Tween(240);
    still.retarget(400);
    expect(still.step(0)).toBe(true);
    expect(still.value).toBe(240);
    expect(still.step(10)).toBe(false);
    expect(still.value).toBe(400);
    still.jump(500);
    expect(still.value).toBe(500);
    expect(still.moving).toBe(false);
  });

  it('reads the defaults without settings', () => {
    expect(loadPanels(Settings.parse(null, false), DESKTOP)).toEqual({
      leftWidth: 330,
      rightWidth: 420,
      leftOpen: true,
      rightOpen: true,
      reducedMotion: false,
    });
  });

  it('round-trips the layout settings', () => {
    const custom: PanelState = {
      leftWidth: 400,
      rightWidth: 500,
      leftOpen: false,
      rightOpen: true,
      reducedMotion: true,
    };
    const saved = Settings.parse(null, false);
    savePanels(custom, saved);
    expect(loadPanels(Settings.parse(saved.serialize(), false), DESKTOP)).toEqual(custom);
    expect(saved.get('layout.left_width')).toBe('400');
    expect(saved.get('layout.left_open')).toBe('false');
    expect(saved.get('app.reduced_motion')).toBe('true');
  });

  it('falls back on bad settings and reads on/off and 1/0', () => {
    const bad = loadPanels(
      Settings.parse(
        '{"layout.left_width": "abc", "layout.right_width": "9999", "layout.left_open": "maybe"}',
        false,
      ),
      DESKTOP,
    );
    expect([bad.leftWidth, bad.rightWidth, bad.leftOpen]).toEqual([330, 640, true]);
    const switches = loadPanels(
      Settings.parse('{"layout.left_open": "off", "layout.right_open": "0"}', false),
    );
    expect([switches.leftOpen, switches.rightOpen]).toEqual([false, false]);
  });
});

// Mirrors testFocus in tests/gui_logic_test.cpp
describe('focus mode', () => {
  const before: PanelState = {
    leftWidth: 400,
    rightWidth: 500,
    leftOpen: true,
    rightOpen: false,
    reducedMotion: false,
  };

  it('hides both panels and their strips, and the saved layout stays', () => {
    expect([shownWidth(before, 'left', true), shownWidth(before, 'right', true)]).toEqual([0, 0]);
    expect([shownWidth(before, 'left'), shownWidth(before, 'right')]).toEqual([400, COLLAPSED]);
    const saved = Settings.parse(null, false);
    savePanels(before, saved);
    expect(loadPanels(saved)).toEqual(before);
    expect(saved.get('layout.left_open')).toBe('true');
  });

  it('ends with [ or ], which show that panel', () => {
    const right = panelKey(before, true, 'right');
    expect(right).toEqual({ state: { ...before, rightOpen: true }, focus: false });
    const left = panelKey(right.state, true, 'left');
    expect(left).toEqual(right); // never hides one
    expect(panelKey(left.state, false, 'left').state.leftOpen).toBe(false);
  });

  it('ends with Escape after popups and edits had their turn', () => {
    expect(escapeLeaves(true, false, false)).toBe(true);
    expect(escapeLeaves(true, true, false)).toBe(false);
    expect(escapeLeaves(true, false, true)).toBe(false);
    expect(escapeLeaves(false, false, false)).toBe(false);
  });
});
