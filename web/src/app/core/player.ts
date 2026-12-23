import { Event, EventLog } from './event';

export interface StateOps<S> {
  apply(state: S, e: Event): void;
  undo(state: S, e: Event): void;
  clone(state: S): S;
}

interface Keyframe<S> {
  step: number;
  state: S;
}

/**
 * Plays an algorithm's events on a visual state, as the desktop app's Player (inc/core/player.hpp):
 * step forward and back, jump to any recorded step, play at a speed in steps per second. Events are
 * pulled from the generator only when needed (or by prefetch) and recorded, so stepping back undoes
 * recorded events. Keyframes (copies of the state at regular steps) make long seeks quick.
 */
export class Player<S> {
  static readonly DEFAULT_LIMIT = 1_000_000;
  static readonly MIN_SPEED = 0.5;
  static readonly MAX_SPEED = 20_000;
  static readonly FIRST_KEYFRAME_SPACING = 1024;
  static readonly MAX_KEYFRAMES = 48;

  private generator: Iterator<Event> | null = null;
  private stateValue!: S;
  private readonly log = new EventLog();
  private keyframes: Keyframe<S>[] = [];
  private keyframeSpacing = Player.FIRST_KEYFRAME_SPACING;
  private cursorValue = 0;
  private limit = Player.DEFAULT_LIMIT;
  private finishedValue = true;
  private limitReachedValue = false;
  private playingValue = false;
  private speedValue = 20;
  private accumulator = 0;
  private breakpointLines: boolean[] = [];
  private breakCursor = -1;
  private gate: ((e: Event) => boolean) | null = null;
  private gatedAt = -1;
  private gateOpenAt = -1;
  /** Counts the runs loaded, so what is kept per run (the step slider's marks) knows when to start over */
  runs = 0;
  /** Bumped on every change, so views can tell when to redraw */
  version = 0;

  constructor(private readonly ops: StateOps<S>) {}

  load(initial: S, generator: Iterator<Event> | null, limit = Player.DEFAULT_LIMIT): void {
    this.generator = generator;
    this.stateValue = initial;
    this.keyframes = [{ step: 0, state: this.ops.clone(initial) }];
    this.keyframeSpacing = Player.FIRST_KEYFRAME_SPACING;
    this.log.clear();
    this.cursorValue = 0;
    this.limit = limit;
    this.finishedValue = generator === null;
    this.limitReachedValue = false;
    this.playingValue = false;
    this.accumulator = 0;
    this.breakCursor = -1;
    this.gatedAt = -1;
    this.gateOpenAt = -1;
    this.runs++;
    this.version++;
  }

  get state(): S {
    return this.stateValue;
  }
  get cursor(): number {
    return this.cursorValue;
  }
  get recorded(): number {
    return this.log.length;
  }
  get finished(): boolean {
    return this.finishedValue;
  }
  get limitReached(): boolean {
    return this.limitReachedValue;
  }
  get playing(): boolean {
    return this.playingValue;
  }
  get speed(): number {
    return this.speedValue;
  }
  atEnd(): boolean {
    return this.finishedValue && this.cursorValue === this.log.length;
  }

  /** The last applied event, or null at step 0 */
  current(): Event | null {
    return this.cursorValue === 0 ? null : this.log.at(this.cursorValue - 1);
  }
  /** The event the next stepForward would apply, or null at the end */
  peek(): Event | null {
    return this.hasNext() ? this.log.at(this.cursorValue) : null;
  }
  eventAt(index: number): Event {
    return this.log.at(index);
  }
  lineAt(index: number): number {
    return this.log.line(index);
  }
  beginsAt(index: number): boolean {
    return this.log.begins(index);
  }

  stepForward(): boolean {
    if (this.holdAtGate()) {
      this.pause();
      return false;
    }
    return this.advance();
  }

  stepBack(): boolean {
    if (this.cursorValue === 0) return false;
    this.cursorValue--;
    this.ops.undo(this.stateValue, this.log.at(this.cursorValue));
    this.version++;
    return true;
  }

  /** From the start of one larger step (Event.begins) to the start of the next */
  stepUnitForward(): boolean {
    if (!this.stepForward()) return false;
    while (this.hasNext() && !this.log.begins(this.cursorValue)) {
      if (!this.stepForward()) break;
    }
    return true;
  }

  stepUnitBack(): boolean {
    if (!this.stepBack()) return false;
    while (this.cursorValue > 0 && !this.log.begins(this.cursorValue)) this.stepBack();
    return true;
  }

  // Quiz gate: holds stepForward and playing before each event it returns true for
  setGate(gate: ((e: Event) => boolean) | null): void {
    this.gate = gate;
    this.gatedAt = -1;
    this.gateOpenAt = -1;
  }
  holdAtGate(): boolean {
    if (
      this.gate &&
      this.gateOpenAt !== this.cursorValue &&
      this.hasNext() &&
      this.gate(this.log.at(this.cursorValue))
    ) {
      this.gatedAt = this.cursorValue;
      return true;
    }
    return false;
  }
  waitingAtGate(): boolean {
    return (
      this.gate !== null && this.gatedAt === this.cursorValue && this.cursorValue < this.log.length
    );
  }
  openGate(): void {
    this.gateOpenAt = this.cursorValue;
  }

  setBreakpoints(lines: boolean[]): void {
    this.breakpointLines = lines;
  }
  atBreakpoint(): boolean {
    return (
      !this.playingValue &&
      this.breakCursor === this.cursorValue &&
      this.cursorValue > 0 &&
      this.onBreakpoint(this.log.line(this.cursorValue - 1))
    );
  }

  /** Goes to the state after `step` events (pulls more if needed; stops at the end) */
  seek(step: number): void {
    let best: Keyframe<S> | null = null;
    for (const k of this.keyframes) if (k.step <= step) best = k;
    const distance = Math.abs(this.cursorValue - step);
    if (best && step - best.step < distance && best.step !== this.cursorValue) {
      this.stateValue = this.ops.clone(best.state);
      this.cursorValue = best.step;
    }
    while (this.cursorValue > step && this.stepBack()) {
      /* undo */
    }
    while (this.cursorValue < step && this.advance()) {
      /* apply */
    }
    this.version++;
  }

  restart(): void {
    this.pause();
    this.seek(0);
  }

  toEnd(): void {
    this.pause();
    while (this.pull()) {
      /* record all */
    }
    this.seek(this.log.length);
    this.gatedAt = -1;
  }

  prefetch(budget: number): number {
    let pulled = 0;
    while (pulled < budget && this.pull()) pulled++;
    return pulled;
  }

  play(): void {
    if (this.atEnd()) this.restart();
    this.playingValue = true;
    this.version++;
  }
  pause(): void {
    this.playingValue = false;
    this.accumulator = 0;
    this.version++;
  }
  togglePlay(): void {
    if (this.playingValue) this.pause();
    else this.play();
  }
  setSpeed(stepsPerSecond: number): void {
    this.speedValue = Math.min(Math.max(stepsPerSecond, Player.MIN_SPEED), Player.MAX_SPEED);
  }

  /** Advances by speed * seconds steps while playing; pauses at the end or at a breakpoint */
  update(seconds: number): void {
    if (!this.playingValue) return;
    this.accumulator += seconds * this.speedValue;
    this.accumulator = Math.min(this.accumulator, Math.max(1, this.speedValue));
    while (this.accumulator >= 1) {
      this.accumulator -= 1;
      if (!this.stepForward()) {
        this.pause();
        return;
      }
      if (this.onBreakpoint(this.log.line(this.cursorValue - 1))) {
        this.pause();
        this.breakCursor = this.cursorValue;
        return;
      }
    }
  }

  /** How far between this step and the next playback is (0..1), for smooth animation */
  get fraction(): number {
    return this.playingValue ? Math.min(1, this.accumulator) : 0;
  }

  private advance(): boolean {
    if (this.cursorValue === this.log.length && !this.pull()) return false;
    this.ops.apply(this.stateValue, this.log.at(this.cursorValue));
    this.cursorValue++;
    if (
      this.cursorValue % this.keyframeSpacing === 0 &&
      this.cursorValue > this.keyframes[this.keyframes.length - 1].step
    ) {
      this.addKeyframe();
    }
    this.version++;
    return true;
  }

  private hasNext(): boolean {
    return this.cursorValue < this.log.length || this.pull();
  }

  private addKeyframe(): void {
    if (this.keyframes.length >= Player.MAX_KEYFRAMES) {
      this.keyframeSpacing *= 2;
      this.keyframes = this.keyframes.filter((k) => k.step % this.keyframeSpacing === 0);
      if (this.cursorValue % this.keyframeSpacing !== 0) return;
    }
    this.keyframes.push({ step: this.cursorValue, state: this.ops.clone(this.stateValue) });
  }

  private onBreakpoint(line: number): boolean {
    return line >= 0 && line < this.breakpointLines.length && this.breakpointLines[line];
  }

  private pull(): boolean {
    if (this.finishedValue || !this.generator) return false;
    if (this.log.length >= this.limit) {
      this.finishedValue = true;
      this.limitReachedValue = !this.generator.next().done;
      return false;
    }
    const next = this.generator.next();
    if (next.done) {
      this.finishedValue = true;
      return false;
    }
    this.log.push(next.value);
    return true;
  }
}
