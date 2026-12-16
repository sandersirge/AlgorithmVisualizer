import { computed, signal } from '@angular/core';
import { Grid } from '../core/grid';
import { PATH_ALGORITHMS, PathAlgorithm } from '../core/paths';
import { PathRace } from '../core/race';
import { RaceController } from '../shared/race-controller';
import { drawLanes } from '../shared/race-lanes';
import { Caption } from '../shared/run-controller';
import { THEME } from '../shared/theme';
import { GridRenderer } from './grid-renderer';

export const MAX_RACERS = 4;
export const DEFAULT_RACERS = ['bfs', 'dijkstra', 'astar', 'jps'];
const GOLD = '#f6c850';

export interface PathStanding {
  place: string;
  gold: boolean;
  name: string;
  path: string;
  cheapest: boolean;
  ops: string;
  limit: boolean;
}

/**
 * The grid tab's race (as the desktop GridRaceView): 2 to 4 path searches on the same grid, side by
 * side, on one clock that counts cell operations. The search that touches the fewest cells finishes
 * first; the standings show whether its path is also the cheapest.
 */
export class GridRaceModel {
  readonly race = new PathRace();
  readonly ctrl = new RaceController(this.race);
  readonly chosen = signal<readonly string[]>(DEFAULT_RACERS);
  private renderers: GridRenderer[] = [];
  private runId = 0;

  readonly racers = computed((): PathAlgorithm[] =>
    PATH_ALGORITHMS.filter((a) => this.chosen().includes(a.id)),
  );

  private follow<T>(fn: () => T) {
    return computed(() => {
      this.ctrl.version();
      return fn();
    });
  }

  /** The found path as "steps, cost" ("no path", "searching") */
  pathText(lane: number): string {
    if (!this.race.finished(lane)) return 'searching';
    const path = this.race.path(lane);
    if (!path.length) return 'no path';
    return `${path.length - 1} steps, cost ${(this.race.pathCost(lane) / 10).toFixed(1)}`;
  }

  readonly caption = this.follow((): Caption => {
    const race = this.race;
    if (race.laneCount === 0)
      return [{ text: 'Choose the racers on the left', colour: THEME.muted }];
    if (race.tick === 0) {
      return [
        { text: 'Press ' },
        { text: 'Play', colour: THEME.path },
        { text: ': every search touches one cell per tick' },
      ];
    }
    const done = [...Array(race.laneCount).keys()]
      .filter((i) => race.finished(i))
      .sort((a, b) => race.place(a) - race.place(b));
    if (done.length === race.laneCount) {
      return [
        { text: 'Winner: ' },
        { text: race.lane(done[0]).name, colour: GOLD },
        { text: ` after ${race.total(done[0])} cell operations` },
        { text: `   ·   ${this.pathText(done[0])}`, colour: THEME.muted },
      ];
    }
    const caption: Caption = [{ text: `Operation ${race.tick}` }];
    if (!done.length) caption.push({ text: '   ·   still searching', colour: THEME.muted });
    else {
      caption.push({ text: '   ·   first: ' });
      caption.push({ text: race.lane(done[0]).name, colour: GOLD });
      caption.push({ text: ` (${this.pathText(done[0])})`, colour: THEME.muted });
    }
    return caption;
  });

  readonly standings = this.follow((): PathStanding[] => {
    const race = this.race;
    // The cheapest path among the finished racers
    let cheapest = Infinity;
    for (let i = 0; i < race.laneCount; i++) {
      if (race.finished(i) && race.path(i).length)
        cheapest = Math.min(cheapest, this.race.pathCost(i));
    }
    const rows: (PathStanding & { order: number })[] = [];
    for (let i = 0; i < race.laneCount; i++) {
      const place = race.place(i);
      const total = race.total(i);
      rows.push({
        place: place ? `${place}.` : '…',
        gold: place === 1,
        name: race.lane(i).name,
        path: this.pathText(i),
        cheapest: race.finished(i) && race.path(i).length > 0 && this.race.pathCost(i) === cheapest,
        ops: total >= 0 ? String(total) : `${race.lane(i).workAfter.at(-1)}+`,
        limit: race.limitReached(i),
        order: place || 99,
      });
    }
    return rows.sort((a, b) => a.order - b.order);
  });

  toggle(id: string, on: boolean): void {
    const now = this.chosen();
    if (on && !now.includes(id) && now.length < MAX_RACERS) {
      this.chosen.set(PATH_ALGORITHMS.map((a) => a.id).filter((x) => x === id || now.includes(x)));
    }
    if (!on) this.chosen.set(now.filter((x) => x !== id));
  }

  /** A new race of the chosen searches on a copy of this grid, at operation 0 */
  start(grid: Grid): void {
    this.race.start(this.racers(), grid);
    this.renderers = this.racers().map(() => new GridRenderer());
    this.runId++;
    this.ctrl.reset();
  }

  draw(ctx: CanvasRenderingContext2D, w: number, h: number): void {
    const race = this.race;
    drawLanes(
      ctx,
      w,
      h,
      race,
      (i) => race.work(i),
      (i, box) => {
        const player = race.lane(i).player;
        ctx.save();
        ctx.translate(box.x, box.y);
        this.renderers[i]?.draw(ctx, box.width, box.height, {
          grid: race.grid,
          state: player.state,
          current: player.current(),
          path: race.finished(i) ? race.path(i) : [],
          atEnd: race.finished(i),
          runId: this.runId,
          showNumbers: false,
          showTree: false,
          format: (d) => String(d),
          hoverCell: -1,
          callCells: [],
          hoveredCall: -1,
          keepBackground: true,
        });
        ctx.restore();
      },
      race.laneCount === 1 ? 1 : 2,
    );
  }
}
