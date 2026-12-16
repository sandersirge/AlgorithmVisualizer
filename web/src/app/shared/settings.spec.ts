// Saved settings and the address options. Mirrors the parts of tests/gui_logic_test.cpp that check
// the desktop settings file: values that do not parse fall back, numbers are clamped.
import { describe, expect, it } from 'vitest';
import { Settings, urlOptions } from './settings';

describe('Settings', () => {
  it('reads what it wrote', () => {
    const a = Settings.parse(null, false);
    a.set('sort.algorithm', 'quick');
    a.set('sort.size', 40);
    a.set('grid.diagonal', false);
    a.set('race.speed', 2.5);
    const b = Settings.parse(a.serialize());
    expect(b.getString('sort.algorithm', 'merge')).toBe('quick');
    expect(b.getInt('sort.size', 30, 2, 300)).toBe(40);
    expect(b.getBool('grid.diagonal', true)).toBe(false);
    expect(b.getDouble('race.speed', 12, 0.5, 100)).toBe(2.5);
  });

  it('falls back on missing or broken values and clamps numbers', () => {
    const s = Settings.parse('{"a": "x", "b": "5000", "c": "maybe", "d": 7}');
    expect(s.getInt('a', 3, 0, 10)).toBe(3);
    expect(s.getInt('b', 3, 0, 10)).toBe(10);
    expect(s.getBool('c', true)).toBe(true);
    expect(s.get('d')).toBeUndefined(); // only strings are kept
    expect(s.getInt('missing', 9, 0, 10)).toBe(9);
    expect(Settings.parse('not json').serialize()).toBe('{}');
  });
});

describe('urlOptions', () => {
  it('reads the options after the route', () => {
    const o = urlOptions('#/grid?algorithm=astar&preset=2&grid.columns=60&no-settings');
    expect(o.get('algorithm')).toBe('astar');
    expect(o.get('preset')).toBe('2');
    expect(o.get('grid.columns')).toBe('60');
    expect(o.has('no-settings')).toBe(true);
    expect([...urlOptions('#/sorting')]).toEqual([]);
  });
});
