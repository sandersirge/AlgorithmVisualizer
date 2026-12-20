// The side panels' folding sections. Mirrors testSections in tests/gui_logic_test.cpp (the same
// inputs and results).
import { describe, expect, it } from 'vitest';
import { DURATION } from './panel-layout';
import {
  Fold,
  SectionStore,
  isSectionOption,
  sectionKey,
  setSectionOption,
  slug,
} from './sections';
import { Settings } from './settings';

describe('sections', () => {
  it('makes ids and settings keys', () => {
    expect(slug('Current step')).toBe('current_step');
    expect(slug('Call stack')).toBe('call_stack');
    expect(slug('Measured: Bubble sort')).toBe('measured_bubble_sort');
    expect(slug('  Keys ')).toBe('keys');
    expect(sectionKey('sort', 'current_step')).toBe('section.sort.current_step');
  });

  it('starts open, toggles one at a time, collapses and expands all', () => {
    const store = new SectionStore();
    expect(store.open('section.sort.keys')).toBe(true);
    expect(store.open('section.graph.colours')).toBe(true);
    store.toggle('section.sort.keys');
    expect(store.open('section.sort.keys')).toBe(false);
    expect(store.open('section.grid.keys')).toBe(true);
    const panel = ['section.sort.algorithm', 'section.sort.input', 'section.sort.keys'];
    expect(store.anyOpen(panel)).toBe(true);
    store.setAll(panel, false);
    expect(store.anyOpen(panel)).toBe(false);
    store.setAll(panel, true);
    expect(store.anyOpen(panel)).toBe(true);
    expect(store.open('section.sort.keys')).toBe(true);
  });

  it('folds Complexity until it is opened; a saved state wins', () => {
    const key = 'section.graph.complexity';
    const store = new SectionStore();
    expect(store.open(key)).toBe(false);
    store.toggle(key);
    expect(store.open(key)).toBe(true);
    const saved = Settings.parse(null, false);
    store.save(saved);
    expect(new SectionStore(Settings.parse(saved.serialize(), false)).open(key)).toBe(true);
    expect(new SectionStore(Settings.parse(JSON.stringify({ [key]: 'closed' }))).open(key)).toBe(
      false,
    );
  });

  it('round trips through the settings', () => {
    const store = new SectionStore();
    store.set('section.sort.keys', false);
    store.set('section.grid.maze', true);
    const saved = Settings.parse(null, false);
    store.save(saved);
    expect(saved.get('section.sort.keys')).toBe('closed');
    expect(saved.get('section.grid.maze')).toBe('open');
    const loaded = new SectionStore(Settings.parse(saved.serialize(), false));
    expect(loaded.open('section.sort.keys')).toBe(false);
    expect(loaded.open('section.grid.maze')).toBe(true);
    expect(loaded.open('section.sort.input')).toBe(true);
    const bad = new SectionStore(
      Settings.parse(JSON.stringify({ 'section.sort.keys': 'maybe', 'section.sort.view': 'off' })),
    );
    expect(bad.open('section.sort.keys')).toBe(true);
    expect(bad.open('section.sort.view')).toBe(false);
  });

  it('reads the options and refuses bad ones', () => {
    const store = new SectionStore();
    expect(setSectionOption(store, 'section.sort.keys', 'closed')).toBe(true);
    expect(store.open('section.sort.keys')).toBe(false);
    expect(setSectionOption(store, 'section.sort.keys', 'open')).toBe(true);
    expect(store.open('section.sort.keys')).toBe(true);
    expect(setSectionOption(store, 'section.sort.keys', 'shut')).toBe(false);
    expect(setSectionOption(store, 'section.sort', 'closed')).toBe(false);
    expect(setSectionOption(store, 'section..keys', 'closed')).toBe(false);
    expect(isSectionOption('section.grid.maze')).toBe(true);
    expect(isSectionOption('layout.left_open')).toBe(false);
  });

  it('folds with ease-out in 180 ms, reaching its target without overshoot', () => {
    const fold = new Fold(false);
    expect(fold.progress).toBe(0);
    expect(fold.step(false, 1 / 60, false)).toBe(0);
    let rising = true;
    let last = 0;
    let frames = 0;
    while (frames < 100) {
      const p = fold.step(true, 1 / 60, false);
      frames++;
      rising = rising && p > last && p <= 1;
      last = p;
      if (!fold.moving) break;
    }
    expect(rising).toBe(true);
    expect(fold.progress).toBe(1);
    expect(frames).toBe(11);

    const half = new Fold(true);
    half.step(false, DURATION / 2, false);
    expect(half.progress).toBeCloseTo(0.125, 4);
    let above = true;
    for (let i = 0; i < 30; i++) above = above && half.step(true, 1 / 144, false) <= 1;
    expect(above).toBe(true);
    expect(half.progress).toBe(1);

    const reduced = new Fold(true);
    expect(reduced.step(false, 0, true)).toBe(0);
    expect(reduced.moving).toBe(false);
    expect(reduced.step(true, 0, true)).toBe(1);
  });
});
