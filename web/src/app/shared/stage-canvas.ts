import {
  ChangeDetectionStrategy,
  Component,
  ElementRef,
  OnDestroy,
  afterNextRender,
  computed,
  effect,
  input,
  signal,
  viewChild,
} from '@angular/core';
import { FrameSource } from './race-controller';
import { Caption } from './run-controller';
import { onThemeChange } from './theme';

/** At most one live announcement per this many ms (screen readers queue them all otherwise) */
const ANNOUNCE_EVERY = 1500;

export type DrawFn = (ctx: CanvasRenderingContext2D, width: number, height: number) => void;

/**
 * A canvas that fills its box, is sharp on high-DPI screens and redraws on every animation frame of
 * the run controller (and when resized or the theme changes).
 *
 * For screen readers it is an image named by `label` and the current caption, and the caption is
 * also spoken through a polite live region, throttled so playing does not flood the queue. Only one
 * stage canvas is on screen per view, so there is one live region per page.
 */
@Component({
  selector: 'app-stage-canvas',
  changeDetection: ChangeDetectionStrategy.OnPush,
  template: `<canvas #canvas role="img" [attr.aria-label]="ariaLabel()"></canvas>
    <div class="sr-only" aria-live="polite" aria-atomic="true">{{ announced() }}</div>`,
  styles: `
    :host {
      display: block;
      position: relative;
      min-height: 0;
      min-width: 0;
    }
    canvas {
      position: absolute;
      inset: 0;
      width: 100%;
      height: 100%;
      touch-action: none;
    }
    .sr-only {
      position: absolute;
      width: 1px;
      height: 1px;
      overflow: hidden;
      clip-path: inset(50%);
      white-space: nowrap;
    }
  `,
})
export class StageCanvas implements OnDestroy {
  readonly draw = input.required<DrawFn>();
  readonly ctrl = input.required<FrameSource>();
  /** What the drawing shows, for screen readers ("Sorting: the array as bars") */
  readonly label = input('');
  /** The current step's caption: read with the label, and announced when it changes */
  readonly caption = input<Caption | string | null>(null);
  protected readonly captionText = computed(() => {
    const c = this.caption();
    if (!c) return '';
    return (typeof c === 'string' ? c : c.map((p) => p.text).join('')).replace(/\s+/g, ' ').trim();
  });
  protected readonly ariaLabel = computed(() =>
    [this.label(), this.captionText()].filter((t) => t).join('. '),
  );
  protected readonly announced = signal('');
  private lastAnnounce = 0;
  private announceTimer: ReturnType<typeof setTimeout> | null = null;
  private unsubscribeTheme: (() => void) | null = null;
  private readonly canvasRef = viewChild.required<ElementRef<HTMLCanvasElement>>('canvas');
  private unsubscribe: (() => void) | null = null;
  private observer: ResizeObserver | null = null;
  private width = 0;
  private height = 0;

  constructor() {
    // Announce caption changes: the first at once, then at most one per ANNOUNCE_EVERY, and the
    // latest one when the steps stop (a trailing update)
    effect(() => {
      const text = this.captionText();
      if (this.announceTimer) return;
      const wait = this.lastAnnounce + ANNOUNCE_EVERY - performance.now();
      if (wait <= 0) this.announce(text);
      else this.announceTimer = setTimeout(() => this.announce(this.captionText()), wait);
    });
    this.unsubscribeTheme = onThemeChange(() => this.render());
    afterNextRender(() => {
      const canvas = this.canvasRef().nativeElement;
      this.observer = new ResizeObserver(() => this.resize());
      this.observer.observe(canvas);
      this.resize();
      this.unsubscribe = this.ctrl().onFrame(() => this.render());
    });
  }

  get element(): HTMLCanvasElement {
    return this.canvasRef().nativeElement;
  }

  private announce(text: string): void {
    this.announceTimer = null;
    this.lastAnnounce = performance.now();
    this.announced.set(text);
  }

  ngOnDestroy(): void {
    if (this.announceTimer) clearTimeout(this.announceTimer);
    this.unsubscribeTheme?.();
    this.unsubscribe?.();
    this.observer?.disconnect();
  }

  private resize(): void {
    const canvas = this.canvasRef().nativeElement;
    const rect = canvas.getBoundingClientRect();
    const dpr = window.devicePixelRatio || 1;
    this.width = rect.width;
    this.height = rect.height;
    canvas.width = Math.max(1, Math.round(rect.width * dpr));
    canvas.height = Math.max(1, Math.round(rect.height * dpr));
    this.render();
  }

  render(): void {
    if (!this.width) return;
    const canvas = this.canvasRef().nativeElement;
    const ctx = canvas.getContext('2d');
    if (!ctx || this.width === 0) return;
    const dpr = canvas.width / this.width;
    ctx.setTransform(dpr, 0, 0, dpr, 0, 0);
    this.draw()(ctx, this.width, this.height);
  }
}
