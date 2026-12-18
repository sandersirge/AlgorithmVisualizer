import { signal } from '@angular/core';
import { Player } from '../core/player';
import { Race } from '../core/race';
import { controlKey } from './keys';

const PREFETCH_PER_FRAME = 20_000;
const MAX_STEP_ANIMATION = 260;

/** Something that calls back on every animation frame (the stage canvas redraws then) */
export interface FrameSource {
  onFrame(listener: () => void): () => void;
}

/**
 * Playback of a race (SortRace, PathRace) as the desktop app's race_playback: the same keys as a
 * single run, but in operations on the race clock. Owns the requestAnimationFrame loop.
 */
export class RaceController<R extends Race<unknown>> implements FrameSource {
  static readonly MIN_SPEED = Player.MIN_SPEED;
  static readonly MAX_SPEED = Player.MAX_SPEED;

  /** Bumped when the tick, the playing state or the race changes */
  readonly version = signal(0);
  readonly speed = signal(12); // operations per second
  playing = false;
  /** performance.now() of the last tick change; for the step animations */
  tickChangedAt = -1e9;
  tickDuration = MAX_STEP_ANIMATION;
  lastForward = true;

  private accumulator = 0;
  private frame = 0;
  private lastTime = 0;
  private lastTick = 0;
  private lastLength = -1;
  private lastRefresh = 0;
  private readonly listeners: (() => void)[] = [];

  constructor(readonly race: R) {}

  onFrame(listener: () => void): () => void {
    this.listeners.push(listener);
    return () => {
      const i = this.listeners.indexOf(listener);
      if (i >= 0) this.listeners.splice(i, 1);
    };
  }

  start(): void {
    if (this.frame) return;
    this.lastTime = performance.now();
    const loop = (now: number): void => {
      const seconds = Math.min(0.25, (now - this.lastTime) / 1000);
      this.lastTime = now;
      this.update(seconds);
      this.sync(now);
      for (const listener of this.listeners) listener();
      this.frame = requestAnimationFrame(loop);
    };
    this.frame = requestAnimationFrame(loop);
  }

  stop(): void {
    cancelAnimationFrame(this.frame);
    this.frame = 0;
  }

  /** Call after starting a new race */
  reset(): void {
    this.playing = false;
    this.accumulator = 0;
    this.lastTick = this.race.tick;
    this.tickChangedAt = -1e9;
    this.lastLength = -1;
    this.sync();
  }

  atEnd(): boolean {
    return this.race.lengthKnown() && this.race.tick >= this.race.length();
  }

  /** Moves the clock by `ticks` operations (negative: back) and pauses */
  step(ticks: number): void {
    this.playing = false;
    this.accumulator = 0;
    this.race.seek(Math.min(Math.max(this.race.tick + ticks, 0), this.race.length()));
    this.sync();
  }

  seek(tick: number): void {
    this.playing = false;
    this.race.seek(tick);
    this.sync();
  }

  restart(): void {
    this.step(-this.race.tick);
  }

  /** To the finish (records every racer to its end first) */
  toEnd(): void {
    this.playing = false;
    this.race.prefetch(Player.DEFAULT_LIMIT);
    this.race.seek(this.race.length());
    this.sync();
  }

  togglePlay(): void {
    if (!this.playing && this.atEnd()) this.race.seek(0);
    this.playing = !this.playing;
    this.accumulator = 0;
    this.sync();
    this.version.update((v) => v + 1);
  }

  setSpeed(speed: number): void {
    this.speed.set(Math.min(Math.max(speed, RaceController.MIN_SPEED), RaceController.MAX_SPEED));
  }

  /** Space, arrows (Shift: 10 operations), Home, End, + and -. Returns true when the key was used. */
  key(e: KeyboardEvent): boolean {
    if (controlKey(e)) return false; // the focused control handles it (see controlKey)
    switch (e.key) {
      case ' ':
        this.togglePlay();
        return true;
      case 'ArrowRight':
        this.step(e.shiftKey ? 10 : 1);
        return true;
      case 'ArrowLeft':
        this.step(e.shiftKey ? -10 : -1);
        return true;
      case 'Home':
        this.restart();
        return true;
      case 'End':
        this.toEnd();
        return true;
      case '+':
      case '=':
        this.setSpeed(this.speed() * 1.5);
        return true;
      case '-':
        this.setSpeed(this.speed() / 1.5);
        return true;
      default:
        return false;
    }
  }

  /** 0..1: how far the current tick's animation is */
  tickProgress(now = performance.now()): number {
    return Math.min(1, Math.max(0, (now - this.tickChangedAt) / this.tickDuration));
  }

  private update(seconds: number): void {
    this.race.prefetch(PREFETCH_PER_FRAME);
    if (!this.playing) return;
    const speed = this.speed();
    this.accumulator += seconds * speed;
    this.accumulator = Math.min(this.accumulator, Math.max(1, speed)); // at most a second's worth
    const ticks = Math.floor(this.accumulator);
    this.accumulator -= ticks;
    if (ticks > 0) this.race.seek(Math.min(this.race.tick + ticks, this.race.length()));
    if (this.atEnd()) {
      this.playing = false;
      this.version.update((v) => v + 1);
    }
  }

  private sync(now = performance.now()): void {
    const tick = this.race.tick;
    let changed = false;
    if (tick !== this.lastTick) {
      this.lastForward = tick > this.lastTick;
      // Animate only single ticks; jumps land at once
      this.tickChangedAt = Math.abs(tick - this.lastTick) === 1 ? now : -1e9;
      this.tickDuration = Math.min(
        MAX_STEP_ANIMATION,
        1000 / Math.max(1, this.playing ? this.speed() : 4),
      );
      this.lastTick = tick;
      changed = true;
    }
    // Recording ahead changes the length; refresh it a few times a second, not every frame
    const length = this.race.length();
    if (length !== this.lastLength && (this.race.lengthKnown() || now - this.lastRefresh > 200)) {
      this.lastLength = length;
      this.lastRefresh = now;
      changed = true;
    }
    if (changed) this.version.update((v) => v + 1);
  }
}

/** A plain animation frame loop for views without a player (the benchmark chart) */
export class FrameLoop implements FrameSource {
  private frame = 0;
  private lastTime = 0;
  private readonly listeners: (() => void)[] = [];

  constructor(private readonly tick: (seconds: number) => void) {}

  onFrame(listener: () => void): () => void {
    this.listeners.push(listener);
    return () => {
      const i = this.listeners.indexOf(listener);
      if (i >= 0) this.listeners.splice(i, 1);
    };
  }

  start(): void {
    if (this.frame) return;
    this.lastTime = performance.now();
    const loop = (now: number): void => {
      const seconds = Math.min(0.25, (now - this.lastTime) / 1000);
      this.lastTime = now;
      this.tick(seconds);
      for (const listener of this.listeners) listener();
      this.frame = requestAnimationFrame(loop);
    };
    this.frame = requestAnimationFrame(loop);
  }

  stop(): void {
    cancelAnimationFrame(this.frame);
    this.frame = 0;
  }
}

/** "1st", "2nd", "3rd", "4th" */
export function ordinal(place: number): string {
  return place === 1 ? '1st' : place === 2 ? '2nd' : place === 3 ? '3rd' : `${place}th`;
}
