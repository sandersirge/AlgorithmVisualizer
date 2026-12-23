import {
  ChangeDetectionStrategy,
  Component,
  DestroyRef,
  ElementRef,
  afterNextRender,
  computed,
  inject,
  input,
  signal,
  viewChild,
} from '@angular/core';
import { Player } from '../core/player';
import { MediaIcon } from './media-icon';
import { RunController } from './run-controller';
import {
  DRAG_DISTANCE,
  SNAP_DISTANCE,
  TimelineIndex,
  hoverText,
  layout,
  position,
  snap,
  stepAt,
} from './timeline';

const LOG_MIN = Math.log(Player.MIN_SPEED);
const LOG_MAX = Math.log(Player.MAX_SPEED);
/** Width of the browsers' slider thumb: its centre is half of it inside the ends of the input */
const THUMB = 16;
/** Fingers are less exact than a mouse */
const TOUCH_SNAP_DISTANCE = 2 * SNAP_DISTANCE;

/**
 * Play, pause, step (one event or a whole coarse step), speed and the step slider. The slider is the
 * browser's own; its marks (where whole steps start, breakpoint hits: see timeline.ts) are drawn around it
 * and take no input.
 */
@Component({
  selector: 'app-playback-bar',
  changeDetection: ChangeDetectionStrategy.OnPush,
  imports: [MediaIcon],
  template: `
    @let c = ctrl();
    <div class="row">
      <div class="buttons">
        <button title="Restart (Home)" aria-label="Restart" (click)="c.restart()">
          <app-media-icon icon="start" />
        </button>
        @if (unit()) {
          <button
            [title]="'Back one ' + unit() + ' (Shift+←)'"
            [attr.aria-label]="'Back one ' + unit()"
            (click)="c.stepUnitBack()"
          >
            <app-media-icon icon="unitBack" />
          </button>
        }
        <button title="Step back (←)" aria-label="Step back" (click)="c.stepBack()">
          <app-media-icon icon="back" />
        </button>
        <button
          class="play primary"
          [class.playing]="playing()"
          title="Play / pause (Space)"
          [attr.aria-label]="playing() ? 'Pause' : 'Play'"
          (click)="c.togglePlay()"
        >
          <app-media-icon [icon]="playing() ? 'pause' : 'play'" />
          <span aria-hidden="true">{{ playing() ? 'Pause' : 'Play' }}</span>
        </button>
        <button title="Step forward (→)" aria-label="Step forward" (click)="c.stepForward()">
          <app-media-icon icon="forward" />
        </button>
        @if (unit()) {
          <button
            [title]="'Forward one ' + unit() + ' (Shift+→)'"
            [attr.aria-label]="'Forward one ' + unit()"
            (click)="c.stepUnitForward()"
          >
            <app-media-icon icon="unitForward" />
          </button>
        }
        <button title="Jump to the end (End)" aria-label="Jump to the end" (click)="c.toEnd()">
          <app-media-icon icon="end" />
        </button>
      </div>
      <label class="speed" title="Steps per second (+ / -)">
        <input
          type="range"
          min="0"
          max="1000"
          [value]="speedPosition()"
          aria-label="Speed"
          [attr.aria-valuetext]="speedWords()"
          (input)="setSpeed($any($event.target).valueAsNumber)"
        />
        <span>{{ speedText() }}</span>
      </label>
    </div>
    <div class="scrub">
      <div
        #track
        class="track"
        (pointerdown)="press($event)"
        (pointermove)="move($event)"
        (pointerup)="release($event)"
        (pointerleave)="leave()"
        (pointercancel)="leave()"
      >
        <input
          type="range"
          min="0"
          [max]="total()"
          [value]="cursor()"
          (input)="seek($any($event.target))"
          (click)="click($any($event.target))"
          aria-label="Step"
          [attr.aria-valuetext]="
            'step ' + cursor() + ' of ' + total() + (finished() ? '' : ' so far')
          "
        />
        <svg class="marks" aria-hidden="true">
          <path class="ticks" [attr.d]="tickPath()" />
          <path class="breakpoints" [attr.d]="breakpointPath()" />
        </svg>
        @if (tooltip(); as tip) {
          <div
            class="tip"
            aria-hidden="true"
            [style.left.%]="tip.percent"
            [style.transform]="'translateX(-' + tip.percent + '%)'"
          >
            <div>{{ tip.title }}</div>
            @if (tip.detail) {
              <div class="detail">{{ tip.detail }}</div>
            }
          </div>
        }
      </div>
      <span class="step">step {{ cursor() }} / {{ total() }}{{ finished() ? '' : '+' }}</span>
    </div>
  `,
  styleUrl: './playback-bar.scss',
})
export class PlaybackBar {
  readonly ctrl = input.required<RunController<unknown>>();
  /** What one coarse step is ("pass", "merge", ...); empty = no coarse step buttons */
  readonly unit = input<string>('');

  protected readonly playing = computed(() => {
    this.ctrl().version();
    return this.ctrl().player.playing;
  });
  protected readonly cursor = computed(() => {
    this.ctrl().version();
    return this.ctrl().player.cursor;
  });
  protected readonly total = computed(() => {
    this.ctrl().version();
    return this.ctrl().player.recorded;
  });
  protected readonly finished = computed(() => {
    this.ctrl().version();
    return this.ctrl().player.finished;
  });
  protected readonly speedPosition = computed(
    () => ((Math.log(this.ctrl().speed()) - LOG_MIN) / (LOG_MAX - LOG_MIN)) * 1000,
  );
  protected readonly speedText = computed(() => {
    const s = this.ctrl().speed();
    return `${s < 10 ? s.toFixed(1) : Math.round(s)} steps/s`;
  });

  /** The speed for screen readers: "2.5 steps per second" */
  protected readonly speedWords = computed(() =>
    this.speedText().replace('steps/s', 'steps per second'),
  );

  // The marks on the step slider -----------------------------------------------------------------

  private readonly track = viewChild.required<ElementRef<HTMLElement>>('track');
  private readonly index = new TimelineIndex();
  private readonly trackWidth = signal(0);
  /** From the thumb's position at step 0 to the one at the last step */
  private readonly width = computed(() => this.trackWidth() - THUMB);
  /** Reads the newly recorded steps; changes only when the marks may, not with every step played */
  private readonly revision = computed(() => {
    this.ctrl().version();
    this.index.update(this.ctrl().player, this.ctrl().breakpoints());
    return this.index.revision;
  });
  private readonly marks = computed(() => {
    this.revision();
    return layout(this.index.starts, this.index.breaks, this.total(), this.width());
  });
  protected readonly tickPath = computed(() =>
    this.marks()
      .ticks.map((step) => `M${Math.floor(this.pixel(step)) + 0.5} 22v5`)
      .join(''),
  );
  protected readonly breakpointPath = computed(() =>
    this.marks()
      .breakpoints.map((step) => `M${this.pixel(step).toFixed(1)} 8l-4.5 -7.5h9z`)
      .join(''),
  );

  /** The pointer over the slider: its x from step 0, and how near a breakpoint mark attracts it */
  private readonly pointer = signal<{ x: number; snap: number } | null>(null);
  /** The mark a press went to, until it turns into a drag */
  private snapped: number | null = null;
  private pressX = 0;

  /** The step a click would go to, in words */
  protected readonly tooltip = computed(() => {
    const at = this.pointer();
    const total = this.total();
    const width = this.width();
    if (!at || total === 0 || width <= 0) return null;
    this.revision();
    const mark = at.snap > 0 ? snap(at.x, this.marks().breakpoints, total, width, at.snap) : null;
    const step = mark ?? stepAt(at.x, total, width);
    const line = step > 0 ? this.ctrl().player.lineAt(step - 1) : -1;
    const code = this.ctrl().pseudocode()[line] ?? '';
    // Moved left by its share of the way, the tooltip never leaves the slider's ends
    const share = (at.x + THUMB / 2) / this.trackWidth();
    return {
      ...hoverText(step, this.index.starts, this.unit(), line, code, this.index.isBreak(step)),
      percent: Math.min(1, Math.max(0, share)) * 100,
    };
  });

  constructor() {
    const destroyed = inject(DestroyRef);
    afterNextRender(() => {
      const element = this.track().nativeElement;
      this.trackWidth.set(element.clientWidth);
      if (typeof ResizeObserver === 'undefined') return;
      const observer = new ResizeObserver(() => this.trackWidth.set(element.clientWidth));
      observer.observe(element);
      destroyed.onDestroy(() => observer.disconnect());
    });
  }

  private pixel(step: number): number {
    return THUMB / 2 + position(step, this.total(), this.width());
  }

  private pointerX(e: PointerEvent): number {
    return e.clientX - this.track().nativeElement.getBoundingClientRect().left - THUMB / 2;
  }

  protected press(e: PointerEvent): void {
    if (e.button !== 0) return;
    const distance = e.pointerType === 'touch' ? TOUCH_SNAP_DISTANCE : SNAP_DISTANCE;
    this.pressX = this.pointerX(e);
    this.snapped = snap(
      this.pressX,
      this.marks().breakpoints,
      this.total(),
      this.width(),
      distance,
    );
    this.pointer.set({ x: this.pressX, snap: distance });
  }

  protected move(e: PointerEvent): void {
    const x = this.pointerX(e);
    const down = e.buttons !== 0;
    if (Math.abs(x - this.pressX) > DRAG_DISTANCE) this.snapped = null;
    // A drag never snaps, so its tooltip does not either
    this.pointer.set({ x, snap: down && this.snapped === null ? 0 : SNAP_DISTANCE });
  }

  protected release(e: PointerEvent): void {
    if (e.pointerType === 'touch') this.pointer.set(null);
  }

  protected leave(): void {
    this.pointer.set(null);
    this.snapped = null;
  }

  protected seek(slider: HTMLInputElement): void {
    if (this.snapped !== null) slider.value = String(this.snapped);
    this.ctrl().seek(slider.valueAsNumber);
  }

  /** The end of a press that did not become a drag (it may not have moved the slider at all) */
  protected click(slider: HTMLInputElement): void {
    if (this.snapped === null) return;
    this.seek(slider);
    this.snapped = null;
  }

  protected setSpeed(position: number): void {
    this.ctrl().setSpeed(Math.exp(LOG_MIN + (position / 1000) * (LOG_MAX - LOG_MIN)));
  }
}
