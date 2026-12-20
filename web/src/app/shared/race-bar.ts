import { ChangeDetectionStrategy, Component, computed, input } from '@angular/core';
import { Race } from '../core/race';
import { MediaIcon } from './media-icon';
import { RaceController } from './race-controller';

const LOG_MIN = Math.log(RaceController.MIN_SPEED);
const LOG_MAX = Math.log(RaceController.MAX_SPEED);

/** The race's playback bar: restart, step, play, finish, speed and the operation slider */
@Component({
  selector: 'app-race-bar',
  changeDetection: ChangeDetectionStrategy.OnPush,
  imports: [MediaIcon],
  template: `
    @let c = ctrl();
    <div class="row">
      <div class="buttons">
        <button
          title="Back to the start (Home)"
          aria-label="Back to the start"
          (click)="c.restart()"
        >
          <app-media-icon icon="start" />
        </button>
        <button
          title="One operation back (←; Shift: 10)"
          aria-label="One operation back"
          (click)="c.step(-1)"
        >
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
        <button
          title="One operation forward (→; Shift: 10)"
          aria-label="One operation forward"
          (click)="c.step(1)"
        >
          <app-media-icon icon="forward" />
        </button>
        <button
          title="Jump to the finish (End)"
          aria-label="Jump to the finish"
          (click)="c.toEnd()"
        >
          <app-media-icon icon="end" />
        </button>
      </div>
      <label class="speed" title="Operations per second, for every racer (+ / -)">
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
        [max]="length()"
        [value]="tick()"
        (input)="c.seek($any($event.target).valueAsNumber)"
        aria-label="Operation"
        [attr.aria-valuetext]="
          'operation ' + tick() + ' of ' + length() + (known() ? '' : ' so far')
        "
      />
      <span class="step">operation {{ tick() }} / {{ length() }}{{ known() ? '' : '+' }}</span>
    </div>
  `,
  styleUrl: './playback-bar.scss',
})
export class RaceBar {
  readonly ctrl = input.required<RaceController<Race<unknown>>>();

  private follow<T>(fn: (c: RaceController<Race<unknown>>) => T) {
    return computed(() => {
      this.ctrl().version();
      return fn(this.ctrl());
    });
  }

  protected readonly playing = this.follow((c) => c.playing);
  protected readonly tick = this.follow((c) => c.race.tick);
  protected readonly length = this.follow((c) => c.race.length());
  protected readonly known = this.follow((c) => c.race.lengthKnown());
  protected readonly speedPosition = computed(
    () => ((Math.log(this.ctrl().speed()) - LOG_MIN) / (LOG_MAX - LOG_MIN)) * 1000,
  );
  protected readonly speedText = computed(() => {
    const s = this.ctrl().speed();
    return `${s < 10 ? s.toFixed(1) : Math.round(s)} ops/s`;
  });

  /** The speed for screen readers: "2.5 operations per second" */
  protected readonly speedWords = computed(() =>
    this.speedText().replace('ops/s', 'operations per second'),
  );

  protected setSpeed(position: number): void {
    this.ctrl().setSpeed(Math.exp(LOG_MIN + (position / 1000) * (LOG_MAX - LOG_MIN)));
  }
}
