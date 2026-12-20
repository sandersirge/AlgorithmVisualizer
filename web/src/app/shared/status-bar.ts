import { signal } from '@angular/core';
import type { Race } from '../core/race';
import type { RaceController } from './race-controller';
import type { RunController } from './run-controller';

/**
 * The status bar along the bottom of the window: what the page does now (playing, paused, a race, a
 * benchmark, a GIF recording, ...), the step, the speed, the input, the look and the last message. The
 * same text and narrow-window rules as the desktop app's (inc/gui/status_bar.hpp); status-bar.spec.ts
 * mirrors its tests in tests/gui_logic_test.cpp.
 */

/** Height in CSS pixels at text size 100% (the desktop's status_bar::HEIGHT) */
export const STATUS_HEIGHT = 26;
/** A message shows this long (seconds), fading out over the last NOTICE_FADE seconds */
export const NOTICE_SECONDS = 6;
export const NOTICE_FADE = 1;

export type StatusState =
  | 'ready'
  | 'playing'
  | 'paused'
  | 'finished'
  | 'editing'
  | 'recording'
  | 'quiz'
  | 'raceRunning'
  | 'racePaused'
  | 'raceFinished'
  | 'benchmark';

/** What the page reports, plus what the shell adds (the tab name, a recording) */
export interface StatusInfo {
  state: StatusState;
  tab: string;
  /** The selected algorithm, structure or "3 racers" */
  algorithm: string;
  step: number;
  total: number;
  /** False while the algorithm has more steps to give ("120+") */
  totalKnown: boolean;
  /** False: no step counter (the benchmark) */
  steps: boolean;
  /** Steps (or operations) per second; 0 = none */
  speed: number;
  /** A race: the counter and speed are in operations */
  operations: boolean;
  /** "30 values", "Grid 41×37", "12 nodes, 30 edges", "14 operations" */
  input: string;
  /** Recording */
  frames: number;
  /** Benchmark, 0..1 */
  progress: number;
}

export function statusInfo(change: Partial<StatusInfo> = {}): StatusInfo {
  return {
    state: 'paused',
    tab: '',
    algorithm: '',
    step: 0,
    total: 0,
    totalKnown: true,
    steps: true,
    speed: 0,
    operations: false,
    input: '',
    frames: 0,
    progress: 0,
    ...change,
  };
}

const LABELS: Record<StatusState, string> = {
  ready: 'Ready',
  playing: 'Playing',
  paused: 'Paused',
  finished: 'Finished',
  editing: 'Editing',
  recording: 'Recording GIF',
  quiz: 'Quiz',
  raceRunning: 'Race running',
  racePaused: 'Race paused',
  raceFinished: 'Race finished',
  benchmark: 'Benchmark',
};

/** "Playing", "Paused", "Race running", ... */
export function stateLabel(state: StatusState): string {
  return LABELS[state];
}

/** Not playing: 'ready' at step 0 (nothing has run yet), 'paused' further on */
export function restState(step: number): StatusState {
  return step > 0 ? 'paused' : 'ready';
}

/** The pill: the label with what it counts ("Recording GIF · 42 frames", "Benchmark 40%") */
export function pillText(info: StatusInfo): string {
  const label = stateLabel(info.state);
  if (info.state === 'recording') {
    return `${label} · ${info.frames} frame${info.frames === 1 ? '' : 's'}`;
  }
  if (info.state === 'benchmark') {
    return `${label} ${Math.trunc(Math.min(1, Math.max(0, info.progress)) * 100)}%`;
  }
  return label;
}

/** Whole percent of step in total (0 when total is 0), never above 100 */
export function percent(step: number, total: number): number {
  if (total <= 0) return 0;
  return Math.floor((Math.min(step, total) * 100) / total);
}

/** "Step 40 / 120 · 33%", "Step 40 / 120+" while the total is unknown, "Op 40 / 120 · 33%" in a race */
export function stepText(info: StatusInfo): string {
  if (!info.steps) return '';
  const unit = info.operations ? 'Op' : 'Step';
  if (!info.totalKnown) return `${unit} ${info.step} / ${info.total}+`;
  return `${unit} ${info.step} / ${info.total} · ${percent(info.step, info.total)}%`;
}

/** "0.5 steps/s", "20 steps/s", "1200 ops/s"; empty for speed 0 */
export function speedText(speed: number, operations = false): string {
  if (!(speed > 0)) return '';
  const unit = operations ? 'ops/s' : 'steps/s';
  // One decimal below 10 (0.5, 2.5), whole numbers above (as C++'s {:.1f} / {:.0f})
  return speed < 9.95 ? `${speed.toFixed(1)} ${unit}` : `${Math.round(speed)} ${unit}`;
}

export function valuesInput(count: number): string {
  return `${count} value${count === 1 ? '' : 's'}`;
}
export function gridInput(columns: number, rows: number): string {
  return `Grid ${columns}×${rows}`;
}
export function graphInput(nodes: number, edges: number): string {
  return `${nodes} node${nodes === 1 ? '' : 's'}, ${edges} edge${edges === 1 ? '' : 's'}`;
}
export function operationsInput(count: number): string {
  return `${count} operation${count === 1 ? '' : 's'}`;
}

/** "Dark · standard", "Light · colour-blind" */
export function lookText(look: string, palette: string): string {
  return `${look.charAt(0).toUpperCase()}${look.slice(1)} · ${palette}`;
}

/** "UI 100% · text 125%" */
export function sizeText(interfaceScale: number, textSize: number): string {
  return `UI ${Math.round(interfaceScale * 100)}% · text ${textSize}%`;
}

/** The items in the order they show (left to right) */
export const ITEMS = [
  'state',
  'tab',
  'algorithm',
  'step',
  'speed',
  'input',
  'look',
  'size',
  'notice',
] as const;
export type StatusItem = (typeof ITEMS)[number];
/** Lowest priority first: what a narrow window hides first. The state pill always stays. */
export const HIDE_ORDER: readonly StatusItem[] = [
  'size',
  'look',
  'tab',
  'input',
  'speed',
  'notice',
  'algorithm',
  'step',
];

/**
 * Which items show in a bar `available` wide: widths (0 or missing = nothing to show) plus `gap`
 * between shown items. Hides items in HIDE_ORDER until the rest fits.
 */
export function fit(
  widths: Partial<Record<StatusItem, number>>,
  available: number,
  gap: number,
): Record<StatusItem, boolean> {
  const shown = Object.fromEntries(ITEMS.map((i) => [i, (widths[i] ?? 0) > 0])) as Record<
    StatusItem,
    boolean
  >;
  shown.state = true;
  const total = () => {
    const items = ITEMS.filter((i) => shown[i]);
    return (
      items.reduce((sum, i) => sum + (widths[i] ?? 0), 0) + gap * Math.max(0, items.length - 1)
    );
  };
  for (const item of HIDE_ORDER) {
    if (total() <= available) break;
    shown[item] = false;
  }
  return shown;
}

/** How opaque a message `age` seconds old is: 1, then fading to 0 over the last NOTICE_FADE seconds */
export function noticeAlpha(age: number): number {
  if (age < NOTICE_SECONDS - NOTICE_FADE) return 1;
  if (age >= NOTICE_SECONDS) return 0;
  return (NOTICE_SECONDS - age) / NOTICE_FADE;
}

/** Errors show in the danger colour: "Could not ...", "... error ..." */
export function noticeIsError(text: string): boolean {
  const lower = text.toLowerCase();
  return lower.startsWith('could not') || lower.includes('error');
}

/** The file path in a message ("Saved the scenario to C:\...\x.json" gives the path), '' for none */
export function noticePath(text: string): string {
  const to = text.indexOf(' to ');
  if (!text.startsWith('Saved') || to < 0) return '';
  let path = text.slice(to + 4);
  // A remark after the path: "... .gif (the drawing area changed size, ...)"
  const remark = path.indexOf(' (');
  if (remark >= 0 && path.endsWith(')')) path = path.slice(0, remark);
  return path.includes('/') || path.includes('\\') ? path : '';
}

// The live status --------------------------------------------------------------------------------

/** The active page's status (it sets a function that reads its signals; null when none) */
export const statusSource = signal<(() => StatusInfo) | null>(null);
/** The last message of an export, a scenario load, ...: shown for NOTICE_SECONDS */
export const notice = signal<{ text: string; at: number } | null>(null);
/** Frames of the GIF being recorded (null: no recording) */
export const recordingFrames = signal<number | null>(null);

/** Shows a message in the status bar */
export function notify(text: string): void {
  if (text) notice.set({ text, at: performance.now() });
}

/** Called by a page when it starts: its status until it is destroyed (call the returned function) */
export function provideStatus(source: () => StatusInfo): () => void {
  statusSource.set(source);
  return () => {
    if (statusSource() === source) statusSource.set(null);
  };
}

/** A run's state, step, speed, algorithm and input (the desktop's PlayerMode::status) */
export function runStatus<S>(
  ctrl: RunController<S>,
  tab: string,
  algorithm: string,
  input: string,
): StatusInfo {
  ctrl.version();
  const p = ctrl.player;
  const state: StatusState = p.playing
    ? 'playing'
    : ctrl.quizOn() && p.waitingAtGate()
      ? 'quiz'
      : p.cursor > 0 && p.finished && p.atEnd()
        ? 'finished'
        : restState(p.cursor);
  return statusInfo({
    state,
    tab,
    algorithm,
    step: p.cursor,
    total: p.recorded,
    totalKnown: p.finished,
    speed: ctrl.speed(),
    input,
  });
}

/** A race: running, paused or finished, the operation and the speed (race_playback::status) */
export function raceStatus<R extends Race<unknown>>(
  ctrl: RaceController<R>,
  tab: string,
  input: string,
): StatusInfo {
  ctrl.version();
  const race = ctrl.race;
  return statusInfo({
    state: ctrl.playing
      ? 'raceRunning'
      : race.tick <= 0
        ? 'ready'
        : ctrl.atEnd()
          ? 'raceFinished'
          : 'racePaused',
    tab,
    algorithm: `${race.laneCount} racers`,
    step: Math.max(0, race.tick),
    total: Math.max(0, race.length()),
    totalKnown: race.lengthKnown(),
    speed: ctrl.speed(),
    operations: true,
    input,
  });
}
