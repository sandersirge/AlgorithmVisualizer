import { signal } from '@angular/core';
import { Settings, urlOptions } from './settings';

/**
 * The short tour of the app on the first visit: its steps (texts and what they point at), when it starts
 * by itself, what the keys do and where its card goes. The same tables and rules as the desktop app's
 * (src/gui/tour.cpp); tour.spec.ts mirrors its tests. tour-card.ts shows it.
 */

/**
 * What is outlined: the tabs, choosing the algorithm, the playback bar, the explanation, the toolbar, the
 * search button and the focus and "?" buttons
 */
export type TourPart =
  'tabs' | 'controls' | 'playback' | 'explanation' | 'toolbar' | 'search' | 'corner';

export interface TourStep {
  id: string;
  /** The tab whose toolbar the step is about; empty: any tab without its own version of the step */
  tab: string;
  title: string;
  text: string;
  /** The card goes beside the last one that is visible */
  parts: readonly TourPart[];
}

const STEPS: readonly TourStep[] = [
  {
    id: 'choose',
    tab: '',
    title: 'Choose an algorithm',
    text: 'Pick a tab, then an algorithm at the top of the controls.',
    parts: ['tabs', 'controls'],
  },
  {
    id: 'play',
    tab: '',
    title: 'Watch it run',
    text: 'Play and step with the buttons, or with Space, ← and →. Drag the slider to go to any step.',
    parts: ['playback'],
  },
  {
    id: 'explain',
    tab: '',
    title: 'Follow each step',
    text:
      'The explanation says what a step does and marks its line in the code. Click a line to set a ' +
      'breakpoint: playing stops there.',
    parts: ['explanation'],
  },
  {
    id: 'edit',
    tab: 'grid',
    title: 'Draw on the grid',
    text: 'Paint walls and weights with the tools above the drawing, or right-click a cell.',
    parts: ['toolbar'],
  },
  {
    id: 'edit',
    tab: 'graph',
    title: 'Edit the graph',
    text: 'Pick a tool above the drawing, or right-click a node, an edge or an empty place.',
    parts: ['toolbar'],
  },
  {
    id: 'edit',
    tab: '',
    title: 'Draw your own input',
    text: 'The Grid and Graph tabs have tools for it above the drawing, and a menu on right-click.',
    parts: ['tabs'],
  },
  {
    id: 'find',
    tab: '',
    title: 'Find everything else',
    text: 'Search (Ctrl+K) finds algorithms and actions, focus mode (Z) hides the panels and ? lists every shortcut.',
    parts: ['search', 'corner'],
  },
];

/** The buttons and other words; count's two numbers are the step and how many */
export const TOUR_WORDS = {
  back: 'Back',
  next: 'Next',
  done: 'Done',
  skip: 'Skip',
  count: '{} of {}',
  show: 'Show the tour',
} as const;

/**
 * The steps to show on a tab. toolbar: its edit tools are there now (not in the grid's race). The tab's
 * version of a step comes before the general one.
 */
export function tourSteps(tab: string, toolbar: boolean): TourStep[] {
  const own = toolbar ? tab : '';
  const out: TourStep[] = [];
  for (const step of STEPS)
    if ((step.tab === '' || step.tab === own) && out.at(-1)?.id !== step.id) out.push(step);
  return out;
}

export type TourMove = 'none' | 'back' | 'next' | 'skip';

/** Enter and Right go on, Left goes back, Escape ends it; every other key does nothing meanwhile */
export function tourKeyMove(key: string): TourMove {
  if (key === 'Enter' || key === 'ArrowRight') return 'next';
  return key === 'ArrowLeft' ? 'back' : key === 'Escape' ? 'skip' : 'none';
}

/** The step after a move, null when the tour is over. Back stays on the first step. */
export function tourMoved(step: number, move: TourMove, count: number): number | null {
  if (move === 'skip' || (move === 'next' && step + 1 >= count)) return null;
  return move === 'next' ? step + 1 : move === 'back' ? Math.max(0, step - 1) : step;
}

export interface TourLaunch {
  /** Settings are kept (else it would come back every time) */
  keeps: boolean;
  /** There are settings of an earlier visit */
  saved: boolean;
  /** The setting app.tour_done; false: it was shown and not ended */
  done: boolean | null;
  /** Screenshots, recordings, tests */
  automated: boolean;
  /** Opened to show something: a link with options */
  content: boolean;
}

export const TOUR_DONE = 'app.tour_done';

/** Whether the tour starts by itself */
export function tourStarts(launch: TourLaunch): boolean {
  if (!launch.keeps || launch.automated || launch.content) return false;
  return launch.done === null ? !launch.saved : !launch.done;
}

/** ?tour=on, tour=N (a step from 1) or tour=off: the step to start with (-1: off), null for anything else */
export function parseTourOption(value: string, count: number): number | null {
  if (value === 'on') return 0;
  if (value === 'off') return -1;
  const step = /^\d{1,9}$/.test(value) ? Number(value) : 0;
  return step >= 1 && step <= count ? step - 1 : null;
}

export interface TourRect {
  x: number;
  y: number;
  width: number;
  height: number;
}

const right = (r: TourRect): number => r.x + r.width;
const bottom = (r: TourRect): number => r.y + r.height;
const clamp = (v: number, lo: number, hi: number): number => Math.min(Math.max(v, lo), hi);
const overlap = (a: TourRect, b: TourRect): boolean =>
  a.x < right(b) && b.x < right(a) && a.y < bottom(b) && b.y < bottom(a);

/**
 * Where a card goes in a window: beside the last target, over none of them, `gap` from it and from the
 * window's edges. Below or above wide targets, right or left of tall ones, else where there is room; when
 * it fits nowhere, over the target's end at the window's edge; without targets in the middle.
 */
export function placeTourCard(
  targets: readonly TourRect[],
  card: { width: number; height: number },
  window: TourRect,
  gap: number,
): TourRect {
  const { width, height } = card;
  const minX = window.x + gap;
  const minY = window.y + gap;
  const maxX = Math.max(minX, right(window) - gap - width);
  const maxY = Math.max(minY, bottom(window) - gap - height);
  const at = (x: number, y: number): TourRect => ({ x, y, width, height });
  const t = targets.at(-1);
  if (!t)
    return at(
      Math.max(minX, window.x + (window.width - width) / 2),
      Math.max(minY, window.y + (window.height - height) / 2),
    );
  // Centred along a wide target, from the top of a tall one
  const alongX = clamp(t.x + (t.width - width) / 2, minX, maxX);
  const alongY = clamp(t.y, minY, maxY);
  const below = at(alongX, bottom(t) + gap);
  const above = at(alongX, t.y - gap - height);
  const after = at(right(t) + gap, alongY);
  const before = at(t.x - gap - width, alongY);
  const order = t.width >= t.height ? [below, above, after, before] : [after, before, below, above];
  for (const r of order) {
    const inside = r.x >= minX && r.x <= maxX && r.y >= minY && r.y <= maxY;
    if (inside && !targets.some((o) => overlap(r, o))) return r;
  }
  const roomBelow = bottom(window) - bottom(t) >= t.y - window.y;
  return at(alongX, roomBelow ? maxY : minY);
}

/** The tables as text, and its FNV-1a hash over the UTF-8 bytes: the same as the desktop app's */
export function tourListing(): string {
  return [
    ...STEPS.map((s) => [s.id, s.tab, s.title, s.text, s.parts.join(' ')].join('|')),
    ...Object.values(TOUR_WORDS),
  ]
    .map((line) => `${line}\n`)
    .join('');
}
export function tourListingHash(): number {
  let hash = 0x811c9dc5;
  for (const byte of new TextEncoder().encode(tourListing()))
    hash = Math.imul(hash ^ byte, 0x01000193) >>> 0;
  return hash;
}

// The tour of this page -----------------------------------------------------------------------------

/** The step shown now, null: no tour */
const step = signal<number | null>(null);
export const tourStep = step.asReadonly();

/** Shows the tour (or goes to a step of it); null ends it */
export function showTour(at: number | null = 0): void {
  step.set(at);
}

/** The saved settings as they are now: '' when there are none, null when nothing can be kept */
export function storedSettings(): string | null {
  try {
    return localStorage.getItem(Settings.STORAGE_KEY) ?? '';
  } catch {
    return null; // storage blocked
  }
}

/** The option of the page address: the step to start with, -1 for off, null when there is none */
export function tourOption(count: number): number | null {
  return parseTourOption(urlOptions().get('tour') ?? '', count);
}
