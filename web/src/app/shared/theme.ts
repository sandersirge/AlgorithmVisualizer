// Colours of the drawing area, the same as the desktop app's (inc/gui/theme.hpp)
export const THEME = {
  background: '#181a20',
  canvas: '#20232b',
  bar: '#6e82aa',
  barDimmed: '#3e465a',
  compare: '#f0c846',
  swap: '#eb5a50',
  write: '#f5963c',
  pivot: '#be6eeb',
  sorted: '#5abe78',
  aux: '#5a96a0',
  callHover: '#78a3ff',
  muted: '#969eb4',
  text: '#e1e4ee',

  cellOpen: '#3a3f4e',
  cellHeavy: '#966937',
  cellWall: '#0e0f13',
  frontier: '#3cafb9',
  visited: '#4669c8',
  frontierB: '#e69646',
  visitedB: '#af5f3c',
  scanned: '#7d87af',
  path: '#fad750',
  start: '#50d26e',
  goal: '#eb4b55',
  current: '#ffffff',
} as const;

/** Distinct colours for groups (components, SCCs, trees of a forest) */
export const GROUP_COLOURS = [
  '#e6739a',
  '#5ab4e6',
  '#9ad25a',
  '#e6b43c',
  '#a582e6',
  '#3cc8aa',
  '#e6823c',
  '#7891e6',
  '#c8c850',
  '#e65a5a',
  '#50a0a0',
  '#b46ec8',
];

/** a + (b - a) * t for colours given as #rrggbb */
export function mixColour(a: string, b: string, t: number): string {
  const pa = parseInt(a.slice(1), 16);
  const pb = parseInt(b.slice(1), 16);
  const channel = (shift: number): number => {
    const x = (pa >> shift) & 255;
    const y = (pb >> shift) & 255;
    return Math.round(x + (y - x) * Math.min(1, Math.max(0, t)));
  };
  return `rgb(${channel(16)}, ${channel(8)}, ${channel(0)})`;
}

/** #rrggbb with an alpha */
export function withAlpha(colour: string, alpha: number): string {
  const p = parseInt(colour.slice(1), 16);
  return `rgba(${(p >> 16) & 255}, ${(p >> 8) & 255}, ${p & 255}, ${alpha})`;
}

/** Ease for step animations */
export function easeInOut(t: number): number {
  const x = Math.min(1, Math.max(0, t));
  return x < 0.5 ? 2 * x * x : 1 - (-2 * x + 2) ** 2 / 2;
}

export function easeOut(t: number): number {
  const x = Math.min(1, Math.max(0, t));
  return 1 - (1 - x) ** 3;
}
