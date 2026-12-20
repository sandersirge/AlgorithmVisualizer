import {
  ChangeDetectionStrategy,
  Component,
  DestroyRef,
  ElementRef,
  computed,
  effect,
  inject,
  signal,
} from '@angular/core';
import { Settings, urlOptions } from './settings';
import {
  StatusInfo,
  StatusItem,
  StatusState,
  fit,
  lookText,
  notice,
  noticeAlpha,
  noticeIsError,
  noticePath,
  notify,
  pillText,
  recordingFrames,
  sizeText,
  speedText,
  stateLabel,
  statusInfo,
  statusSource,
  stepText,
} from './status-bar';
import { changeView, currentView, font, themeVersion } from './theme';

/** The setting app.status_bar (on by default; ?app.status_bar=off turns it off for this visit) */
export function statusBarSetting(): boolean {
  const url = urlOptions().get('app.status_bar') ?? urlOptions().get('status_bar');
  if (url === 'off' || url === 'false') return false;
  if (url === 'on' || url === 'true') return true;
  return Settings.shared.getBool('app.status_bar', true);
}

/** The pill's colour per state, as the desktop app's (src/gui/app_status.cpp) */
const PILL_COLOUR: Record<StatusState, string> = {
  playing: 'var(--success)',
  raceRunning: 'var(--success)',
  finished: 'var(--accent)',
  quiz: 'var(--accent)',
  benchmark: 'var(--accent)',
  editing: 'var(--warning)',
  recording: 'var(--swap-on-status)',
  raceFinished: 'var(--gold)',
  ready: 'var(--accent-2)',
  paused: 'var(--accent-2)',
  racePaused: 'var(--accent-2)',
};
const PULSES: ReadonlySet<StatusState> = new Set([
  'playing',
  'raceRunning',
  'recording',
  'benchmark',
]);

/**
 * The status bar along the bottom of the window (the desktop app's App::statusBar): the state pill, the
 * tab and algorithm, the step and speed, the input, the look and the last message. Fed by the active
 * page (provideStatus). Only the state pill is a live region, so playing does not flood screen readers.
 */
@Component({
  selector: 'app-status-bar',
  changeDetection: ChangeDetectionStrategy.OnPush,
  template: `
    <div class="left">
      <span class="pill" [style.--pill]="pillColour()" [class.pulse]="pulses()">
        <span class="dot" aria-hidden="true"></span>
        <span role="status">{{ label() }}</span>
        @if (pillExtra()) {
          <span aria-hidden="true">{{ pillExtra() }}</span>
        }
      </span>
      @if (shown().tab) {
        <span class="item muted">{{ info().tab }}</span>
      }
      @if (shown().algorithm) {
        <span class="item divided">{{ info().algorithm }}</span>
      }
    </div>
    <div class="middle">
      @if (shown().step) {
        <span class="item">{{ texts().step }}</span>
      }
      @if (shown().speed) {
        <button
          type="button"
          class="item muted"
          [class.divided]="shown().step"
          title="Change the speed (+ and - also work)"
          (click)="focusSpeed()"
        >
          {{ texts().speed }}
        </button>
      }
    </div>
    <div class="right">
      @if (shown().input) {
        <span class="item muted">{{ texts().input }}</span>
      }
      @if (shown().look) {
        <button
          type="button"
          class="item muted"
          [class.divided]="shown().input"
          title="Switch between the dark and light theme (View)"
          (click)="toggleTheme()"
        >
          {{ texts().look }}
        </button>
      }
      @if (shown().size) {
        <span class="item muted divided">{{ texts().size }}</span>
      }
      @if (shown().notice) {
        @if (path()) {
          <button
            type="button"
            class="item notice divided"
            [class.error]="error()"
            [style.opacity]="alpha()"
            title="Click to copy the path"
            (click)="copyPath()"
          >
            {{ texts().notice }}
          </button>
        } @else {
          <span class="item notice divided" [class.error]="error()" [style.opacity]="alpha()">{{
            texts().notice
          }}</span>
        }
      }
    </div>
  `,
  styles: `
    :host {
      display: flex;
      align-items: center;
      gap: var(--space-4);
      flex: 0 0 auto;
      /* Above the page's content (narrow windows scroll it under the bar) */
      position: relative;
      z-index: 10;
      height: calc(26px * var(--text-scale, 1));
      padding: 0 var(--space-3);
      background: var(--status-bar);
      border-top: var(--border-width) solid var(--border);
      font-size: var(--font-caption);
      line-height: 1;
      white-space: nowrap;
      overflow: hidden;
      color: var(--text);
    }
    .left,
    .middle,
    .right {
      display: flex;
      align-items: center;
      gap: var(--space-4);
      min-width: 0;
    }
    .middle {
      flex: 1;
      justify-content: center;
    }
    .right {
      justify-content: flex-end;
    }
    .item {
      position: relative;
    }
    .muted {
      color: var(--muted);
    }
    /* A thin rule between neighbouring items */
    .divided::before {
      content: '';
      position: absolute;
      left: calc(-1 * var(--space-4) / 2);
      top: -3px;
      bottom: -3px;
      border-left: var(--border-width) solid var(--border);
    }
    button.item {
      font: inherit;
      min-height: 0;
      padding: 0;
      background: none;
      border: none;
      border-radius: 0;
      cursor: pointer;
      transition: color var(--motion-fast) var(--ease-out);
    }
    button.item:hover:not(:disabled) {
      background: none;
      color: var(--text);
      text-decoration: underline;
    }
    .notice {
      max-width: 40vw;
      overflow: hidden;
      text-overflow: ellipsis;
      color: var(--accent);
      transition: opacity var(--motion-slow) var(--ease-out);
    }
    .notice.error {
      color: var(--swap-on-status);
    }
    .pill {
      display: inline-flex;
      align-items: center;
      gap: var(--space-2);
      padding: 2px var(--space-2);
      border-radius: 999px;
      color: var(--pill);
      background: color-mix(in srgb, var(--pill) 18%, var(--status-bar));
      border: var(--border-width) solid color-mix(in srgb, var(--pill) 45%, transparent);
    }
    .dot {
      width: 6px;
      height: 6px;
      border-radius: 50%;
      background: var(--pill);
    }
    /* The dot pulses while something runs; reduced motion stops it (styles.scss no-motion) */
    .pulse .dot {
      animation: pulse 1.6s ease-in-out infinite;
    }
    @keyframes pulse {
      50% {
        opacity: 0.55;
        box-shadow: 0 0 0 3px color-mix(in srgb, var(--pill) 30%, transparent);
      }
    }
  `,
})
export class StatusFooter {
  private readonly host = inject<ElementRef<HTMLElement>>(ElementRef);
  private readonly width = signal(1500);
  private readonly now = signal(performance.now());
  private readonly scale = signal(typeof devicePixelRatio === 'undefined' ? 1 : devicePixelRatio);

  protected readonly info = computed<StatusInfo>(() => {
    const source = statusSource();
    const info = source ? source() : statusInfo();
    const frames = recordingFrames();
    return frames === null ? info : { ...info, state: 'recording', frames };
  });
  protected readonly label = computed(() => stateLabel(this.info().state));
  /** What the pill counts besides its label (not announced: it changes on every frame) */
  protected readonly pillExtra = computed(() => pillText(this.info()).slice(this.label().length));
  protected readonly pillColour = computed(() => PILL_COLOUR[this.info().state]);
  protected readonly pulses = computed(() => PULSES.has(this.info().state));

  protected readonly alpha = computed(() => {
    const n = notice();
    return n ? noticeAlpha((this.now() - n.at) / 1000) : 0;
  });
  protected readonly path = computed(() => noticePath(notice()?.text ?? ''));
  protected readonly error = computed(() => noticeIsError(notice()?.text ?? ''));

  protected readonly texts = computed(() => {
    themeVersion();
    const info = this.info();
    const view = currentView();
    return {
      state: pillText(info),
      tab: info.tab,
      algorithm: info.algorithm,
      step: stepText(info),
      speed: speedText(info.speed, info.operations),
      input: info.input,
      look: lookText(view.look, view.palette),
      size: sizeText(this.scale(), view.textSize),
      notice: this.alpha() > 0 ? (notice()?.text ?? '') : '',
    } satisfies Record<StatusItem, string>;
  });

  /** Which items fit (the desktop's status_bar::fit with the same widths and gap) */
  protected readonly shown = computed(() => {
    const texts = this.texts();
    const measure = textMeasure();
    const widths: Partial<Record<StatusItem, number>> = {};
    for (const [item, text] of Object.entries(texts) as [StatusItem, string][]) {
      widths[item] = text ? measure(text) : 0;
    }
    // Long messages take at most 40% of the bar (CSS cuts them off)
    widths.notice = Math.min(widths.notice ?? 0, this.width() * 0.4);
    widths.state = (widths.state ?? 0) + 2 * 8 + 6 + 8;
    // A little slack: the canvas measures system-ui, the page may fall back to another font
    return fit(widths, this.width() - 2 * 12 - 24, 16);
  });

  constructor() {
    const observer =
      typeof ResizeObserver === 'undefined'
        ? null
        : new ResizeObserver(([entry]) => {
            this.width.set(entry.contentRect.width + 24);
            this.scale.set(devicePixelRatio);
          });
    observer?.observe(this.host.nativeElement);
    // The notice fades: tick while one shows
    let timer = 0;
    effect(() => {
      const n = notice();
      clearInterval(timer);
      this.now.set(performance.now());
      if (!n) return;
      timer = window.setInterval(() => {
        this.now.set(performance.now());
        if (this.alpha() <= 0) {
          clearInterval(timer);
          notice.set(null);
        }
      }, 200);
    });
    inject(DestroyRef).onDestroy(() => {
      observer?.disconnect();
      clearInterval(timer);
    });
  }

  /** The speed: focuses the playback bar's speed slider */
  protected focusSpeed(): void {
    document.querySelector<HTMLInputElement>('.speed input[type=range]')?.focus();
  }

  protected toggleTheme(): void {
    changeView({ look: currentView().look === 'dark' ? 'light' : 'dark' });
  }

  protected copyPath(): void {
    const path = this.path();
    navigator.clipboard?.writeText(path).then(
      () => notify('Copied the path'),
      () => notify(path),
    );
  }
}

let measureContext: CanvasRenderingContext2D | null | undefined;

/** Text width in the status bar's font (12 px at the text size); a rough estimate without a canvas */
function textMeasure(): (text: string) => number {
  if (measureContext === undefined) {
    measureContext =
      typeof document === 'undefined' ? null : document.createElement('canvas').getContext('2d');
  }
  const ctx = measureContext;
  const f = font(12);
  if (!ctx) return (text) => text.length * 6.5;
  return (text) => {
    ctx.font = f;
    return ctx.measureText(text).width;
  };
}
