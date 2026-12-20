import { ChangeDetectionStrategy, Component, computed, input } from '@angular/core';
import { Player } from '../core/player';
import { MediaIcon } from './media-icon';
import { RunController } from './run-controller';

const LOG_MIN = Math.log(Player.MIN_SPEED);
const LOG_MAX = Math.log(Player.MAX_SPEED);

/** Play, pause, step (one event or a whole coarse step), speed and the step slider */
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
      <input
        type="range"
        min="0"
        [max]="total()"
        [value]="cursor()"
        (input)="c.seek($any($event.target).valueAsNumber)"
        aria-label="Step"
        [attr.aria-valuetext]="
          'step ' + cursor() + ' of ' + total() + (finished() ? '' : ' so far')
        "
      />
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

  protected setSpeed(position: number): void {
    this.ctrl().setSpeed(Math.exp(LOG_MIN + (position / 1000) * (LOG_MAX - LOG_MIN)));
  }
}
