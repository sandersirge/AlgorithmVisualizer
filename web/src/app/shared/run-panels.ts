import {
  ChangeDetectionStrategy,
  Component,
  ElementRef,
  afterRenderEffect,
  computed,
  input,
  output,
  signal,
  viewChild,
} from '@angular/core';
import { findCode } from '../core/code';
import { GRAPH_ALGORITHMS } from '../core/graph-algorithms';
import { ALL_MAZES, mazeInfo } from '../core/mazes';
import { GRID_ALGORITHMS } from '../core/paths';
import { SORT_ALGORITHMS } from '../core/sorts';
import { Caption, RunController } from './run-controller';
import { Settings, urlOptions } from './settings';

/** The caption: what the current step does, with coloured parts */
@Component({
  selector: 'app-caption',
  changeDetection: ChangeDetectionStrategy.OnPush,
  template: `@for (part of parts(); track $index) {
    <span [style.color]="part.colour ?? null">{{ part.text }}</span>
  }`,
  styles: `
    :host {
      white-space: pre-wrap;
    }
  `,
})
export class CaptionView {
  readonly parts = input.required<Caption>();
}

/** A titled block of the info panel */
@Component({
  selector: 'app-section',
  changeDetection: ChangeDetectionStrategy.OnPush,
  template: `<h3>{{ title() }}</h3>
    <ng-content />`,
  styles: `
    :host {
      display: block;
      margin-top: 18px;
    }
    h3 {
      margin: 0 0 8px;
      font-size: 11px;
      letter-spacing: 0.08em;
      text-transform: uppercase;
      color: var(--accent);
      border-bottom: 1px solid var(--border);
      padding-bottom: 4px;
    }
  `,
})
export class Section {
  readonly title = input.required<string>();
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
    :host {
      display: grid;
      grid-template-columns: repeat(auto-fill, minmax(110px, 1fr));
      gap: 6px;
    }
    .tile {
      background: var(--panel-2);
      border-radius: 6px;
      padding: 8px 10px;
    }
    .value {
      font-size: 18px;
      font-weight: 600;
      font-variant-numeric: tabular-nums;
      overflow-wrap: anywhere;
    }
    .name {
      font-size: 12px;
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

/** The algorithm whose pseudocode this is (the registries' arrays, or one with the same lines) */
export function algorithmOfPseudocode(lines: readonly string[]): string | undefined {
  if (!pseudocodeIds || !pseudocodeTexts) {
    pseudocodeIds = new Map();
    pseudocodeTexts = new Map();
    const all: { id: string; pseudocode: readonly string[] }[] = [
      ...SORT_ALGORITHMS,
      ...GRID_ALGORITHMS,
      ...GRAPH_ALGORITHMS,
      ...ALL_MAZES.map((kind) => mazeInfo(kind)),
    ];
    for (const entry of all) {
      if (!pseudocodeIds.has(entry.pseudocode)) pseudocodeIds.set(entry.pseudocode, entry.id);
      const text = entry.pseudocode.join('\n');
      if (!pseudocodeTexts.has(text)) pseudocodeTexts.set(text, entry.id);
    }
  }
  return pseudocodeIds.get(lines) ?? pseudocodeTexts.get(lines.join('\n'));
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
      <div class="views">
        <button
          [class.on]="!python()"
          (click)="setView('pseudocode')"
          title="The algorithm's steps, the current one highlighted"
        >
          Pseudocode
        </button>
        <button
          [class.on]="python()"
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
      <ol>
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
    // Keep the highlighted code lines in view when they change (scrolls the box only, not the page)
    afterRenderEffect(() => {
      this.current();
      const box = this.box()?.nativeElement;
      const first = box?.querySelector<HTMLElement>('li.current');
      if (!box || !first) return;
      const all = box.querySelectorAll<HTMLElement>('li.current');
      const last = all[all.length - 1];
      const top = first.offsetTop - box.offsetTop;
      const bottom = last.offsetTop - box.offsetTop + last.offsetHeight;
      if (top < box.scrollTop || bottom > box.scrollTop + box.clientHeight) {
        box.scrollTop = Math.max(0, top - box.clientHeight * 0.25);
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
      font-size: 13px;
      padding: 3px 8px;
      margin-bottom: 3px;
      border-radius: 4px;
      background: var(--panel-2);
      border-left: 3px solid var(--border);
      transition: background 0.2s;
      animation: push 0.25s ease-out;
    }
    .frame.top {
      border-left-color: var(--compare);
    }
    .frame:hover {
      background: #2c3a5c;
    }
    .empty {
      color: var(--muted);
      font-size: 13px;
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
}
