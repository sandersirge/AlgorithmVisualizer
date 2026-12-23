/**
 * The marks on the step slider, as the desktop app's inc/core/timeline.hpp: small ticks where the whole
 * steps (passes, merges, node expansions) start, and breakpoint marks. Which steps get a mark at a slider
 * width, what a click snaps to and the text for the step under the pointer. No drawing here. Steps are
 * playback positions (0 = the start, n = after n events) and pixels are measured from the slider's position
 * of step 0; `width` is the distance to the position of the last step.
 */

/** The closest two ticks get, in pixels */
export const TICK_SPACING = 6;
/** The same for breakpoint marks, which are wider */
export const BREAK_SPACING = 12;
/** A click this close to a breakpoint mark goes to it */
export const SNAP_DISTANCE = 5;
/** A press that moved further is a drag, which never snaps */
export const DRAG_DISTANCE = 4;
/** Rounding must not drop every other one of evenly spaced marks */
const ROUNDING = 1e-6;

/** Steps in ascending order */
export type Steps = readonly number[];

export interface Marks {
  ticks: number[];
  breakpoints: number[];
}

export function position(step: number, total: number, width: number): number {
  return total === 0 ? 0 : (step / total) * width;
}

/** The step under a pixel, clamped to the run */
export function stepAt(x: number, total: number, width: number): number {
  if (width <= 0) return 0;
  return Math.floor(Math.min(1, Math.max(0, x / width)) * total + 0.5);
}

/**
 * Every how many units get a tick, like a ruler: the first of 1, 2, 5, 10, 20, 50, ... that keeps `count`
 * ticks at least `spacing` apart on average
 */
export function tickStride(count: number, width: number, spacing: number): number {
  const needed = count * spacing;
  for (let power = 1; ; power *= 10) {
    for (const factor of [1, 2, 5]) {
      const stride = power * factor;
      // Without a width nothing fits: one tick at most
      if (stride * width >= needed || stride >= count) return stride;
    }
  }
}

/** The first index from `from` on where `test` is true (it is false before and true after) */
function firstIndex(steps: Steps, from: number, test: (step: number) => boolean): number {
  let low = from;
  let high = steps.length;
  while (low < high) {
    const middle = (low + high) >>> 1;
    if (test(steps[middle])) high = middle;
    else low = middle + 1;
  }
  return low;
}

/**
 * The marks to draw. Breakpoint marks closer than their spacing become one (the first). Ticks give
 * way to each other and to a breakpoint mark over them (within half their spacing). The work depends on the width, not on the length of the run.
 */
export function layout(
  starts: Steps,
  breaks: Steps,
  total: number,
  width: number,
  tickSpacing = TICK_SPACING,
  breakSpacing = BREAK_SPACING,
): Marks {
  const marks: Marks = { ticks: [], breakpoints: [] };
  if (total === 0 || width <= 0) return marks;
  const at = (step: number): number => position(step, total, width);
  for (let i = 0; i < breaks.length;) {
    marks.breakpoints.push(breaks[i]);
    const next = at(breaks[i]) + breakSpacing - ROUNDING;
    i = firstIndex(breaks, i + 1, (step) => at(step) >= next);
  }
  const stride = tickStride(starts.length, width, tickSpacing);
  const cover = tickSpacing / 2;
  let mark = 0;
  let last = -tickSpacing;
  for (let i = stride - 1; i < starts.length; i += stride) {
    const x = at(starts[i]);
    while (mark < marks.breakpoints.length && at(marks.breakpoints[mark]) <= x - cover) {
      mark++;
    }
    const nearMark = mark < marks.breakpoints.length && at(marks.breakpoints[mark]) < x + cover;
    if (x - last >= tickSpacing - ROUNDING && !nearMark) {
      marks.ticks.push(starts[i]);
      last = x;
    }
  }
  return marks;
}

/** The breakpoint mark a click at x goes to: the nearest within `distance`, or null */
export function snap(
  x: number,
  marks: Steps,
  total: number,
  width: number,
  distance = SNAP_DISTANCE,
): number | null {
  let best: number | null = null;
  let closest = distance + 2 * ROUNDING; // exactly at the limit is still within reach
  for (const step of marks) {
    const away = Math.abs(position(step, total, width) - x);
    // Halfway between two marks: the first
    if (away < closest - ROUNDING) {
      closest = away;
      best = step;
    }
  }
  return best;
}

/** The number of the unit a step is in (1 = the first; 0 = before the first) */
export function unitNumber(starts: Steps, step: number): number {
  return firstIndex(starts, 0, (start) => start > step);
}

export interface HoverText {
  /** "Step 12 · pass 3" */
  title: string;
  /** "Line 5: if a[j] > a[j + 1]"; empty for a step without a line */
  detail: string;
}

/**
 * The text for the step under the pointer. `line` is the pseudocode line of the step's event (0-based, -1
 * = none) and `code` its text. The caption itself needs the state at that step, so it is not shown.
 */
export function hoverText(
  step: number,
  starts: Steps,
  unit: string,
  line: number,
  code: string,
  breakpoint: boolean,
): HoverText {
  const text: HoverText = { title: `Step ${step}`, detail: '' };
  const number = unitNumber(starts, step);
  if (unit && number > 0) {
    const begins = starts[number - 1] === step;
    text.title += ` · ${begins ? 'start of ' : ''}${unit} ${number}`;
  }
  if (line >= 0 && code) {
    const where = breakpoint ? 'Breakpoint, line' : 'Line';
    text.detail = `${where} ${line + 1}: ${code.replace(/^ +/, '')}`;
  }
  return text;
}

/** What the index reads of a run (Player has it) */
export interface TimelineRun {
  /** A number that changes with every new run */
  readonly runs: number;
  readonly recorded: number;
  beginsAt(index: number): boolean;
  lineAt(index: number): number;
}

/**
 * Where the units and the breakpoint hits of a run are. update() reads only the events recorded since the
 * last call; a new run or other breakpoints start over.
 */
export class TimelineIndex {
  readonly starts: number[] = [];
  /** The steps right after an event on a breakpoint line, where playing pauses */
  readonly breaks: number[] = [];
  /** Changes whenever the lists may have */
  revision = 0;
  private run = -1;
  private scanned = 0;
  private lines: readonly boolean[] = [];

  update(run: TimelineRun, breakpoints: readonly boolean[]): void {
    if (run.runs !== this.run) {
      this.run = run.runs;
      this.scanned = 0;
      this.starts.length = 0;
      this.breaks.length = 0;
      this.lines = [...breakpoints];
      this.revision++;
    } else if (
      this.lines.length !== breakpoints.length ||
      this.lines.some((on, i) => on !== breakpoints[i])
    ) {
      this.lines = [...breakpoints];
      this.breaks.length = 0;
      for (let i = 0; i < this.scanned; i++) this.addBreak(i, run.lineAt(i));
      this.revision++;
    }
    if (this.scanned < run.recorded) this.revision++;
    for (; this.scanned < run.recorded; this.scanned++) {
      // A unit starts at the step before its first event is applied: coarse steps stop there
      if (run.beginsAt(this.scanned)) this.starts.push(this.scanned);
      this.addBreak(this.scanned, run.lineAt(this.scanned));
    }
  }

  isBreak(step: number): boolean {
    return this.breaks[firstIndex(this.breaks, 0, (b) => b >= step)] === step;
  }

  private addBreak(event: number, line: number): void {
    if (line >= 0 && this.lines[line]) this.breaks.push(event + 1);
  }
}
