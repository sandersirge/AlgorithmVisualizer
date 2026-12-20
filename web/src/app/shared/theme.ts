import { signal } from '@angular/core';
import { Settings, urlOptions } from './settings';

/**
 * Colours of the drawing area and the panels, as the desktop app's (inc/gui/theme.hpp, src/gui/theme.cpp):
 * one table per look (dark, light) and palette (standard, colour-blind safe), switched at run time
 * (settings app.theme and app.palette). THEME is the active table; renderers read it on every frame.
 */
export interface Colours {
  // The drawing area: background, canvas, labels on it, the overlay colour (white on dark, near black
  // on light) and the boxes behind labels
  background: string;
  canvas: string;
  text: string;
  muted: string;
  ink: string;
  captionBg: string;
  // Sorting
  bar: string;
  barDimmed: string;
  compare: string;
  swap: string;
  write: string;
  pivot: string;
  sorted: string;
  aux: string;
  callHover: string;
  // Grid and graph
  cellOpen: string;
  cellHeavy: string;
  cellWall: string;
  frontier: string;
  visited: string;
  frontierB: string;
  visitedB: string;
  scanned: string;
  path: string;
  start: string;
  goal: string;
  current: string;
  node: string;
  edge: string;
  rejected: string;
  edgeText: string;
  residual: string;
  // Data structures
  redNode: string;
  blackNode: string;
  emptySlot: string;
  // Races
  lane: string;
  laneDone: string;
  gold: string;
  // Panels
  panel: string;
  panel2: string;
  frame: string;
  frameHover: string;
  button: string;
  header: string;
  border: string;
  popup: string;
  uiText: string;
  uiMuted: string;
  paragraph: string;
  accent: string;
  accentDim: string;
  tabSelected: string;
  warning: string;
  danger: string;
  success: string;
  codeText: string;
  lineNumber: string;
  shell: string;
  /** The raised card surface of panel sections */
  card: string;
  /** Control edges that reach 3:1 against the panels */
  borderStrong: string;
  /** The second accent: section titles, the status bar's pill */
  accent2: string;
  /** The edge of the drawing area's soft vignette */
  canvasEdge: string;
  statusBar: string;
  /** Components, sets and trees of a forest */
  groups: string[];
  /** The benchmark's curves */
  series: string[];
}

/**
 * Design tokens: the same names and values as the desktop app's (theme::tokens in inc/gui/theme.hpp)
 * and the custom properties at the top of styles.scss (--space-1, ...). Sizes are CSS pixels (font sizes
 * at text size 100%), durations milliseconds, ease-out-* the control points of the one ease-out curve.
 */
export const TOKENS: readonly (readonly [string, number])[] = [
  ['space-1', 4],
  ['space-2', 8],
  ['space-3', 12],
  ['space-4', 16],
  ['space-5', 24],
  ['radius-chip', 4],
  ['radius-control', 6],
  ['radius-card', 8],
  ['border-width', 1],
  ['focus-ring', 2],
  ['font-caption', 12],
  ['font-body', 14],
  ['font-section', 11],
  ['font-title', 18],
  ['font-stage', 18],
  ['font-mono', 13],
  ['control-height', 30],
  ['check-size', 18],
  ['motion-fast', 120],
  ['motion-base', 180],
  ['motion-slow', 240],
  ['ease-out-x1', 0.33],
  ['ease-out-y1', 1],
  ['ease-out-x2', 0.68],
  ['ease-out-y2', 1],
];

/** A token's value by name (see TOKENS) */
export function token(name: string): number {
  const entry = TOKENS.find(([n]) => n === name);
  if (!entry) throw new Error(`no token ${name}`);
  return entry[1];
}

/** The ease-out curve at t (0..1, clamped): cubic-bezier(0.33, 1, 0.68, 1), as the desktop's */
export function tokenEaseOut(t: number): number {
  const x = Math.min(1, Math.max(0, t));
  if (x === 0 || x === 1) return x;
  const [x1, y1, x2, y2] = ['ease-out-x1', 'ease-out-y1', 'ease-out-x2', 'ease-out-y2'].map(token);
  const bezier = (a: number, b: number, u: number) =>
    3 * (1 - u) ** 2 * u * a + 3 * (1 - u) * u * u * b + u ** 3;
  // The curve parameter whose x is t, by bisection
  let lo = 0;
  let hi = 1;
  for (let i = 0; i < 40; i++) {
    const mid = (lo + hi) / 2;
    if (bezier(x1, x2, mid) < x) lo = mid;
    else hi = mid;
  }
  return bezier(y1, y2, (lo + hi) / 2);
}

/**
 * Reduced motion (the View setting app.reduced_motion): styles.scss then ends every fade and slide at
 * once, as it does for the system's prefers-reduced-motion
 */
export function setReducedMotion(on: boolean): void {
  if (typeof document === 'undefined') return;
  document.documentElement.dataset['reducedMotion'] = String(on);
}

export type Look = 'dark' | 'light';
export type Palette = 'standard' | 'colour-blind';
export type Pattern =
  'none' | 'dots' | 'hatch' | 'backHatch' | 'cross' | 'horizontal' | 'vertical' | 'grid';
export type Stroke = 'solid' | 'dashed' | 'dotted';
export const TEXT_SIZES = [100, 125, 150] as const;

// The standard palettes, as the desktop app's (src/gui/theme.cpp; theme.spec.ts compares the tables).
// Dark is deep indigo and slate, light a warm neutral; both have a tinted panel, a raised card surface,
// a periwinkle (dark) or indigo (light) accent with a teal second accent, and mark colours that keep
// their hues. Text pairs reach WCAG AA (4.5:1) and control edges 3:1; theme.spec.ts checks them.
const DARK: Colours = {
  background: '#11131e',
  canvas: '#191c2b',
  text: '#e4e7f4',
  muted: '#9aa2c0',
  ink: '#ffffff',
  captionBg: '#0d0f18',
  bar: '#6f84b6',
  barDimmed: '#3b4262',
  compare: '#f0c846',
  swap: '#eb5a50',
  write: '#f5963c',
  pivot: '#be6eeb',
  sorted: '#5abe78',
  aux: '#5a96a0',
  callHover: '#8ea9ff',
  cellOpen: '#343a54',
  cellHeavy: '#966937',
  cellWall: '#0a0b12',
  frontier: '#3cafb9',
  visited: '#4669c8',
  frontierB: '#e69646',
  visitedB: '#af5f3c',
  scanned: '#7d87af',
  path: '#fad750',
  start: '#50d26e',
  goal: '#eb4b55',
  current: '#ffffff',
  node: '#434a6b',
  edge: '#6c718c',
  rejected: '#783e42',
  edgeText: '#d9ddee',
  residual: '#bec8e1',
  redNode: '#c83e3e',
  blackNode: '#222639',
  emptySlot: '#272c42',
  lane: '#1f2336',
  laneDone: '#1f3030',
  gold: '#f6c850',
  panel: '#161927',
  panel2: '#1f2336',
  frame: '#252a40',
  frameHover: '#2f3552',
  button: '#2b314c',
  header: '#353f6b',
  border: '#323a58',
  popup: '#1e2235',
  uiText: '#e8eaf6',
  uiMuted: '#a0a8c8',
  paragraph: '#c9cee6',
  accent: '#8ea9ff',
  accentDim: '#3d4c8c',
  tabSelected: '#44549a',
  warning: '#f5b861',
  danger: '#a3343f',
  success: '#6fd394',
  codeText: '#ced3ea',
  lineNumber: '#939bbb',
  shell: '#0e1019',
  card: '#1c2032',
  borderStrong: '#646f9c',
  accent2: '#5fd4c4',
  canvasEdge: '#131523',
  statusBar: '#0e1019',
  groups: [
    '#5abe78',
    '#e69646',
    '#788ceb',
    '#dc5a8c',
    '#46b9c3',
    '#c8be50',
    '#aa6edc',
    '#96c85a',
    '#eb6e5a',
    '#6eaaaa',
  ],
  series: [
    '#eb6e5a',
    '#f0c846',
    '#5abe78',
    '#46b9c3',
    '#788ceb',
    '#c878e6',
    '#e69646',
    '#96c85a',
    '#dc5a8c',
    '#6eaaaa',
  ],
};
const LIGHT: Colours = {
  background: '#ede9e1',
  canvas: '#fdfcf9',
  text: '#211f1b',
  muted: '#5c574e',
  ink: '#14161c',
  captionBg: '#ffffff',
  bar: '#96a2be',
  barDimmed: '#dcd7cc',
  compare: '#e2b014',
  swap: '#de483e',
  write: '#ec8020',
  pivot: '#a050d7',
  sorted: '#2ea05a',
  aux: '#5a9aa4',
  callHover: '#3451c6',
  cellOpen: '#e6e1d6',
  cellHeavy: '#c4965f',
  cellWall: '#3d3a35',
  frontier: '#28aab4',
  visited: '#5073d7',
  frontierB: '#eb963c',
  visitedB: '#be6941',
  scanned: '#969ec0',
  path: '#f0be14',
  start: '#28af55',
  goal: '#dc3746',
  current: '#14161c',
  node: '#d6d0c3',
  edge: '#9c9a9f',
  rejected: '#c88c91',
  edgeText: '#2c2925',
  residual: '#6e7896',
  redNode: '#d74646',
  blackNode: '#35322d',
  emptySlot: '#f1ede5',
  lane: '#ece7de',
  laneDone: '#def0e4',
  gold: '#b98a00',
  panel: '#f8f6f1',
  panel2: '#eeeae2',
  frame: '#ebe6dc',
  frameHover: '#e0d9cc',
  button: '#e6e0d4',
  header: '#d8dcf3',
  border: '#d9d2c4',
  popup: '#ffffff',
  uiText: '#1d1b18',
  uiMuted: '#5c574f',
  paragraph: '#3a3631',
  accent: '#3451c6',
  accentDim: '#ccd4f4',
  tabSelected: '#ccd4f4',
  warning: '#985600',
  danger: '#f2c3c0',
  success: '#1d7a3a',
  codeText: '#2a2723',
  lineNumber: '#645e55',
  shell: '#faf8f4',
  card: '#fffefb',
  borderStrong: '#8d8576',
  accent2: '#0f7066',
  canvasEdge: '#f2eee6',
  statusBar: '#f4f1ea',
  groups: [
    '#2ea05a',
    '#e6823c',
    '#5a6ee6',
    '#d2467d',
    '#28a5b4',
    '#b4aa32',
    '#965ad2',
    '#78b43c',
    '#e65a46',
    '#4b9696',
  ],
  series: [
    '#dc5a46',
    '#c89b00',
    '#2ea05a',
    '#1e9baa',
    '#5a6ee6',
    '#aa50d2',
    '#e6823c',
    '#6ea032',
    '#d2467d',
    '#4b9696',
  ],
};

/**
 * The colour-blind palette: Okabe-Ito marks, the same in both looks. Marks shown together stay at least
 * 10 CIEDE2000 apart under simulated protanopia, deuteranopia and tritanopia (tested). Marks that never
 * meet share colours (write and the goal side's frontier, compare and path, ...) and their pattern.
 */
function colourBlind(c: Colours, dark: boolean): Colours {
  const groups = [
    '#e69f00',
    '#56b4e9',
    '#009e73',
    '#f0e442',
    '#0072b2',
    '#d55e00',
    '#cc79a7',
    '#999999',
    '#44aa99',
    '#882255',
  ];
  return {
    ...c,
    compare: '#f0e442',
    swap: '#d55e00',
    write: '#e69f00',
    pivot: '#aa4499',
    sorted: '#009e73',
    aux: '#7f93a8',
    frontier: '#56b4e9',
    visited: '#0072b2',
    frontierB: '#e69f00',
    visitedB: '#8a4a12',
    scanned: '#cc79a7',
    path: '#f0e442',
    start: '#009e73',
    goal: '#d55e00',
    rejected: '#994455',
    redNode: '#d55e00',
    // A neutral grey on dark: the blue-grey bar is close to the pivot for protanopes
    bar: dark ? '#8c8c96' : c.bar,
    groups,
    series: [...groups],
  };
}

const TABLES: Record<Look, Record<Palette, Colours>> = {
  dark: { standard: DARK, 'colour-blind': colourBlind(DARK, true) },
  light: { standard: LIGHT, 'colour-blind': colourBlind(LIGHT, false) },
};

/** The table of a look and palette */
export function table(look: Look, palette: Palette): Colours {
  return TABLES[look][palette];
}

/** The active table (changed in place, so modules can keep a reference) */
export const THEME: Colours = { ...DARK, groups: [...DARK.groups], series: [...DARK.series] };
/** Distinct colours for groups (components, SCCs, trees of a forest): the active table's */
export const GROUP_COLOURS: string[] = THEME.groups;

/** What the View settings say now */
export interface View {
  look: Look;
  palette: Palette;
  patterns: boolean;
  textSize: number;
}
const DEFAULT_VIEW: View = { look: 'dark', palette: 'standard', patterns: false, textSize: 100 };
let view: View = { ...DEFAULT_VIEW };
/** Changes with every theme change: read it in templates and computed() to follow the theme */
export const themeVersion = signal(0);
const listeners = new Set<() => void>();

export function currentView(): View {
  return { ...view };
}
export function patternsOn(): boolean {
  return view.patterns;
}
/** Text size as a factor (1, 1.25, 1.5) for canvas labels */
export function textScale(): number {
  return view.textSize / 100;
}
/** A canvas font: `font(12)` = "12px system-ui" at the text size, `font(13, '600')` for a weight */
export function font(size: number, weight = ''): string {
  return `${weight ? weight + ' ' : ''}${Math.round(size * textScale() * 10) / 10}px system-ui`;
}

/** Calls `fn` after every theme change; returns the unsubscribe function */
export function onThemeChange(fn: () => void): () => void {
  listeners.add(fn);
  return () => listeners.delete(fn);
}

/** Makes a view active: the table, the page's CSS variables and the listeners */
export function setView(next: Partial<View>): void {
  view = { ...view, ...next };
  view.textSize = TEXT_SIZES.reduce((a, b) =>
    Math.abs(b - view.textSize) < Math.abs(a - view.textSize) ? b : a,
  );
  const t = table(view.look, view.palette);
  patternCache.clear();
  // In place: modules keep references to THEME and GROUP_COLOURS
  Object.assign(THEME, t, { groups: GROUP_COLOURS, series: [...t.series] });
  GROUP_COLOURS.splice(0, GROUP_COLOURS.length, ...t.groups);
  applyCss();
  themeVersion.update((v) => v + 1);
  for (const fn of listeners) fn();
}

/** The CSS custom properties of the active table (styles.scss uses them) */
export function cssVariables(): Record<string, string> {
  const t = THEME;
  // Readable on panel and panel2: against whichever of them it shows less on
  const onPanels = (c: string) =>
    readable(c, contrast(c, t.panel) < contrast(c, t.panel2) ? t.panel : t.panel2);
  return {
    '--bg': t.background,
    '--panel': t.panel,
    '--panel-2': t.panel2,
    '--canvas': t.canvas,
    '--border': t.border,
    '--text': t.uiText,
    '--muted': t.uiMuted,
    '--paragraph': t.paragraph,
    '--accent': t.accent,
    '--accent-dim': t.accentDim,
    '--tab-selected': t.tabSelected,
    '--frame': t.frame,
    '--button': t.button,
    '--button-hover': t.frameHover,
    '--popup': t.popup,
    '--shell': t.shell,
    '--card': t.card,
    '--border-strong': t.borderStrong,
    '--accent-2': t.accent2,
    '--canvas-edge': t.canvasEdge,
    '--status-bar': t.statusBar,
    '--swap-on-status': readable(t.swap, t.statusBar),
    '--warning': t.warning,
    '--danger': t.danger,
    '--success': t.success,
    '--code-text': t.codeText,
    '--line-number': t.lineNumber,
    '--strong': textOn(t.panel),
    '--on-accent': textOn(t.accent),
    '--gold': onPanels(t.gold),
    '--bar': t.bar,
    '--bar-dimmed': t.barDimmed,
    '--compare': t.compare,
    '--swap': t.swap,
    '--write': t.write,
    '--pivot': t.pivot,
    '--sorted': t.sorted,
    '--frontier': t.frontier,
    '--visited': t.visited,
    '--frontier-b': t.frontierB,
    '--visited-b': t.visitedB,
    '--scanned': t.scanned,
    '--path': t.path,
    '--start': t.start,
    '--goal': t.goal,
    '--rejected': t.rejected,
    '--cell-heavy': t.cellHeavy,
    '--residual': t.residual,
    '--red-node': t.redNode,
    '--black-node': t.blackNode,
    // Mark colours as text on the panels (code, captions and lists sit on both)
    '--compare-text': onPanels(t.compare),
    '--write-text': onPanels(t.write),
    '--sorted-text': onPanels(t.sorted),
    '--pivot-text': onPanels(t.pivot),
    '--frontier-text': onPanels(t.frontier),
    '--swap-text': onPanels(t.swap),
    '--text-scale': String(textScale()),
  };
}

function applyCss(): void {
  if (typeof document === 'undefined') return;
  const root = document.documentElement;
  for (const [name, value] of Object.entries(cssVariables())) root.style.setProperty(name, value);
  root.style.colorScheme = view.look;
  root.dataset['theme'] = view.look;
  root.dataset['patterns'] = String(view.patterns);
}

// Settings ----------------------------------------------------------------------------------------

/** The view kept in settings (app.theme, app.palette, app.patterns, app.text_size); bad values give
 * the defaults. Without app.theme the look follows the system (prefers-color-scheme). */
export function viewFromSettings(settings: Settings, systemLight = false): View {
  const look = settings.get('app.theme');
  const palette = settings.get('app.palette');
  const size = settings.getInt('app.text_size', 100, 0, 1000);
  return {
    look: look === 'dark' || look === 'light' ? look : systemLight ? 'light' : 'dark',
    palette: palette === 'colour-blind' ? 'colour-blind' : 'standard',
    patterns: settings.getBool('app.patterns', false),
    textSize: (TEXT_SIZES as readonly number[]).includes(size) ? size : 100,
  };
}

export function viewToSettings(v: View, settings: Settings): void {
  settings.set('app.theme', v.look);
  settings.set('app.palette', v.palette);
  settings.set('app.patterns', v.patterns);
  settings.set('app.text_size', v.textSize);
}

/** At start: the saved view, overridden by the address (?app.theme=light), as the other settings */
export function startTheme(): void {
  const settings = Settings.parse(Settings.shared.serialize(), false);
  for (const [name, value] of urlOptions()) if (name.startsWith('app.')) settings.set(name, value);
  const systemLight =
    typeof matchMedia !== 'undefined' && matchMedia('(prefers-color-scheme: light)').matches;
  setView(viewFromSettings(settings, systemLight));
  setReducedMotion(settings.getBool('app.reduced_motion', false));
}

/** A change from the View controls: applied and saved */
export function changeView(next: Partial<View>): void {
  setView(next);
  viewToSettings(view, Settings.shared);
}

// Colour arithmetic -------------------------------------------------------------------------------

type Rgb = [number, number, number];

/** #rrggbb (or #rgb, rgb(...), rgba(...)) as 0..255 channels */
export function rgbOf(colour: string): Rgb {
  if (colour.startsWith('#')) {
    let h = colour.slice(1);
    if (h.length === 3) h = [...h].map((c) => c + c).join('');
    const p = parseInt(h.slice(0, 6), 16);
    return [(p >> 16) & 255, (p >> 8) & 255, p & 255];
  }
  const m = colour.match(/[\d.]+/g) ?? ['0', '0', '0'];
  return [Number(m[0]), Number(m[1]), Number(m[2])];
}

export function hexOf([r, g, b]: Rgb): string {
  const h = (x: number) =>
    Math.round(Math.min(255, Math.max(0, x)))
      .toString(16)
      .padStart(2, '0');
  return `#${h(r)}${h(g)}${h(b)}`;
}

function same(a: string, b: string): boolean {
  const x = rgbOf(a);
  const y = rgbOf(b);
  return x[0] === y[0] && x[1] === y[1] && x[2] === y[2];
}

/** sRGB channel (0..255) to linear light */
function linear(channel: number): number {
  const c = channel / 255;
  return c <= 0.04045 ? c / 12.92 : ((c + 0.055) / 1.055) ** 2.4;
}

function encoded(value: number): number {
  const c = Math.min(1, Math.max(0, value));
  return Math.round((c <= 0.0031308 ? c * 12.92 : 1.055 * c ** (1 / 2.4) - 0.055) * 255);
}

/** WCAG relative luminance (0..1) */
export function luminance(colour: string): number {
  const [r, g, b] = rgbOf(colour);
  return 0.2126 * linear(r) + 0.7152 * linear(g) + 0.0722 * linear(b);
}

/** WCAG contrast ratio (1..21) */
export function contrast(a: string, b: string): number {
  const la = luminance(a);
  const lb = luminance(b);
  return (Math.max(la, lb) + 0.05) / (Math.min(la, lb) + 0.05);
}

/**
 * The colour moved towards black or white just far enough to reach `ratio` against the background
 * (unchanged when it does already): mark colours used as text
 */
export function readable(text: string, background: string, ratio = 4.5): string {
  if (contrast(text, background) >= ratio) return text;
  const end = luminance(background) > 0.18 ? 0 : 255;
  const rgb = rgbOf(text);
  const mixed = (t: number) => hexOf(rgb.map((c) => Math.round(c + (end - c) * t)) as Rgb);
  let lo = 0;
  let hi = 1;
  for (let i = 0; i < 20; i++) {
    const mid = (lo + hi) / 2;
    if (contrast(mixed(mid), background) >= ratio) hi = mid;
    else lo = mid;
  }
  return mixed(hi);
}

/** Black or white text, whichever reads better on a fill */
export function textOn(fill: string): string {
  return contrast('#000000', fill) >= contrast('#ffffff', fill) ? '#000000' : '#ffffff';
}

/** The default colour of caption parts (no colour given, or the dark theme's text colour) */
export const DEFAULT_CAPTION = '#e1e4ee';

/** Caption text on a background: the default caption colour becomes `plain`, others are made readable */
export function captionColour(
  colour: string | undefined,
  background: string,
  plain: string,
): string {
  if (!colour || same(colour, DEFAULT_CAPTION)) return plain;
  return readable(colour, background);
}

// Patterns ----------------------------------------------------------------------------------------

/**
 * The fill pattern of a mark colour ('none' for other colours, or with patterns off). Marks that share
 * a colour in a palette share their pattern. The same list and order as the desktop's.
 */
export function patternOf(mark: string): Pattern {
  if (!view.patterns) return 'none';
  let pattern = patternCache.get(mark);
  if (pattern === undefined) {
    pattern = findPattern(mark);
    patternCache.set(mark, pattern);
  }
  return pattern;
}

const patternCache = new Map<string, Pattern>();

function findPattern(mark: string): Pattern {
  const c = THEME;
  const list: [string, Pattern][] = [
    [c.compare, 'dots'],
    [c.path, 'dots'],
    [c.swap, 'cross'],
    [c.goal, 'cross'],
    [c.redNode, 'cross'],
    [c.write, 'hatch'],
    [c.frontierB, 'hatch'],
    [c.pivot, 'vertical'],
    [c.sorted, 'horizontal'],
    [c.start, 'horizontal'],
    [c.frontier, 'backHatch'],
    [c.visited, 'vertical'],
    [c.visitedB, 'grid'],
    [c.scanned, 'grid'],
  ];
  for (const [colour, pattern] of list) if (same(colour, mark)) return pattern;
  return 'none';
}

/** How an edge of this colour is drawn: candidates dashed, rejected edges dotted (patterns on) */
export function strokeOf(mark: string): Stroke {
  if (!view.patterns) return 'solid';
  if (same(mark, THEME.frontier)) return 'dashed';
  return same(mark, THEME.rejected) ? 'dotted' : 'solid';
}

/** setLineDash for an edge of this colour `width` wide */
export function setStroke(ctx: CanvasRenderingContext2D, mark: string, width: number): void {
  const stroke = strokeOf(mark);
  ctx.setLineDash(
    stroke === 'dashed' ? [width * 3, width * 2] : stroke === 'dotted' ? [width, width * 1.5] : [],
  );
}

/** The colour of a pattern over a fill: dark on light fills, light on dark ones, `alpha` opaque */
export function inkOn(fill: string, alpha = 0.5): string {
  return withAlpha(textOn(fill), alpha);
}

const tiles = new Map<string, CanvasPattern | null>();

/** A repeating tile of a pattern, `spacing` pixels (CSS) apart */
function tile(
  ctx: CanvasRenderingContext2D,
  pattern: Pattern,
  ink: string,
  spacing: number,
): CanvasPattern | null {
  const dpr = ctx.getTransform().a || 1;
  const key = `${pattern} ${ink} ${spacing} ${dpr}`;
  if (tiles.has(key)) return tiles.get(key)!;
  if (tiles.size > 200) tiles.clear();
  // Diagonals repeat seamlessly on a square tile of one spacing (scaled by the device pixel ratio)
  const size = Math.max(2, Math.round(spacing * dpr));
  const canvas = typeof document !== 'undefined' ? document.createElement('canvas') : null;
  const t = canvas?.getContext('2d');
  if (!canvas || !t) {
    tiles.set(key, null);
    return null;
  }
  canvas.width = canvas.height = pattern === 'dots' ? size * 2 : size;
  t.strokeStyle = t.fillStyle = ink;
  t.lineWidth = Math.max(1, 1.2 * dpr);
  t.lineCap = 'square';
  const s = size;
  const line = (x0: number, y0: number, x1: number, y1: number) => {
    t.beginPath();
    t.moveTo(x0, y0);
    t.lineTo(x1, y1);
    t.stroke();
  };
  const slash = () => {
    line(-1, s + 1, s + 1, -1);
    line(-1, 1, 1, -1);
    line(s - 1, s + 1, s + 1, s - 1);
  };
  const backslash = () => {
    line(-1, -1, s + 1, s + 1);
    line(s - 1, -1, s + 1, 1);
    line(-1, s - 1, 1, s + 1);
  };
  switch (pattern) {
    case 'dots': {
      // Staggered: one dot per spacing, every other row shifted by half
      const r = Math.max(1, 1.1 * dpr);
      for (const [x, y] of [
        [s / 2, s / 2],
        [s * 1.5, s / 2],
        [0, s * 1.5],
        [s, s * 1.5],
        [s * 2, s * 1.5],
      ]) {
        t.beginPath();
        t.arc(x, y, r, 0, Math.PI * 2);
        t.fill();
      }
      break;
    }
    case 'hatch':
      slash();
      break;
    case 'backHatch':
      backslash();
      break;
    case 'cross':
      slash();
      backslash();
      break;
    case 'horizontal':
      line(0, s / 2, s, s / 2);
      break;
    case 'vertical':
      line(s / 2, 0, s / 2, s);
      break;
    case 'grid':
      line(0, s / 2, s, s / 2);
      line(s / 2, 0, s / 2, s);
      break;
    case 'none':
      break;
  }
  const result = ctx.createPattern(canvas, 'repeat');
  // The tile is in device pixels; the context draws in CSS pixels
  result?.setTransform(new DOMMatrix([1 / dpr, 0, 0, 1 / dpr, 0, 0]));
  tiles.set(key, result);
  return result;
}

function spacingFor(size: number): number {
  return Math.min(7, Math.max(4, size / 3));
}

/**
 * The pattern of `mark` (none with patterns off or for colours without one) over a rectangle filled
 * with `fill`. Anchored to the canvas, so the hatching of neighbouring cells lines up; rectangles
 * narrower than 5 pixels get none.
 */
export function fillPattern(
  ctx: CanvasRenderingContext2D,
  x: number,
  y: number,
  w: number,
  h: number,
  mark: string,
  fill: string = mark,
): void {
  const pattern = patternOf(mark);
  if (pattern === 'none' || Math.min(w, h) < 5) return;
  const p = tile(ctx, pattern, inkOn(fill), spacingFor(Math.max(Math.min(w, h), 12)));
  if (!p) return;
  ctx.save();
  ctx.fillStyle = p;
  ctx.fillRect(x, y, w, h);
  ctx.restore();
}

/** The same inside a circle */
export function fillPatternCircle(
  ctx: CanvasRenderingContext2D,
  cx: number,
  cy: number,
  radius: number,
  mark: string,
  fill: string = mark,
): void {
  const pattern = patternOf(mark);
  if (pattern === 'none' || radius < 4) return;
  // Fainter than in bars and cells: the node's label is drawn over it
  const p = tile(ctx, pattern, inkOn(fill, 0.35), spacingFor(radius * 2));
  if (!p) return;
  ctx.save();
  ctx.fillStyle = p;
  ctx.beginPath();
  ctx.arc(cx, cy, radius, 0, Math.PI * 2);
  ctx.fill();
  ctx.restore();
}

// Colour vision (the palette tests) --------------------------------------------------------------

export type Vision = 'normal' | 'protanopia' | 'deuteranopia' | 'tritanopia';

// Machado, Oliveira & Fernandes (2009), severity 1.0, on linear RGB
const MACHADO: Record<Exclude<Vision, 'normal'>, number[][]> = {
  protanopia: [
    [0.152286, 1.052583, -0.204868],
    [0.114503, 0.786281, 0.099216],
    [-0.003882, -0.048116, 1.051998],
  ],
  deuteranopia: [
    [0.367322, 0.860646, -0.227968],
    [0.280085, 0.672501, 0.047413],
    [-0.01182, 0.04294, 0.968881],
  ],
  tritanopia: [
    [1.255528, -0.076749, -0.178779],
    [-0.078411, 0.930809, 0.147602],
    [0.004733, 0.691367, 0.3039],
  ],
};

/** How a colour looks with a dichromacy */
export function simulate(colour: string, vision: Vision): string {
  if (vision === 'normal') return colour;
  const m = MACHADO[vision];
  const rgb = rgbOf(colour).map(linear);
  return hexOf(m.map((row) => encoded(row[0] * rgb[0] + row[1] * rgb[1] + row[2] * rgb[2])) as Rgb);
}

export type Lab = [number, number, number];

/** CIELAB (D65) of an sRGB colour */
export function labOf(colour: string): Lab {
  const [r, g, b] = rgbOf(colour).map(linear);
  const x = (0.4124564 * r + 0.3575761 * g + 0.1804375 * b) / 0.95047;
  const y = 0.2126729 * r + 0.7151522 * g + 0.072175 * b;
  const z = (0.0193339 * r + 0.119192 * g + 0.9503041 * b) / 1.08883;
  const f = (t: number) => (t > 216 / 24389 ? Math.cbrt(t) : ((24389 / 27) * t + 16) / 116);
  return [116 * f(y) - 16, 500 * (f(x) - f(y)), 200 * (f(y) - f(z))];
}

/** CIEDE2000 difference of two Lab colours (Sharma, Wu & Dalal 2005) */
export function deltaE2000Lab([l1, a1, b1]: Lab, [l2, a2, b2]: Lab): number {
  const rad = (d: number) => (d * Math.PI) / 180;
  const deg = (r: number) => (r * 180) / Math.PI;
  const c1 = Math.hypot(a1, b1);
  const c2 = Math.hypot(a2, b2);
  const cMean7 = ((c1 + c2) / 2) ** 7;
  const g = 0.5 * (1 - Math.sqrt(cMean7 / (cMean7 + 25 ** 7)));
  const ap1 = (1 + g) * a1;
  const ap2 = (1 + g) * a2;
  const cp1 = Math.hypot(ap1, b1);
  const cp2 = Math.hypot(ap2, b2);
  const hue = (b: number, a: number) => {
    const h = deg(Math.atan2(b, a));
    return h < 0 ? h + 360 : h;
  };
  const h1 = cp1 === 0 ? 0 : hue(b1, ap1);
  const h2 = cp2 === 0 ? 0 : hue(b2, ap2);
  const dL = l2 - l1;
  const dC = cp2 - cp1;
  let dh = 0;
  if (cp1 * cp2 !== 0) {
    dh = h2 - h1;
    dh += dh > 180 ? -360 : dh < -180 ? 360 : 0;
  }
  const dH = 2 * Math.sqrt(cp1 * cp2) * Math.sin(rad(dh / 2));
  const lMean = (l1 + l2) / 2;
  const cMean = (cp1 + cp2) / 2;
  let hMean = h1 + h2;
  if (cp1 * cp2 !== 0) {
    hMean =
      Math.abs(h1 - h2) <= 180
        ? (h1 + h2) / 2
        : h1 + h2 < 360
          ? (h1 + h2 + 360) / 2
          : (h1 + h2 - 360) / 2;
  }
  const t =
    1 -
    0.17 * Math.cos(rad(hMean - 30)) +
    0.24 * Math.cos(rad(2 * hMean)) +
    0.32 * Math.cos(rad(3 * hMean + 6)) -
    0.2 * Math.cos(rad(4 * hMean - 63));
  const theta = 30 * Math.exp(-(((hMean - 275) / 25) ** 2));
  const cMean7p = cMean ** 7;
  const rc = 2 * Math.sqrt(cMean7p / (cMean7p + 25 ** 7));
  const sl = 1 + (0.015 * (lMean - 50) ** 2) / Math.sqrt(20 + (lMean - 50) ** 2);
  const sc = 1 + 0.045 * cMean;
  const sh = 1 + 0.015 * cMean * t;
  const rt = -Math.sin(rad(2 * theta)) * rc;
  const l = dL / sl;
  const c = dC / sc;
  const h = dH / sh;
  return Math.sqrt(l * l + c * c + h * h + rt * c * h);
}

/** CIEDE2000 difference of two sRGB colours */
export function deltaE2000(a: string, b: string): number {
  return deltaE2000Lab(labOf(a), labOf(b));
}

// Helpers -----------------------------------------------------------------------------------------

/** a + (b - a) * t for colours given as #rrggbb */
export function mixColour(a: string, b: string, t: number): string {
  const pa = rgbOf(a);
  const pb = rgbOf(b);
  const k = Math.min(1, Math.max(0, t));
  const [r, g, bl] = pa.map((x, i) => Math.round(x + (pb[i] - x) * k));
  return `rgb(${r}, ${g}, ${bl})`;
}

/** A colour (#rrggbb or rgb(...)) with an alpha */
export function withAlpha(colour: string, alpha: number): string {
  const [r, g, b] = rgbOf(colour);
  return `rgba(${r}, ${g}, ${b}, ${alpha})`;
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
