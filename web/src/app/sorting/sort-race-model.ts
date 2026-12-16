import { computed, signal } from '@angular/core';
import { SortRace } from '../core/race';
import { SORT_ALGORITHMS, SortAlgorithm } from '../core/sorts';
import { RaceController } from '../shared/race-controller';
import { drawLanes } from '../shared/race-lanes';
import { Caption } from '../shared/run-controller';
import { THEME } from '../shared/theme';
import { drawBars } from './bars-renderer';

export const MAX_RACERS = 4;
export const DEFAULT_RACERS = ['bubble', 'insertion', 'merge', 'quick'];
const GOLD = '#f6c850';

export interface Standing {
  place: string;
  gold: boolean;
  name: string;
  comparisons: number;
  moves: number;
  total: string;
  limit: boolean;
}

/**
 * The sorting tab's race (as the desktop RaceView): 2 to 4 sorting algorithms on the same input in
 * lanes above each other, on one clock that counts operations. Whoever does the least work wins.
 */
export class SortRaceModel {
  readonly race = new SortRace();
  readonly ctrl = new RaceController(this.race);
  readonly chosen = signal<readonly string[]>(DEFAULT_RACERS);
  private maxValue = 1;

  readonly racers = computed((): SortAlgorithm[] =>
    SORT_ALGORITHMS.filter((a) => this.chosen().includes(a.id)),
  );
  /** The largest input every chosen algorithm accepts (bogo sort: 7) */
  readonly maxSize = computed(() => Math.min(2000, ...this.racers().map((a) => a.maxSize ?? 300)));

  private follow<T>(fn: () => T) {
    return computed(() => {
      this.ctrl.version();
      return fn();
    });
  }

  readonly caption = this.follow((): Caption => {
    const race = this.race;
    if (race.laneCount === 0)
      return [{ text: 'Choose the racers on the left', colour: THEME.muted }];
    if (race.tick === 0) {
      return [
        { text: 'Press ' },
        { text: 'Play', colour: THEME.compare },
        { text: ': every racer does one operation per tick' },
      ];
    }
    const done = [...Array(race.laneCount).keys()]
      .filter((i) => race.finished(i))
      .sort((a, b) => race.place(a) - race.place(b));
    if (done.length === race.laneCount) {
      return [
        { text: 'Winner: ' },
        { text: race.lane(done[0]).name, colour: GOLD },
        { text: ` with ${race.total(done[0])} operations` },
        { text: `   ·   the last one needed ${race.length()}`, colour: THEME.muted },
      ];
    }
    const caption: Caption = [{ text: `Operation ${race.tick}` }];
    if (!done.length) caption.push({ text: '   ·   nobody has finished yet', colour: THEME.muted });
    else {
      caption.push({ text: '   ·   first: ' });
      caption.push({ text: race.lane(done[0]).name, colour: GOLD });
      caption.push({ text: ` (${race.total(done[0])} operations)`, colour: THEME.muted });
    }
    return caption;
  });

  readonly standings = this.follow((): Standing[] => {
    const race = this.race;
    const rows: (Standing & { order: number })[] = [];
    for (let i = 0; i < race.laneCount; i++) {
      const s = race.lane(i).player.state;
      const place = race.place(i);
      const total = race.total(i);
      rows.push({
        place: place ? `${place}.` : '…',
        gold: place === 1,
        name: race.lane(i).name,
        comparisons: s.comparisons,
        moves: s.swaps + s.writes + s.auxWrites,
        total: total >= 0 ? String(total) : `${race.lane(i).workAfter.at(-1)}+`,
        limit: race.limitReached(i),
        order: place || 99,
      });
    }
    return rows.sort((a, b) => a.order - b.order);
  });

  toggle(id: string, on: boolean): void {
    const now = this.chosen();
    if (on && !now.includes(id) && now.length < MAX_RACERS) this.chosen.set([...now, id]);
    if (!on) this.chosen.set(now.filter((x) => x !== id));
  }

  /** A new race of the chosen algorithms on this input, at operation 0 */
  start(input: readonly number[]): void {
    this.maxValue = Math.max(1, ...input);
    this.race.start(this.racers(), input);
    this.ctrl.reset();
  }

  draw(ctx: CanvasRenderingContext2D, w: number, h: number): void {
    const race = this.race;
    const progress = this.ctrl.tickProgress();
    drawLanes(
      ctx,
      w,
      h,
      race,
      (i) => SortRace.work(race.lane(i).player.state),
      (i, box) => {
        const player = race.lane(i).player;
        // Only the racers whose operation count just changed animate
        const moved = SortRace.work(player.state) === race.tick && this.ctrl.lastForward;
        ctx.save();
        ctx.translate(box.x, box.y - 22);
        drawBars(ctx, box.width, box.height + 22, {
          state: player.state,
          event: race.finished(i) && player.atEnd() ? null : player.current(),
          forward: true,
          progress: moved ? progress : 1,
          usesAux: false,
          usesCounts: false,
          showNumbers: false,
          hoverRange: null,
          time: 0,
          maxValue: this.maxValue,
          keepBackground: true,
        });
        ctx.restore();
      },
    );
  }
}
