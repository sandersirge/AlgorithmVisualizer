import { Settings } from './settings';

/**
 * The side panels' widths and open state and how they move: the width limits, the drawing area's
 * share of the window, dragging a panel's inner edge (snapping it shut) and the ease-out when a
 * panel opens or closes. The same numbers and rules as the desktop app's gui/panel_layout.hpp; the
 * web app moves the panels with a CSS transition of the same length and curve (--motion-base and
 * --ease-out in styles.scss).
 */
export type Side = 'left' | 'right';

/** Widths in CSS pixels */
export interface Limits {
  min: number;
  max: number;
  /** The desktop app's default width (its text is larger); DEFAULT_WIDTH is the web app's */
  initial: number;
}
export const LIMITS: Record<Side, Limits> = {
  left: { min: 240, max: 520, initial: 330 },
  right: { min: 300, max: 640, initial: 420 },
};
/** The web app's default widths (its text is smaller than the desktop app's) */
export const DEFAULT_WIDTH: Record<Side, number> = { left: 290, right: 380 };
/** A collapsed panel leaves a strip of buttons */
export const COLLAPSED = 62;
/** Dragged this far below its minimum, a panel snaps shut */
export const SNAP = 80;
/** The drawing area keeps at least this share of the window */
export const MIDDLE_SHARE = 0.4;
/** Seconds an open or close takes */
export const DURATION = 0.18;
/** The drag zone on a panel's inner edge */
export const HANDLE = 6;

export function clampWidth(side: Side, width: number): number {
  const l = LIMITS[side];
  return Number.isFinite(width) ? Math.min(Math.max(width, l.min), l.max) : DEFAULT_WIDTH[side];
}

/**
 * The widest the panel may be next to the other panel (`other` wide) in a window `window` wide: the
 * drawing area keeps its share. Never below the panel's minimum (fit() then shrinks both).
 */
export function room(side: Side, other: number, window: number): number {
  const l = LIMITS[side];
  return Math.max(l.min, Math.min(l.max, window - MIDDLE_SHARE * window - other));
}

export interface Drag {
  open: boolean;
  width: number;
}

/**
 * Where dragging the inner edge leaves a panel. wanted: the width the mouse asks for; before: the
 * open width when the drag started (kept when the panel snaps shut, so it reopens as it was).
 */
export function drag(
  side: Side,
  wanted: number,
  before: number,
  other: number,
  window: number,
): Drag {
  const l = LIMITS[side];
  if (wanted < l.min - SNAP) return { open: false, width: clampWidth(side, before) };
  return { open: true, width: Math.min(Math.max(wanted, l.min), room(side, other, window)) };
}

/** The factor (at most 1) both shown widths are multiplied by so the drawing area keeps its share */
export function fit(left: number, right: number, window: number): number {
  const allowed = window - MIDDLE_SHARE * window;
  const total = left + right;
  return total > allowed && total > 0 ? Math.max(0, allowed) / total : 1;
}

/** The ease-out curve of the motion: 0 at t = 0, 1 at t >= 1, rising all the way */
export function easeOut(t: number): number {
  const c = Math.min(Math.max(t, 0), 1);
  return 1 - (1 - c) * (1 - c) * (1 - c);
}

/** A width that eases to its target over DURATION: it reaches the target exactly, never passes it */
export class Tween {
  private from: number;
  private to: number;
  private current: number;
  private t = 1;

  constructor(value = 0) {
    this.from = this.to = this.current = value;
  }

  /** To the value at once (drags, the start, reduced motion) */
  jump(value: number): void {
    this.from = this.to = this.current = value;
    this.t = 1;
  }

  /** Starts easing from where it is now towards target (nothing changes when it is heading there) */
  retarget(target: number): void {
    if (target === this.to) return;
    this.from = this.current;
    this.to = target;
    this.t = this.current === target ? 1 : 0;
  }

  /** Advances by dt seconds; true while still moving */
  step(dt: number): boolean {
    if (!this.moving) return false;
    if (dt > 0) {
      this.t = Math.min(1, this.t + dt / DURATION);
      const v = this.t >= 1 ? this.to : this.from + (this.to - this.from) * easeOut(this.t);
      // Rounding must not carry it past the target
      this.current = this.from < this.to ? Math.min(v, this.to) : Math.max(v, this.to);
    }
    return this.moving;
  }

  get value(): number {
    return this.current;
  }
  get target(): number {
    return this.to;
  }
  get moving(): boolean {
    return this.current !== this.to;
  }
}

/** The kept part: open widths, which panels are open, and whether motion is reduced */
export interface PanelState {
  leftWidth: number;
  rightWidth: number;
  leftOpen: boolean;
  rightOpen: boolean;
  /** app.reduced_motion: panels open and close at once (as does the system's reduced motion) */
  reducedMotion: boolean;
}

export function defaultState(initial: Record<Side, number> = DEFAULT_WIDTH): PanelState {
  return {
    leftWidth: initial.left,
    rightWidth: initial.right,
    leftOpen: true,
    rightOpen: true,
    reducedMotion: false,
  };
}

export function widthOf(state: PanelState, side: Side): number {
  return side === 'left' ? state.leftWidth : state.rightWidth;
}
export function isOpen(state: PanelState, side: Side): boolean {
  return side === 'left' ? state.leftOpen : state.rightOpen;
}
/**
 * The width the panel takes at rest: its open width, or the strip. Nothing in focus mode, where the
 * drawing, its caption and the playback bar fill the window; the state stays as it is, so leaving shows
 * the panels as they were.
 */
export function shownWidth(state: PanelState, side: Side, focus = false): number {
  if (focus) return 0;
  return isOpen(state, side) ? widthOf(state, side) : COLLAPSED;
}
/**
 * The [ and ] keys: hide or show the panel. In focus mode they leave it with that panel open (the other
 * as it was), since asking for a panel is asking for the panels back.
 */
export function panelKey(
  state: PanelState,
  focus: boolean,
  side: Side,
): { state: PanelState; focus: boolean } {
  const open = focus || !isOpen(state, side);
  return { state: { ...state, [side === 'left' ? 'leftOpen' : 'rightOpen']: open }, focus: false };
}
/** Whether Escape leaves focus mode: open dialogs and menus and a half-made edit have their turn first */
export function escapeLeaves(focus: boolean, popupOpen: boolean, editing: boolean): boolean {
  return focus && !popupOpen && !editing;
}

const LEFT_WIDTH = 'layout.left_width';
const RIGHT_WIDTH = 'layout.right_width';
const LEFT_OPEN = 'layout.left_open';
const RIGHT_OPEN = 'layout.right_open';
const REDUCED_MOTION = 'app.reduced_motion';

/** A switch value: true/false, 1/0 or on/off (as the desktop app's --option); null when neither */
function parseSwitch(text: string | undefined): boolean | null {
  if (text === 'on' || text === 'true' || text === '1') return true;
  if (text === 'off' || text === 'false' || text === '0') return false;
  return null;
}

/**
 * Settings layout.left_width, layout.right_width, layout.left_open, layout.right_open and
 * app.reduced_motion (missing or bad values: the defaults). `initial`: the default widths.
 */
export function loadPanels(
  settings: Settings,
  initial: Record<Side, number> = DEFAULT_WIDTH,
): PanelState {
  const l = LIMITS.left;
  const r = LIMITS.right;
  return {
    leftWidth: settings.getDouble(LEFT_WIDTH, initial.left, l.min, l.max),
    rightWidth: settings.getDouble(RIGHT_WIDTH, initial.right, r.min, r.max),
    leftOpen: parseSwitch(settings.get(LEFT_OPEN)) ?? true,
    rightOpen: parseSwitch(settings.get(RIGHT_OPEN)) ?? true,
    reducedMotion: parseSwitch(settings.get(REDUCED_MOTION)) ?? false,
  };
}

export function savePanels(state: PanelState, settings: Settings): void {
  settings.set(LEFT_WIDTH, Math.round(state.leftWidth));
  settings.set(RIGHT_WIDTH, Math.round(state.rightWidth));
  settings.set(LEFT_OPEN, state.leftOpen);
  settings.set(RIGHT_OPEN, state.rightOpen);
  settings.set(REDUCED_MOTION, state.reducedMotion);
}
