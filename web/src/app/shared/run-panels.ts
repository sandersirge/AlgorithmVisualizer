import {
  ChangeDetectionStrategy,
  Component,
  DestroyRef,
  ElementRef,
  OnDestroy,
  OnInit,
  afterRenderEffect,
  computed,
  effect,
  inject,
  input,
  output,
  signal,
  untracked,
  viewChild,
} from '@angular/core';
import { findCode } from '../core/code';
import { GRAPH_ALGORITHMS } from '../core/graph-algorithms';
import { ALL_MAZES, mazeInfo } from '../core/mazes';
import { GRID_ALGORITHMS } from '../core/paths';
import { SORT_ALGORITHMS } from '../core/sorts';
import { DATA_STRUCTURES } from '../core/structures';
import { Chevron } from './icons';
import { Caption, RunController } from './run-controller';
import { Settings, urlOptions } from './settings';
import {
  Panel,
  SECTION_TAB,
  hideSection,
  isSectionOpen,
  sectionKey,
  setSectionOpen,
  showSection,
  slug,
} from './sections';
import { THEME, captionColour, themeVersion } from './theme';

/** The caption: what the current step does, with coloured parts */
@Component({
  selector: 'app-caption',
  changeDetection: ChangeDetectionStrategy.OnPush,
  template: `@for (part of parts(); track $index) {
    <span [style.color]="colours()[$index]">{{ part.text }}</span>
  }`,
  styles: `
    :host {
      white-space: pre-wrap;
    }
  `,
})
export class CaptionView {
  readonly parts = input.required<Caption>();
  /**
   * Each part's colour made readable on the caption box (panel2) of the active theme; plain parts
   * use the UI text colour. Captions keep the colours of the theme they were made in, so a part in
   * an old theme's colour still reads after a switch.
   */
  protected readonly colours = computed(() => {
    themeVersion();
    return this.parts().map((p) => captionColour(p.colour, THEME.panel2, THEME.uiText));
  });
}

let sectionCount = 0;
/** The motion-base token (ms): how long a section folds */
const MOTION_BASE = 180;

/**
 * A card of the side panels whose header folds it (minimise / maximise), as the desktop app's
 * ui::beginSection: the title and a chevron in a button (Enter / Space with the keyboard), the content
 * easing its height and opacity over the motion-base token (at once with reduced motion). The open
 * state is kept per tab in settings section.<tab>.<id> (shared/sections.ts); the id is the title's
 * slug unless given.
 */
@Component({
  selector: 'app-section',
  changeDetection: ChangeDetectionStrategy.OnPush,
  imports: [Chevron],
  host: { '[class.open]': 'open()' },
  template: `<h3>
      <button
        type="button"
        class="head"
        [attr.aria-expanded]="open()"
        [attr.aria-controls]="bodyId"
        (click)="toggle()"
      >
        <span class="title">{{ title() }}</span>
        <span class="fold"><app-chevron [turn]="open() ? -90 : 90" /></span>
      </button>
    </h3>
    <div class="body" [id]="bodyId" [attr.inert]="open() ? null : ''">
      <div class="inner">
        <div class="content"><ng-content /></div>
      </div>
    </div>`,
  styles: `
    :host {
      display: block;
      margin-top: var(--space-2);
      background: var(--card);
      border: var(--border-width) solid var(--border);
      border-radius: var(--radius-card);
    }
    h3 {
      margin: 0;
      font: inherit;
    }
    /* The header: semibold capitals in the second accent, the whole row a button */
    .head {
      display: flex;
      align-items: center;
      width: 100%;
      min-height: calc(var(--control-height) + var(--space-1));
      padding: 0 var(--space-1) 0 var(--space-3);
      border: none;
      border-radius: var(--radius-card);
      background: transparent;
      color: var(--accent-2);
      font-size: var(--font-section);
      font-weight: 600;
      letter-spacing: 0.08em;
      text-transform: uppercase;
      text-align: left;
    }
    :host(.open) .head {
      border-radius: var(--radius-card) var(--radius-card) 0 0;
    }
    .head:hover:not(:disabled),
    .head:active:not(:disabled) {
      background: color-mix(in srgb, var(--button-hover) 70%, transparent);
      transform: none;
    }
    .title {
      flex: 1;
    }
    /* The chevron in a small button: up to fold, down to unfold, turning with the motion */
    .fold {
      display: inline-flex;
      align-items: center;
      justify-content: center;
      width: calc(var(--control-height) - var(--space-2) - 2px);
      height: calc(var(--control-height) - var(--space-2) - 2px);
      border-radius: var(--radius-control);
      background: var(--button);
      border: var(--border-width) solid var(--border);
      color: var(--muted);
      --icon-size: 11px;
      transition:
        background-color var(--motion-fast) var(--ease-out),
        border-color var(--motion-fast) var(--ease-out),
        color var(--motion-fast) var(--ease-out);
    }
    .head:hover .fold {
      background: var(--accent-dim);
      border-color: color-mix(in srgb, var(--accent) 60%, var(--border));
      color: var(--text);
    }
    /* Folding: the rows ease between 0fr and 1fr, the content fades */
    .body {
      display: grid;
      grid-template-rows: 0fr;
      border-top: var(--border-width) solid transparent;
      transition:
        grid-template-rows var(--motion-base) var(--ease-out),
        border-color var(--motion-base) var(--ease-out);
    }
    :host(.open) .body {
      grid-template-rows: 1fr;
      border-top-color: var(--border);
    }
    .inner {
      min-height: 0;
      overflow: hidden;
      opacity: 0;
      visibility: hidden;
      transition:
        opacity var(--motion-base) var(--ease-out),
        visibility 0s linear var(--motion-base);
    }
    :host(.open) .inner {
      opacity: 1;
      visibility: visible;
      transition:
        opacity var(--motion-base) var(--ease-out),
        visibility 0s;
    }
    .content {
      padding: var(--space-2) var(--space-3) var(--space-3);
    }
    .content > :first-child {
      margin-top: 0;
    }
    .content > :last-child {
      margin-bottom: 0;
    }
  `,
})
export class Section implements OnInit, OnDestroy {
  readonly title = input.required<string>();
  /** The id in the settings key (default: the title's slug) */
  readonly key = input<string>();
  private readonly tab = inject(SECTION_TAB);
  private readonly host = inject<ElementRef<HTMLElement>>(ElementRef).nativeElement;
  private panel: Panel = 'left';
  private shownKey = '';
  protected readonly bodyId = `section-body-${++sectionCount}`;
  protected readonly settingsKey = computed(() =>
    sectionKey(this.tab, this.key() ?? slug(this.title())),
  );
  protected readonly open = computed(() => isSectionOpen(this.settingsKey()));

  constructor() {
    // A section whose title (and so its key) changes is shown under the new key
    effect(() => {
      const key = this.settingsKey();
      untracked(() => {
        if (this.shownKey) hideSection(this.panel, this.shownKey);
        this.shownKey = key;
        showSection(this.panel, key);
      });
    });
  }

  ngOnInit(): void {
    this.panel = this.host.closest('.info') ? 'right' : 'left';
  }

  ngOnDestroy(): void {
    if (this.shownKey) hideSection(this.panel, this.shownKey);
  }

  protected toggle(): void {
    setSectionOpen(this.settingsKey(), !this.open());
  }

  /** Unfolds it (a quiz question must be seen) */
  reveal(): void {
    setSectionOpen(this.settingsKey(), true);
  }
}

/** Name / value tiles (counters, complexity) */
@Component({
  selector: 'app-stats',
  changeDetection: ChangeDetectionStrategy.OnPush,
  template: `@for (item of items(); track item[0]) {
    <div class="tile">
      <div class="value">{{ item[1] }}</div>
      <div class="name">{{ item[0] }}</div>
    </div>
  }`,
  styles: `
    /* Tiles as the desktop app's ui::stats: the value above its label */
    :host {
      display: grid;
      grid-template-columns: repeat(auto-fill, minmax(110px, 1fr));
      gap: var(--space-2);
    }
    .tile {
      /* Inset into the card: the panel colour with an edge (panel-2 is too close to the card to show) */
      background: var(--panel);
      border: var(--border-width) solid var(--border);
      border-radius: var(--radius-control);
      padding: var(--space-2) var(--space-3);
    }
    .value {
      font-size: var(--font-title);
      font-weight: 600;
      font-variant-numeric: tabular-nums;
      overflow-wrap: anywhere;
    }
    .name {
      font-size: var(--font-caption);
      color: var(--muted);
    }
  `,
})
export class Stats {
  readonly items = input.required<[string, string][]>();
}

/** What the code box shows: the pseudocode or a Python implementation (setting app.code_view) */
export type CodeView = 'pseudocode' | 'python';

function startCodeView(): CodeView {
  const options = urlOptions();
  const value =
    options.get('code') ??
    options.get('app.code_view') ??
    Settings.shared.getString('app.code_view', 'pseudocode');
  return value === 'python' ? 'python' : 'pseudocode';
}

/** Shared by every tab, as in the desktop app; the address can set it (?code=python) */
export const codeView = signal<CodeView>(startCodeView());

export function setCodeView(view: CodeView): void {
  codeView.set(view);
  Settings.shared.set('app.code_view', view);
}

let pseudocodeIds: Map<readonly string[], string> | null = null;
let pseudocodeTexts: Map<string, string> | null = null;

/**
 * The algorithm or data structure whose pseudocode this is (the registries' arrays, or one with the
 * same lines)
 */
export function algorithmOfPseudocode(lines: readonly string[]): string | undefined {
  if (!pseudocodeIds || !pseudocodeTexts) {
    pseudocodeIds = new Map();
    pseudocodeTexts = new Map();
    const all: { id: string; pseudocode: readonly string[] }[] = [
      ...SORT_ALGORITHMS,
      ...GRID_ALGORITHMS,
      ...GRAPH_ALGORITHMS,
      ...ALL_MAZES.map((kind) => mazeInfo(kind)),
      ...DATA_STRUCTURES,
    ];
    for (const entry of all) {
      if (!pseudocodeIds.has(entry.pseudocode)) pseudocodeIds.set(entry.pseudocode, entry.id);
      const text = entry.pseudocode.join('\n');
      if (!pseudocodeTexts.has(text)) pseudocodeTexts.set(text, entry.id);
    }
  }
  return pseudocodeIds.get(lines) ?? pseudocodeTexts.get(lines.join('\n'));
}

/**
 * The info panel around an element when it scrolls. Null when the panels are stacked (narrow windows):
 * then the whole page scrolls, and following the code would move the drawing off the screen.
 */
function scrollingPanel(element: HTMLElement): HTMLElement | null {
  const panel = element.closest<HTMLElement>('.info');
  return panel && panel.scrollHeight > panel.clientHeight ? panel : null;
}

/** Whether any of the element shows in the panel */
function inSight(element: HTMLElement, panel: HTMLElement): boolean {
  const rect = element.getBoundingClientRect();
  const view = panel.getBoundingClientRect();
  return rect.top < view.bottom && rect.bottom > view.top;
}

interface CodeRow {
  pseudocode: number[];
  parts: { text: string; kind: string }[];
}

/**
 * The pseudocode with the current line highlighted; click a line to toggle a breakpoint. When the
 * algorithm has a Python snippet (core/code.ts), a "Pseudocode | Python" switch shows that instead,
 * with the lines of the current pseudocode line highlighted; clicking a code line toggles the
 * breakpoint of its pseudocode line. `algorithm` names the algorithm; without it, it is found from
 * the pseudocode lines.
 */
@Component({
  selector: 'app-pseudocode',
  changeDetection: ChangeDetectionStrategy.OnPush,
  template: `
    @if (snippet()) {
      <div class="views choice" role="group" aria-label="Code">
        <button
          [class.active]="!python()"
          [attr.aria-pressed]="!python()"
          (click)="setView('pseudocode')"
          title="The algorithm's steps, the current one highlighted"
        >
          Pseudocode
        </button>
        <button
          [class.active]="python()"
          [attr.aria-pressed]="python()"
          (click)="setView('python')"
          title="A Python implementation, the current lines highlighted"
        >
          Python
        </button>
      </div>
    }
    @if (python()) {
      <ol class="python" #box>
        @for (row of rows(); track $index) {
          <li
            [class.current]="row.pseudocode.includes(current())"
            [class.breakpoint]="marked(row)"
            [class.plain]="row.pseudocode.length === 0"
            (click)="row.pseudocode.length && toggle.emit(row.pseudocode[0])"
            [title]="rowTitle(row)"
          >
            <span class="number">{{ $index + 1 }}</span><code>
              @for (part of row.parts; track $index) {
                <span [class]="part.kind">{{ part.text }}</span>
              }
            </code>
          </li>
        }
      </ol>
    } @else {
      <ol #box>
        @for (line of lines(); track $index) {
          <li
            [class.current]="$index === current()"
            [class.breakpoint]="breakpoints()[$index]"
            (click)="toggle.emit($index)"
            [title]="breakpoints()[$index] ? 'Remove the breakpoint' : 'Pause here while playing'"
          >
            <span class="number">{{ $index + 1 }}</span><code>{{ line }}</code>
          </li>
        }
      </ol>
    }
    <p class="hint">
      @if (count() === 0) {
        {{
          python()
            ? 'Click a line to pause at its pseudocode line.'
            : 'Click a line to pause there while playing.'
        }}
      } @else {
        {{ count() }} breakpoint{{ count() === 1 ? '' : 's' }}: playing pauses there.
        <button class="link" (click)="clear.emit()">Clear</button>
      }
    </p>
  `,
  styleUrl: './pseudocode.scss',
})
export class Pseudocode {
  readonly lines = input.required<readonly string[]>();
  readonly current = input<number>(-1);
  readonly breakpoints = input<boolean[]>([]);
  /** The algorithm's id (optional: found from the lines otherwise) */
  readonly algorithm = input<string>('');
  readonly toggle = output<number>();
  readonly clear = output<void>();
  protected readonly count = computed(() => this.breakpoints().filter(Boolean).length);
  protected readonly snippet = computed(() => {
    const id = this.algorithm() || algorithmOfPseudocode(this.lines());
    return id ? findCode(id) : undefined;
  });
  protected readonly python = computed(() => !!this.snippet() && codeView() === 'python');
  /** The snippet's lines cut into coloured parts */
  protected readonly rows = computed<CodeRow[]>(() =>
    (this.snippet()?.lines ?? []).map((line) => {
      const parts: CodeRow['parts'] = [];
      let at = 0;
      for (const span of line.spans) {
        if (span.begin > at) parts.push({ text: line.text.slice(at, span.begin), kind: '' });
        parts.push({ text: line.text.slice(span.begin, span.end), kind: span.kind });
        at = span.end;
      }
      if (at < line.text.length || parts.length === 0) {
        parts.push({ text: line.text.slice(at), kind: '' });
      }
      return { pseudocode: line.pseudocode, parts };
    }),
  );
  private readonly box = viewChild<ElementRef<HTMLElement>>('box');

  constructor() {
    // Keep the highlighted code lines in view when they change: the box, then the info panel it sits
    // in. Not the page, and only on a change, so the reader can scroll freely between steps; nor when
    // the reader had scrolled the last lines away (to watch the counters, say).
    let previous: HTMLElement | null = null;
    afterRenderEffect(() => {
      this.current();
      const box = this.box()?.nativeElement;
      const first = box?.querySelector<HTMLElement>('li.current');
      if (!box) return;
      const before = previous?.isConnected ? previous : box;
      previous = first ?? null;
      if (!first) return;
      const all = box.querySelectorAll<HTMLElement>('li.current');
      const last = all[all.length - 1];
      const top = first.offsetTop - box.offsetTop;
      const bottom = last.offsetTop - box.offsetTop + last.offsetHeight;
      if (top < box.scrollTop || bottom > box.scrollTop + box.clientHeight) {
        box.scrollTop = Math.max(0, top - box.clientHeight * 0.25);
      }
      const panel = scrollingPanel(box);
      if (!panel || !inSight(before, panel)) return;
      const inBox = box.getBoundingClientRect();
      const markTop = Math.max(first.getBoundingClientRect().top, inBox.top);
      const markBottom = Math.min(last.getBoundingClientRect().bottom, inBox.bottom);
      const view = panel.getBoundingClientRect();
      const height = panel.clientHeight;
      if (markTop < view.top) {
        panel.scrollTop += markTop - view.top - height * 0.25;
      } else if (markBottom > view.top + height) {
        panel.scrollTop += Math.min(
          markTop - view.top - height * 0.25,
          markBottom - view.top - height * 0.75,
        );
      }
    });
  }

  protected setView(view: CodeView): void {
    setCodeView(view);
  }
  protected marked(row: CodeRow): boolean {
    return row.pseudocode.some((k) => this.breakpoints()[k]);
  }
  protected rowTitle(row: CodeRow): string {
    if (row.pseudocode.length === 0) return '';
    const k = row.pseudocode[0];
    return this.breakpoints()[k]
      ? `Pseudocode line ${k + 1}: remove its breakpoint`
      : `Pseudocode line ${k + 1}: click for a breakpoint`;
  }
}

/** The active calls of a recursive algorithm, outermost first */
@Component({
  selector: 'app-call-stack',
  changeDetection: ChangeDetectionStrategy.OnPush,
  template: `
    @if (rows().length === 0) {
      <p class="empty">No call is active.</p>
    }
    @for (row of rows(); track $index) {
      <div
        class="frame"
        [class.top]="$last"
        [style.margin-left.px]="$index * 10"
        (mouseenter)="hover.emit($index)"
        (mouseleave)="hover.emit(-1)"
      >
        {{ row }}
      </div>
    }
  `,
  styles: `
    .frame {
      font-family: var(--mono);
      font-size: var(--font-mono);
      padding: calc(var(--space-1) / 2) var(--space-2);
      margin-bottom: calc(var(--space-1) / 2);
      border-radius: var(--radius-chip);
      background: var(--panel-2);
      border-left: 3px solid var(--border);
      transition: background-color var(--motion-fast) var(--ease-out);
      animation: push var(--motion-slow) var(--ease-out);
    }
    .frame.top {
      border-left-color: var(--compare);
    }
    .frame:hover {
      background: var(--accent-dim);
    }
    .empty {
      color: var(--muted);
      font-size: var(--font-caption);
      margin: 0;
    }
    @keyframes push {
      from {
        opacity: 0;
        transform: translateX(-8px);
      }
    }
  `,
})
export class CallStack {
  readonly rows = input.required<string[]>();
  readonly hover = output<number>();
}

/** Quiz mode: a checkbox and, while playback waits at a question, its choices */
@Component({
  selector: 'app-quiz',
  changeDetection: ChangeDetectionStrategy.OnPush,
  template: `
    @let c = ctrl();
    <label class="toggle">
      <input
        type="checkbox"
        [checked]="c.quizOn()"
        (change)="c.setQuiz($any($event.target).checked)"
      />
      Ask me what happens next
      @if (c.quizOn()) {
        <span class="score">{{ c.quizRight() }} / {{ c.quizAsked() }} right</span>
      }
    </label>
    @if (c.quizOn()) {
      @if (question(); as q) {
        <div class="question">What happens next?</div>
        @for (option of q.options; track $index) {
          <button
            class="option"
            [class.wrong]="q.wrong[$index]"
            [disabled]="q.wrong[$index]"
            (click)="c.answer($index)"
          >
            <span class="key">{{ $index + 1 }}</span> {{ option }}
          </button>
        }
        @if (q.wrong.includes(true)) {
          <p class="retry">
            Not quite: try again.
            <button class="link" (click)="c.answer(q.correct, false)">Show me</button>
          </p>
        }
      } @else {
        <p class="hint">Play or step: playback stops before each question.</p>
      }
    }
  `,
  styleUrl: './quiz.scss',
})
export class Quiz {
  readonly ctrl = input.required<RunController<unknown>>();
  protected readonly question = computed(() => {
    this.ctrl().version();
    return this.ctrl().currentQuestion();
  });
  private readonly section = inject(Section, { optional: true });
  private readonly host = inject<ElementRef<HTMLElement>>(ElementRef).nativeElement;

  constructor() {
    // A new question must be seen: a folded Quiz section opens, and the panel scrolls to it once it
    // has unfolded
    let timer = 0;
    effect(() => {
      const question = this.question();
      clearTimeout(timer);
      if (!question) return;
      untracked(() => this.section?.reveal());
      timer = window.setTimeout(() => this.scrollToQuestion(), 2 * MOTION_BASE);
    });
    inject(DestroyRef).onDestroy(() => clearTimeout(timer));
  }

  private scrollToQuestion(): void {
    const panel = scrollingPanel(this.host);
    if (!panel) return;
    const card = (this.host.closest('app-section') ?? this.host).getBoundingClientRect();
    const view = panel.getBoundingClientRect();
    if (card.bottom > view.bottom) panel.scrollTop += card.bottom - view.bottom;
    else if (card.top < view.top) panel.scrollTop += card.top - view.top;
  }
}
