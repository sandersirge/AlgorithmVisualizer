import { computed, signal } from '@angular/core';
import { CallSignature, formatCall } from '../core/call-stack';
import { Event, EventType } from '../core/event';
import { Player, StateOps } from '../core/player';
import { Rng } from '../core/random';
import { THEME } from './theme';
import { controlKey } from './keys';

/** The sentence above the drawing that says what the current step does; parts can have a colour */
export interface CaptionPart {
  text: string;
  colour?: string;
}
export type Caption = CaptionPart[];

export function captionText(caption: Caption): string {
  return caption.map((p) => p.text).join('');
}

export interface QuizQuestion {
  cursor: number;
  options: string[];
  correct: number;
  wrong: boolean[];
}

const PREFETCH_PER_FRAME = 4000;
/** Longest animation of one step (ms); faster playback shortens it to the time between steps */
const MAX_STEP_ANIMATION = 320;

/**
 * Everything a tab shares about the current run: the player, playback driven by
 * requestAnimationFrame, breakpoints, coarse steps and the quiz. `version` changes whenever what is
 * shown changes, so computed signals and the canvas can follow it.
 */
export class RunController<S> {
  readonly player: Player<S>;
  /** Bumped when the shown step, the playing state or the run changes */
  readonly version = signal(0);
  /** Bumped when a new run is loaded */
  readonly runId = signal(0);
  readonly breakpoints = signal<boolean[]>([]);
  readonly quizOn = signal(false);
  readonly quizRight = signal(0);
  readonly quizAsked = signal(0);

  /** performance.now() of the last step change, and whether it went forward */
  stepChangedAt = 0;
  lastStepForward = true;
  /** How long the current step's animation takes (ms) */
  stepDuration = MAX_STEP_ANIMATION;

  private frame = 0;
  private lastTime = 0;
  private lastCursor = 0;
  private lastPlayerVersion = -1;
  private lastRecorded = -1;
  private lastRefresh = 0;
  private question: QuizQuestion | null = null;
  private resumeAfterQuiz = false;
  private readonly listeners: (() => void)[] = [];

  /** What an event does in a few words (the quiz questions); empty = playback never stops there */
  describe: (e: Event) => string = () => '';
  pseudocode: () => readonly string[] = () => [];
  callSignatures: () => readonly CallSignature[] = () => [];
  nodeName: (node: number) => string = (node) => String(node);

  constructor(ops: StateOps<S>) {
    this.player = new Player(ops);
  }

  readonly speed = signal(20);

  /** Runs `listener` on every animation frame (the canvases redraw) */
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
      const wasPlaying = this.player.playing;
      this.player.update(seconds);
      if (wasPlaying && this.player.waitingAtGate()) this.resumeAfterQuiz = true;
      this.player.prefetch(PREFETCH_PER_FRAME);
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

  /** Call after changing the player outside the frame loop */
  sync(now = performance.now()): void {
    const cursor = this.player.cursor;
    if (cursor !== this.lastCursor) {
      this.lastStepForward = cursor > this.lastCursor;
      // Animate only single steps; jumps (seeks, coarse steps) land at once
      this.stepChangedAt = Math.abs(cursor - this.lastCursor) === 1 ? now : -1e9;
      this.stepDuration = Math.min(
        MAX_STEP_ANIMATION,
        1000 / Math.max(1, this.player.playing ? this.player.speed : 4),
      );
      this.lastCursor = cursor;
    }
    // Recording ahead changes the step count; refresh it a few times a second, not every frame
    const recordedChanged =
      this.player.recorded !== this.lastRecorded &&
      (this.player.finished || now - this.lastRefresh > 200);
    if (this.player.version !== this.lastPlayerVersion || recordedChanged) {
      this.lastPlayerVersion = this.player.version;
      this.lastRecorded = this.player.recorded;
      this.lastRefresh = now;
      this.version.update((v) => v + 1);
    }
  }

  /** 0..1: how far the current step's animation is */
  stepProgress(now = performance.now()): number {
    if (this.stepDuration < 30) return 1; // too fast to animate
    return Math.min(1, (now - this.stepChangedAt) / this.stepDuration);
  }

  load(initial: S, run: Iterator<Event> | null): void {
    this.player.load(initial, run);
    this.player.setSpeed(this.speed());
    const lines = this.pseudocode().length;
    if (this.breakpoints().length !== lines) this.breakpoints.set(new Array(lines).fill(false));
    this.player.setBreakpoints(this.breakpoints());
    this.applyQuizGate();
    this.lastCursor = 0;
    this.stepChangedAt = -1e9;
    this.runId.update((v) => v + 1);
    this.sync();
  }

  // Playback ------------------------------------------------------------------------------------

  togglePlay(): void {
    this.player.togglePlay();
    this.sync();
  }
  stepForward(): void {
    this.player.pause();
    this.player.stepForward();
    this.player.holdAtGate(); // ask the next question now, not on the next click
    this.sync();
  }
  stepBack(): void {
    this.player.pause();
    this.player.stepBack();
    this.sync();
  }
  stepUnitForward(): void {
    this.player.pause();
    this.player.stepUnitForward();
    this.player.holdAtGate();
    this.sync();
  }
  stepUnitBack(): void {
    this.player.pause();
    this.player.stepUnitBack();
    this.sync();
  }
  restart(): void {
    this.player.restart();
    this.sync();
  }
  toEnd(): void {
    this.player.toEnd();
    this.sync();
  }
  seek(step: number): void {
    this.player.seek(step);
    this.player.holdAtGate();
    this.sync();
  }
  setSpeed(stepsPerSecond: number): void {
    this.player.setSpeed(stepsPerSecond);
    this.speed.set(this.player.speed);
  }

  toggleBreakpoint(line: number): void {
    const lines = [...this.breakpoints()];
    lines[line] = !lines[line];
    this.breakpoints.set(lines);
    this.player.setBreakpoints(lines);
  }
  clearBreakpoints(): void {
    this.breakpoints.set(new Array(this.breakpoints().length).fill(false));
    this.player.setBreakpoints(this.breakpoints());
  }

  /** Keyboard shortcuts shared by the tabs. Returns true when the key was used. */
  key(e: KeyboardEvent): boolean {
    if (controlKey(e)) return false; // the focused control handles it (see controlKey)
    if (this.player.waitingAtGate() && e.key >= '1' && e.key <= '4') {
      this.answer(Number(e.key) - 1);
      return true;
    }
    switch (e.key) {
      case ' ':
        this.togglePlay();
        return true;
      case 'ArrowRight':
        if (e.shiftKey) this.stepUnitForward();
        else this.stepForward();
        return true;
      case 'ArrowLeft':
        if (e.shiftKey) this.stepUnitBack();
        else this.stepBack();
        return true;
      case 'Home':
        this.restart();
        return true;
      case 'End':
        this.toEnd();
        return true;
      case '+':
      case '=':
        this.setSpeed(this.player.speed * 1.5);
        return true;
      case '-':
        this.setSpeed(this.player.speed / 1.5);
        return true;
    }
    return false;
  }

  // Call stack ----------------------------------------------------------------------------------

  callText(frame: { kind: number; args: [number, number, number] }): string {
    const signature = this.callSignatures()[frame.kind];
    return signature ? formatCall(signature, frame, this.nodeName) : '?';
  }

  /** The caption of a Call or Return event (the state is the one after the event) */
  callCaption(e: Event, depth: number): Caption {
    const call = this.callText({ kind: e.value, args: [e.a, e.b, e.c] });
    if (e.type === EventType.Call) {
      return [
        { text: 'Call ' },
        { text: call, colour: THEME.compare },
        { text: `   depth ${depth}`, colour: THEME.muted },
      ];
    }
    return [
      { text: 'Return from ' },
      { text: call, colour: THEME.sorted },
      {
        text: depth === 0 ? '   back at the top' : `   back to depth ${depth}`,
        colour: THEME.muted,
      },
    ];
  }

  // Quiz ----------------------------------------------------------------------------------------

  setQuiz(on: boolean): void {
    this.quizOn.set(on);
    this.quizRight.set(0);
    this.quizAsked.set(0);
    this.applyQuizGate();
    this.sync();
  }

  private applyQuizGate(): void {
    this.player.setGate(this.quizOn() ? (e) => this.describe(e) !== '' : null);
    this.question = null;
    this.resumeAfterQuiz = false;
    this.player.holdAtGate();
  }

  /** The question for the held-back event, or null when playback is not waiting at one */
  currentQuestion(): QuizQuestion | null {
    if (!this.quizOn() || !this.player.waitingAtGate()) return null;
    const cursor = this.player.cursor;
    if (this.question?.cursor === cursor) return this.question;
    this.player.prefetch(400);
    const next = this.player.eventAt(cursor);
    const right = this.describe(next);
    const same: string[] = [];
    const other: string[] = [];
    const from = Math.max(0, cursor - 400);
    const to = Math.min(this.player.recorded, cursor + 400);
    for (let k = from; k < to; k++) {
      if (k === cursor) continue;
      const e = this.player.eventAt(k);
      const text = this.describe(e);
      if (!text || text === right) continue;
      const list = e.type === next.type ? same : other;
      if (!list.includes(text)) list.push(text);
    }
    const rng = new Rng(BigInt(cursor) * 2654435761n + 17n);
    rng.shuffle(same);
    rng.shuffle(other);
    const options = [right, ...[...same, ...other].slice(0, 3)];
    rng.shuffle(options);
    this.question = {
      cursor,
      options,
      correct: options.indexOf(right),
      wrong: options.map(() => false),
    };
    if (options.length < 2) {
      this.player.openGate();
      this.question = null;
    }
    return this.question;
  }

  answer(choice: number, counts = true): void {
    const q = this.currentQuestion();
    if (!q) return;
    if (choice !== q.correct) {
      if (counts && !q.wrong.includes(true)) this.quizAsked.update((v) => v + 1);
      q.wrong = q.wrong.map((w, i) => w || i === choice);
      this.version.update((v) => v + 1);
      return;
    }
    if (counts && !q.wrong.includes(true)) {
      this.quizAsked.update((v) => v + 1);
      this.quizRight.update((v) => v + 1);
    }
    this.question = null;
    this.player.openGate();
    this.player.stepForward();
    if (this.resumeAfterQuiz && !this.player.atEnd()) this.player.play();
    this.resumeAfterQuiz = false;
    this.sync();
  }

  /** The run as text, one line per step, as the desktop app's step log */
  stepLog(title: string, caption: () => Caption, maxSteps = 100_000): string {
    const shown = this.player.cursor;
    const playing = this.player.playing;
    this.player.pause();
    const lines = this.pseudocode();
    this.player.seek(0);
    let log = `${title}\n${'0'.padStart(7)}  ${captionText(caption())}\n`;
    let step = 1;
    for (; step <= maxSteps; step++) {
      this.player.seek(step);
      if (this.player.cursor < step) break;
      const e = this.player.current()!;
      let where = ' '.repeat(43);
      if (e.line >= 0 && e.line < lines.length) {
        where = `line ${String(e.line + 1).padEnd(3)} ${lines[e.line].trim().padEnd(34)}`;
      }
      log += `${String(step).padStart(7)}  ${where}  ${captionText(caption())}\n`;
    }
    this.player.prefetch(1);
    log +=
      step > maxSteps && !this.player.atEnd()
        ? `(stopped after ${maxSteps} steps; the run goes on)\n`
        : `(the run ends after ${step - 1} steps)\n`;
    this.player.seek(shown);
    if (playing) this.player.play();
    this.sync();
    return log;
  }
}

/** A computed signal that is recomputed whenever the controller's state changes */
export function follow<S, T>(controller: RunController<S>, fn: () => T) {
  return computed(() => {
    controller.version();
    return fn();
  });
}
