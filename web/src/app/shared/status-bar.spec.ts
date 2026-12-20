// The status bar's text and narrow-window rules: the same checks as testStatusBar in
// tests/gui_logic_test.cpp
import { describe, expect, it } from 'vitest';
import {
  HIDE_ORDER,
  ITEMS,
  NOTICE_SECONDS,
  StatusItem,
  fit,
  graphInput,
  gridInput,
  lookText,
  noticeAlpha,
  noticeIsError,
  noticePath,
  operationsInput,
  percent,
  pillText,
  restState,
  sizeText,
  speedText,
  stateLabel,
  statusInfo,
  stepText,
  valuesInput,
} from './status-bar';

describe('status bar', () => {
  it('names the states', () => {
    expect(stateLabel('playing')).toBe('Playing');
    expect(stateLabel('raceFinished')).toBe('Race finished');
    expect(stateLabel(restState(0))).toBe('Ready');
    expect(stateLabel(restState(1))).toBe('Paused');
    expect(pillText(statusInfo({ state: 'recording', frames: 42 }))).toBe(
      'Recording GIF · 42 frames',
    );
    expect(pillText(statusInfo({ state: 'recording', frames: 1 }))).toBe('Recording GIF · 1 frame');
    expect(pillText(statusInfo({ state: 'benchmark', progress: 0.406 }))).toBe('Benchmark 40%');
    expect(pillText(statusInfo({ state: 'quiz' }))).toBe('Quiz');
  });

  it('counts steps and percent', () => {
    expect(percent(40, 120)).toBe(33);
    expect(percent(0, 0)).toBe(0);
    expect(percent(130, 120)).toBe(100);
    expect(stepText(statusInfo({ step: 40, total: 120 }))).toBe('Step 40 / 120 · 33%');
    expect(stepText(statusInfo({ step: 40, total: 120, totalKnown: false }))).toBe(
      'Step 40 / 120+',
    );
    expect(stepText(statusInfo({ step: 5, total: 10, operations: true }))).toBe('Op 5 / 10 · 50%');
    expect(stepText(statusInfo({ steps: false }))).toBe('');
    expect(speedText(0.5)).toBe('0.5 steps/s');
    expect(speedText(20)).toBe('20 steps/s');
    expect(speedText(1200, true)).toBe('1200 ops/s');
    expect(speedText(0)).toBe('');
  });

  it('summarises the input and the look', () => {
    expect(valuesInput(30)).toBe('30 values');
    expect(valuesInput(1)).toBe('1 value');
    expect(gridInput(41, 37)).toBe('Grid 41×37');
    expect(graphInput(12, 1)).toBe('12 nodes, 1 edge');
    expect(operationsInput(14)).toBe('14 operations');
    expect(lookText('dark', 'colour-blind')).toBe('Dark · colour-blind');
    expect(sizeText(1.25, 100)).toBe('UI 125% · text 100%');
  });

  it('hides the lowest priority items first on narrow windows', () => {
    const widths = Object.fromEntries(ITEMS.map((i) => [i, 100])) as Record<StatusItem, number>;
    const all = fit(widths, 10_000, 10);
    expect(ITEMS.every((i) => all[i])).toBe(true);
    // 9 items of 100 and 8 gaps of 10 = 980: 975 drops one (size), 860 two (size, look)
    const one = fit(widths, 975, 10);
    expect(one.size).toBe(false);
    expect(one.look).toBe(true);
    const two = fit(widths, 860, 10);
    expect(two.size || two.look).toBe(false);
    expect(two.tab).toBe(true);
    // Too narrow for anything: the state pill stays
    const none = fit(widths, 50, 10);
    expect(ITEMS.filter((i) => none[i])).toEqual(['state']);
    // Items with nothing to show take no room
    const sparse = fit({ state: 100, notice: 0, step: 100 }, 210, 10);
    expect(sparse.step).toBe(true);
    expect(sparse.notice).toBe(false);
    expect(HIDE_ORDER).toEqual([
      'size',
      'look',
      'tab',
      'input',
      'speed',
      'notice',
      'algorithm',
      'step',
    ]);
  });

  it('fades notices out after six seconds', () => {
    expect(noticeAlpha(0)).toBe(1);
    expect(noticeAlpha(4.9)).toBe(1);
    expect(noticeAlpha(5.5)).toBeCloseTo(0.5, 5);
    expect(noticeAlpha(NOTICE_SECONDS)).toBe(0);
    expect(noticeAlpha(60)).toBe(0);
    expect(noticeIsError('Could not write C:\\x.gif')).toBe(true);
    expect(noticeIsError('Saved the scenario')).toBe(false);
    expect(noticePath('Saved the scenario to C:\\Users\\me\\algoviz-grid.json')).toBe(
      'C:\\Users\\me\\algoviz-grid.json',
    );
    expect(
      noticePath(
        'Saved 3 frames (1 KB) to /home/me/a.gif (the drawing area changed size, so it stopped)',
      ),
    ).toBe('/home/me/a.gif');
    expect(noticePath('Copied the code (40 characters)')).toBe('');
    expect(noticePath('Saved the step log (12 steps).')).toBe('');
  });
});
