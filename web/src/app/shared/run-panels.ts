import { ChangeDetectionStrategy, Component, computed, input, output } from '@angular/core';
import { Caption, RunController } from './run-controller';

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

/** The pseudocode with the current line highlighted; click a line to toggle a breakpoint */
@Component({
  selector: 'app-pseudocode',
  changeDetection: ChangeDetectionStrategy.OnPush,
  template: `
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
    <p class="hint">
      @if (count() === 0) {
        Click a line to pause there while playing.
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
  readonly toggle = output<number>();
  readonly clear = output<void>();
  protected readonly count = computed(() => this.breakpoints().filter(Boolean).length);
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
