import { Event, EventType, Operand } from '../core/event';
import { SortState } from '../core/sort-state';

/**
 * The sorting tab's sound: a short tone per compare and write, its pitch from the value (low value =
 * low pitch), like the classic sorting visualizers. The numbers and rules are the desktop app's
 * (inc/gui/sound.hpp); tones are Web Audio oscillators with a gain envelope.
 */
export const SOUND = {
  lowestHz: 120, // the smallest value
  highestHz: 1200, // the largest value (log scale in between)
  maxTones: 45, // tones per second at most; fast playback plays the newest
  longestTone: 0.1, // seconds, slow playback and single steps
  shortestTone: 0.03, // seconds, fast playback
  attack: 0.005, // seconds of fade-in (no click); the rest fades out
  amplitude: 0.35, // at volume 100
  sweepTones: 48, // the finish sweep over the sorted values: at most this many
  sweepSeconds: 1, // tones, spread over this time
  sweepTone: 0.06, // seconds each
  defaultVolume: 50, // percent
  handSpeed: 4, // a step by hand sounds like playing at this speed
} as const;

const clamp = (v: number, lo: number, hi: number): number => Math.min(Math.max(v, lo), hi);

/** Hz for a value at `fraction` (0..1) of the value range, on a log scale */
export function pitch(fraction: number): number {
  return SOUND.lowestHz * Math.pow(SOUND.highestHz / SOUND.lowestHz, clamp(fraction, 0, 1));
}

/** How long a tone lasts at `speed` steps per second */
export function toneSeconds(speed: number): number {
  return clamp(1 / Math.max(speed, 1e-3), SOUND.shortestTone, SOUND.longestTone);
}

/**
 * Where the value an event touches lies in [lo, hi] (0..1), or null for an event without a tone.
 * Compare: the first operand; Swap: a[a] after the swap; Set, AuxSet: the value written; CountSet:
 * the counter's index within the counts. `after` is the state just after the event.
 */
export function toneFraction(e: Event, after: SortState, lo: number, hi: number): number | null {
  const at = (values: readonly number[], i: number): number | null =>
    i >= 0 && i < values.length ? values[i] : null;
  let value: number | null;
  switch (e.type) {
    case EventType.Compare:
      value = at(e.flags & Operand.AUX_A ? after.aux : after.values, e.a);
      break;
    case EventType.Swap:
      value = at(after.values, e.a);
      break;
    case EventType.Set:
    case EventType.AuxSet:
      value = e.value;
      break;
    case EventType.CountSet:
      // Counters have no value of their own: the key (digit, bucket) sets the pitch
      if (e.a < 0 || after.counts.length < 2) return null;
      return clamp(e.a / (after.counts.length - 1), 0, 1);
    default:
      return null;
  }
  if (value === null) return null;
  if (hi <= lo) return 0.5;
  return clamp((value - lo) / (hi - lo), 0, 1);
}

/**
 * The newest tone among the events applied since the last frame (oldest first), with `after` the
 * state after the last of them (later events without a tone do not change the values)
 */
export function newestTone(
  applied: readonly Event[],
  after: SortState,
  lo: number,
  hi: number,
): number | null {
  for (let i = applied.length - 1; i >= 0; i--) {
    const fraction = toneFraction(applied[i], after, lo, hi);
    if (fraction !== null) return fraction;
  }
  return null;
}

/**
 * Whether moving from step `from` to step `to` in the last frame (`seconds` long) makes a sound: a
 * single step forward, or playing forward at about the playing speed. Seeking and stepping back are
 * silent.
 */
export function audibleAdvance(
  from: number,
  to: number,
  playing: boolean,
  speed: number,
  seconds: number,
): boolean {
  if (to <= from) return false;
  const steps = to - from;
  return steps === 1 || (playing && steps <= speed * seconds + 2);
}

/** The finish sweep: fractions of evenly spaced values of the sorted array (at most sweepTones) */
export function sweep(values: readonly number[], lo: number, hi: number): number[] {
  const count = Math.min(values.length, SOUND.sweepTones);
  const fractions: number[] = [];
  for (let k = 0; k < count; k++) {
    const i = count === 1 ? 0 : Math.floor((k * (values.length - 1)) / (count - 1));
    fractions.push(hi <= lo ? 0.5 : clamp((values[i] - lo) / (hi - lo), 0, 1));
  }
  return fractions;
}

/** At most maxTones tones per second: admit() says whether a tone may start at `now` (seconds) */
export class Throttle {
  private next = -Infinity;

  admit(now: number): boolean {
    const gap = 1 / SOUND.maxTones;
    if (now < this.next) return false;
    // Credit for frames that came a little late, so 60 frames/s still give about maxTones tones
    this.next = Math.max(this.next, now - gap) + gap;
    return true;
  }
}

/** What the sound follows: the player of the animation view */
export interface SoundSource {
  cursor: number;
  playing: boolean;
  speed: number;
  atEnd(): boolean;
  eventAt(index: number): Event;
  state: SortState;
}

/**
 * Plays the tones of a run: call frame() on every animation frame and reset() when a new run is
 * loaded. The AudioContext is made on the first user gesture after the sound is switched on
 * (browsers keep audio off until then); without Web Audio it stays silent.
 */
export class SortSound {
  enabled = false;
  volume: number = SOUND.defaultVolume;

  private context: AudioContext | null = null;
  private readonly throttle = new Throttle();
  private cursor = 0;
  private runId = -1;
  private lastTime = 0;
  private wasPlaying = false;
  private lo = 0;
  private hi = 1;
  private sweepNodes: OscillatorNode[] = [];

  /** A user gesture (the checkbox, a key, a click): audio may start now */
  unlock(): void {
    if (!this.enabled) return;
    if (!this.context) {
      const Context =
        typeof AudioContext !== 'undefined'
          ? AudioContext
          : (globalThis as { webkitAudioContext?: typeof AudioContext }).webkitAudioContext;
      if (!Context) return;
      try {
        this.context = new Context();
      } catch {
        return; // no audio output: stay silent
      }
    }
    if (this.context.state === 'suspended') void this.context.resume();
  }

  /** A new run on `input` (its values set the pitch range) */
  reset(input: readonly number[], cursor: number, runId: number): void {
    this.lo = input.length ? Math.min(...input) : 0;
    this.hi = input.length ? Math.max(...input) : 1;
    this.cursor = cursor;
    this.runId = runId;
    this.stopSweep();
  }

  /** After the player moved in this frame; `runId` changes with every new run (a jump) */
  frame(source: SoundSource, runId: number, now = performance.now()): void {
    const seconds = Math.min(0.25, Math.max(0, (now - this.lastTime) / 1000));
    this.lastTime = now;
    const from = this.cursor;
    const cursor = source.cursor;
    const jumped = runId !== this.runId;
    // Playing in the last frame too: the player pauses itself at the end
    const playing = this.wasPlaying || source.playing;
    this.wasPlaying = source.playing;
    this.cursor = cursor;
    this.runId = runId;
    if (!this.enabled || jumped || cursor < from) {
      this.stopSweep(); // silent while seeking or stepping back
      return;
    }
    if (!audibleAdvance(from, cursor, playing, source.speed, seconds)) return;
    const applied: Event[] = [];
    for (let i = from; i < cursor; i++) applied.push(source.eventAt(i));
    const fraction = newestTone(applied, source.state, this.lo, this.hi);
    const length = toneSeconds(playing ? source.speed : SOUND.handSpeed);
    if (fraction !== null && this.throttle.admit(now / 1000)) this.tone(pitch(fraction), length, 0);
    if (source.atEnd()) {
      const gap = SOUND.sweepSeconds / SOUND.sweepTones;
      sweep(source.state.values, this.lo, this.hi).forEach((f, k) => {
        const node = this.tone(pitch(f), SOUND.sweepTone, length + gap * k);
        if (node) this.sweepNodes.push(node);
      });
    }
  }

  close(): void {
    void this.context?.close();
    this.context = null;
  }

  /** A sine tone `delay` seconds from now, with a quick fade-in and a fade-out to the end */
  private tone(hz: number, seconds: number, delay: number): OscillatorNode | null {
    const ctx = this.context;
    if (!ctx || ctx.state !== 'running' || this.volume <= 0) return null;
    const start = ctx.currentTime + delay;
    const peak = SOUND.amplitude * (this.volume / 100);
    const osc = ctx.createOscillator();
    osc.frequency.value = hz;
    const gain = ctx.createGain();
    gain.gain.setValueAtTime(0, start);
    gain.gain.linearRampToValueAtTime(peak, start + Math.min(SOUND.attack, seconds / 2));
    gain.gain.linearRampToValueAtTime(0, start + seconds);
    osc.connect(gain).connect(ctx.destination);
    osc.start(start);
    osc.stop(start + seconds);
    osc.onended = () => {
      osc.disconnect();
      gain.disconnect();
      const i = this.sweepNodes.indexOf(osc);
      if (i >= 0) this.sweepNodes.splice(i, 1);
    };
    return osc;
  }

  private stopSweep(): void {
    for (const node of this.sweepNodes) {
      try {
        node.stop();
      } catch {
        // already stopped
      }
    }
    this.sweepNodes = [];
  }
}
