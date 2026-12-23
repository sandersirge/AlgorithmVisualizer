import {
  ChangeDetectionStrategy,
  Component,
  DestroyRef,
  ElementRef,
  computed,
  effect,
  inject,
  signal,
  untracked,
  viewChild,
} from '@angular/core';
import { focusMode, setFocusMode } from './focus';
import { fit, shownWidth } from './panel-layout';
import { panelState } from './panels';
import { Settings } from './settings';
import {
  TOUR_DONE,
  TOUR_WORDS,
  TourMove,
  TourPart,
  TourRect,
  placeTourCard,
  showTour,
  tourKeyMove,
  tourMoved,
  tourStep,
  tourSteps,
} from './tour';

/** Between the card, what it points at and the window's edges (--space-3) */
const GAP = 12;
/** The outline's distance from what it is around */
const AROUND = 4;
/** Smaller than this it is not to be seen */
const SMALLEST = 8;
/** The outline's corners (--radius-control) */
const RADIUS = 6;
/** The page stacks its panels up to here (the media query in styles.scss) */
const STACKED = '(max-width: 1100px)';

const TABS = ['sorting', 'grid', 'graph', 'structures'];
const TAB_IDS = ['sort', 'grid', 'graph', 'structures'];

const find = (selector: string): HTMLElement[] => [
  ...document.querySelectorAll<HTMLElement>(selector),
];

/** The elements a part stands for; none when the page does not have it now */
function elementsOf(part: TourPart): HTMLElement[] {
  switch (part) {
    case 'tabs':
      return find('app-root > header nav');
    case 'controls':
      return find('.page-grid > .controls app-section').slice(0, 1);
    case 'playback':
      return find('app-playback-bar, app-race-bar');
    case 'explanation': {
      // The current step and the code below it
      const cards = find('.page-grid > .info app-section');
      const code = cards.findIndex((c) => c.querySelector('app-pseudocode'));
      return code < 0 ? [] : cards.slice(0, code + 1);
    }
    case 'toolbar':
      return find('app-tool-bar');
    case 'search':
      return find('app-root > header .search');
    case 'corner': {
      const alone = find('app-help-button');
      return alone.length ? alone : find('app-tool-bar > button').slice(-2);
    }
  }
}

/** Around all of them, null for none */
function around(rects: readonly TourRect[]): TourRect | null {
  const seen = rects.filter((r) => r.width > 0 && r.height > 0);
  if (!seen.length) return null;
  const x = Math.min(...seen.map((r) => r.x));
  const y = Math.min(...seen.map((r) => r.y));
  return {
    x,
    y,
    width: Math.max(...seen.map((r) => r.x + r.width)) - x,
    height: Math.max(...seen.map((r) => r.y + r.height)) - y,
  };
}

function cut(r: TourRect, by: TourRect): TourRect {
  const x = Math.max(r.x, by.x);
  const y = Math.max(r.y, by.y);
  return {
    x,
    y,
    width: Math.min(r.x + r.width, by.x + by.width) - x,
    height: Math.min(r.y + r.height, by.y + by.height) - y,
  };
}

/**
 * The tour's card, as the desktop app's App::tourCard: the step's text with Back, Next and Skip beside what
 * it points at, which is outlined while the rest is a little darker. A modal dialog: the browser keeps the
 * focus inside, gives it back afterwards, and clicks beside the card do nothing. A panel or card that is
 * shut is shown open with classes and widths of the tour's own (styles.scss), so the saved layout is never
 * touched; scrolled panels go back to where they were.
 */
@Component({
  selector: 'app-tour',
  changeDetection: ChangeDetectionStrategy.OnPush,
  template: `
    @if (step()) {
      <svg class="shade" aria-hidden="true">
        <path [attr.d]="shade()" fill-rule="evenodd" />
        @for (r of targets(); track $index) {
          <rect
            [attr.x]="r.x"
            [attr.y]="r.y"
            [attr.width]="r.width"
            [attr.height]="r.height"
            [attr.rx]="radius"
          />
        }
      </svg>
    }
    <dialog
      #dialog
      role="dialog"
      aria-modal="true"
      aria-labelledby="tour-title"
      aria-describedby="tour-text"
      tabindex="-1"
      [style.left.px]="place().x"
      [style.top.px]="place().y"
      (close)="closed()"
    >
      @if (step(); as s) {
        <div aria-live="polite">
          @for (shown of [s]; track shown.id) {
            <div class="step">
              <h2 id="tour-title">{{ shown.title }}</h2>
              <p id="tour-text">{{ shown.text }}</p>
            </div>
          }
        </div>
        <div class="row">
          <span class="count">{{ count() }}</span>
          @if (!last()) {
            <button type="button" title="End the tour  (Esc)" (click)="move('skip')">
              {{ words.skip }}
            </button>
          }
          <button type="button" title="←" [disabled]="tourStep() === 0" (click)="move('back')">
            {{ words.back }}
          </button>
          <button type="button" class="primary" title="Enter or →" (click)="move('next')">
            {{ last() ? words.done : words.next }}
          </button>
        </div>
      }
    </dialog>
  `,
  styles: `
    .shade {
      position: fixed;
      inset: 0;
      z-index: 40;
      width: 100%;
      height: 100%;
      pointer-events: none;
      animation: tour-in var(--motion-base) var(--ease-out);
    }
    path {
      fill: rgb(0 0 0 / 0.45);
    }
    :host-context([data-theme='light']) path {
      fill: rgb(0 0 0 / 0.3);
    }
    rect {
      fill: none;
      stroke: var(--accent);
      stroke-width: var(--focus-ring);
    }
    dialog {
      position: fixed;
      margin: 0;
      width: min(320px * var(--text-scale, 1), 100vw - 2 * var(--space-3));
      max-width: none;
      max-height: calc(100dvh - 2 * var(--space-3));
      padding: var(--space-4);
      overflow: auto;
      color: var(--text);
      background: var(--popup);
      border: var(--border-width) solid var(--border-strong);
      border-radius: var(--radius-card);
      box-shadow: 0 6px 24px rgb(0 0 0 / 0.3);
    }
    /* The dialog itself has the focus at first, so Enter goes on */
    dialog:focus-visible {
      outline: none;
    }
    dialog::backdrop {
      background: transparent;
    }
    .step,
    dialog[open] {
      animation: tour-in var(--motion-base) var(--ease-out);
    }
    @keyframes tour-in {
      from {
        opacity: 0;
      }
    }
    h2 {
      margin: 0 0 var(--space-1);
      color: var(--accent);
      font-size: var(--font-body);
      font-weight: 600;
    }
    p {
      margin: 0 0 var(--space-4);
    }
    .row {
      display: flex;
      flex-wrap: wrap;
      align-items: center;
      justify-content: flex-end;
      gap: var(--space-2);
    }
    .count {
      margin-right: auto;
      color: var(--muted);
      font-variant-numeric: tabular-nums;
    }
  `,
})
export class TourCard {
  protected readonly words = TOUR_WORDS;
  protected readonly radius = RADIUS;
  protected readonly tourStep = tourStep;
  private readonly dialog = viewChild.required<ElementRef<HTMLDialogElement>>('dialog');

  /** The tab and whether its tools are there, as seen on the last frame */
  private readonly page = signal({ tab: 'sort', toolbar: false });
  private readonly steps = computed(() => tourSteps(this.page().tab, this.page().toolbar));
  protected readonly step = computed(() => {
    const at = tourStep();
    return at === null ? null : (this.steps()[at] ?? null);
  });
  protected readonly last = computed(() => (tourStep() ?? 0) + 1 >= this.steps().length);
  protected readonly count = computed(() =>
    this.words.count
      .replace('{}', String((tourStep() ?? 0) + 1))
      .replace('{}', String(this.steps().length)),
  );

  protected readonly targets = signal<readonly TourRect[]>([], { equal: same });
  protected readonly place = signal<TourRect>(
    { x: 0, y: 0, width: 0, height: 0 },
    { equal: same1 },
  );
  private readonly size = signal({ width: 0, height: 0 }, { equal: (a, b) => same2(a, b) });
  /** Everything but the targets: the window's outline with holes */
  protected readonly shade = computed(() => {
    const { width, height } = this.size();
    const holes = this.targets().map((t) => {
      const r = Math.min(RADIUS, t.width / 2, t.height / 2);
      const arc = `a${r} ${r} 0 0 1`;
      return (
        `M${t.x + r} ${t.y}h${t.width - 2 * r}${arc} ${r} ${r}v${t.height - 2 * r}${arc} ${-r} ${r}` +
        `h${2 * r - t.width}${arc} ${-r} ${-r}v${2 * r - t.height}${arc} ${r} ${-r}z`
      );
    });
    return `M0 0H${width}V${height}H0z${holes.join('')}`;
  });

  private frame = 0;
  /** Focus mode when the tour began */
  private focus = false;
  /** Panels that were scrolled for a step, and where they were */
  private readonly scrolled = new Map<HTMLElement, number>();
  private readonly unfolded = new Set<HTMLElement>();

  constructor() {
    effect(() => {
      const shown = tourStep() !== null;
      const dialog = this.dialog().nativeElement;
      if (shown === dialog.open) return;
      untracked(() => (shown ? this.begin(dialog) : this.end(dialog)));
    });
    // Each step from its own place; the focus stays in the card also when its button is gone
    effect(() => {
      this.step();
      untracked(() => {
        if (tourStep() === null) return;
        this.follow();
        requestAnimationFrame(() => {
          const dialog = this.dialog().nativeElement;
          const focused = document.activeElement;
          const gone = !dialog.contains(focused) || focused?.matches(':disabled');
          if (dialog.open && gone) dialog.focus();
        });
      });
    });
    inject(DestroyRef).onDestroy(() => cancelAnimationFrame(this.frame));
  }

  private begin(dialog: HTMLDialogElement): void {
    this.focus = focusMode();
    setFocusMode(false);
    dialog.showModal();
    dialog.focus();
    // Every frame while it is shown: panels ease, the window changes, pages load
    const frame = (): void => {
      if (tourStep() === null) return;
      this.follow();
      this.frame = requestAnimationFrame(frame);
    };
    cancelAnimationFrame(this.frame);
    this.frame = requestAnimationFrame(frame);
  }

  /** At once: the close event comes later, when the next key may already be the page's */
  private end(dialog: HTMLDialogElement): void {
    cancelAnimationFrame(this.frame);
    dialog.close(); // gives the focus back
    const focused = document.activeElement;
    if (focused instanceof HTMLElement && dialog.contains(focused)) focused.blur();
    this.reveal([]);
    setFocusMode(this.focus);
    Settings.shared.set(TOUR_DONE, true);
  }

  /** Closed by the browser itself (the Back gesture of a phone) */
  protected closed(): void {
    const dialog = this.dialog().nativeElement;
    if (dialog.open || tourStep() === null) return;
    showTour(null);
    this.end(dialog);
  }

  protected move(move: TourMove): void {
    const at = tourStep();
    if (at !== null) showTour(tourMoved(at, move, this.steps().length));
  }

  /** While it is shown it takes every key (App asks before its own); Tab and a focused button's stay */
  key(e: KeyboardEvent): boolean {
    if (tourStep() === null) return false;
    e.stopImmediatePropagation();
    if (e.key === 'Tab') return true;
    const button = (e.target as Element | null)?.closest?.('button');
    if (
      button &&
      this.dialog().nativeElement.contains(button) &&
      (e.key === 'Enter' || e.key === ' ')
    )
      return true;
    e.preventDefault();
    if (!e.ctrlKey && !e.metaKey && !e.altKey) this.move(tourKeyMove(e.key));
    return true;
  }

  /** Finds the targets, brings them into view and puts the outline and the card where they belong */
  private follow(): void {
    const route = TABS.findIndex((t) => location.hash.startsWith(`#/${t}`));
    const toolbar = find('app-tool-bar').length > 0;
    const page = this.page();
    const tab = TAB_IDS[Math.max(0, route)];
    if (page.tab !== tab || page.toolbar !== toolbar) this.page.set({ tab, toolbar });

    const parts = untracked(this.step)?.parts ?? [];
    this.reveal(parts);
    const window: TourRect = {
      x: 0,
      y: 0,
      width: document.documentElement.clientWidth,
      height: document.documentElement.clientHeight,
    };
    const inner = cut(window, {
      x: 2,
      y: 2,
      width: window.width - 4,
      height: window.height - 4,
    });
    const out: TourRect[] = [];
    for (const part of parts) {
      const elements = elementsOf(part);
      let r = around(elements.map((e) => e.getBoundingClientRect()));
      if (!r) continue;
      r = {
        x: r.x - AROUND,
        y: r.y - AROUND,
        width: r.width + 2 * AROUND,
        height: r.height + 2 * AROUND,
      };
      // Only what its scrolling panel shows
      const scroller = elements[0].closest('.controls, .info, .page');
      if (scroller) r = cut(r, scroller.getBoundingClientRect());
      const stacked = elements[0].closest('.page');
      if (stacked) r = cut(r, stacked.getBoundingClientRect());
      r = cut(r, inner);
      if (r.width >= SMALLEST && r.height >= SMALLEST) out.push(r);
    }
    this.targets.set(out);
    this.size.set({ width: window.width, height: window.height });
    const card = this.dialog().nativeElement;
    this.place.set(
      placeTourCard(out, { width: card.offsetWidth, height: card.offsetHeight }, window, GAP),
    );
  }

  /** Opens the panel and the cards a step needs and scrolls to them; what it does not need goes back */
  private reveal(parts: readonly TourPart[]): void {
    const page = document.querySelector<HTMLElement>('app-root > .page');
    if (!page) return;
    const stacked = matchMedia(STACKED).matches;
    const state = panelState();
    const left = parts.includes('controls') && !state.leftOpen && !stacked;
    const right = parts.includes('explanation') && !state.rightOpen && !stacked;
    page.classList.toggle('tour-left', left);
    page.classList.toggle('tour-right', right);
    if (left || right) {
      // The widths the panels would have, so that the drawing keeps its share
      const open = {
        ...state,
        leftOpen: state.leftOpen || left,
        rightOpen: state.rightOpen || right,
      };
      const l = shownWidth(open, 'left');
      const r = shownWidth(open, 'right');
      const f = fit(l, r, page.clientWidth);
      page.style.setProperty('--tour-left', `${Math.round(l * f)}px`);
      page.style.setProperty('--tour-right', `${Math.round(r * f)}px`);
    }

    const inPanels = parts.filter((p) => p === 'controls' || p === 'explanation');
    const cards = new Set(inPanels.flatMap(elementsOf));
    for (const card of this.unfolded) {
      if (cards.has(card)) continue;
      card.classList.remove('tour-open');
      this.unfolded.delete(card);
    }
    for (const card of cards) {
      if (card.classList.contains('open') || this.unfolded.has(card)) continue;
      card.classList.add('tour-open');
      this.unfolded.add(card);
    }

    // The scrolling panel of what the step points at last; the others back to where they were
    const targets = parts.flatMap(elementsOf).filter((e) => e.closest('.page'));
    const target = around(
      (cards.size ? [...cards] : targets).map((e) => e.getBoundingClientRect()),
    );
    const scroller = !targets.length
      ? null
      : stacked
        ? page
        : targets[0].closest<HTMLElement>('.controls, .info');
    for (const [element, top] of this.scrolled) {
      if (element === scroller) continue;
      element.scrollTop = top;
      this.scrolled.delete(element);
    }
    if (!scroller || !target) return;
    const before = this.scrolled.get(scroller) ?? scroller.scrollTop;
    const top = target.y - scroller.getBoundingClientRect().y + scroller.scrollTop;
    const seen =
      top - AROUND >= before && top + target.height + AROUND <= before + scroller.clientHeight;
    const wanted = Math.min(
      seen ? before : Math.max(0, top - 2 * AROUND),
      scroller.scrollHeight - scroller.clientHeight,
    );
    if (Math.abs(wanted - scroller.scrollTop) < 1) return;
    this.scrolled.set(scroller, before);
    scroller.scrollTop = wanted;
  }
}

function same2(
  a: { width: number; height: number },
  b: { width: number; height: number },
): boolean {
  return a.width === b.width && a.height === b.height;
}
function same1(a: TourRect, b: TourRect): boolean {
  return a.x === b.x && a.y === b.y && same2(a, b);
}
function same(a: readonly TourRect[], b: readonly TourRect[]): boolean {
  return a.length === b.length && a.every((r, i) => same1(r, b[i]));
}
