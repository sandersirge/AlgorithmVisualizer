import { Race } from '../core/race';
import { ordinal } from './race-controller';
import { THEME, font, readable, textScale, withAlpha } from './theme';

const HEADER = 26; // at text size 100%

/** Where a lane's content goes, in canvas pixels */
export interface LaneBox {
  x: number;
  y: number;
  width: number;
  height: number;
}

/**
 * Draws the racers of a race: a box per racer with its name, its operations or place and a
 * progress line; `content` draws the racer's own picture (bars, a grid) inside the box. Lanes are
 * stacked (sorting) or side by side in a 2x2 layout (`columns` = 2, grids).
 */
export function drawLanes<S>(
  ctx: CanvasRenderingContext2D,
  w: number,
  h: number,
  race: Race<S>,
  work: (lane: number) => number,
  content: (lane: number, box: LaneBox) => void,
  columns = 1,
): void {
  ctx.clearRect(0, 0, w, h);
  const count = race.laneCount;
  if (count === 0) {
    ctx.fillStyle = THEME.muted;
    ctx.font = font(15);
    ctx.textAlign = 'center';
    ctx.fillText('Choose the racers on the left', w / 2, h / 2);
    return;
  }
  const gap = 10;
  const pad = 12;
  const cols = Math.min(columns, count);
  const rows = Math.ceil(count / cols);
  const laneWidth = (w - 2 * pad - gap * (cols - 1)) / cols;
  const laneHeight = (h - 2 * pad - gap * (rows - 1)) / rows;
  const header = HEADER * textScale();
  for (let i = 0; i < count; i++) {
    const x = pad + (i % cols) * (laneWidth + gap);
    const y = pad + Math.floor(i / cols) * (laneHeight + gap);
    const place = race.place(i);
    ctx.fillStyle = place > 0 ? THEME.laneDone : THEME.lane;
    roundRect(ctx, x, y, laneWidth, laneHeight, 8);
    ctx.fill();
    if (place === 1) {
      ctx.strokeStyle = withAlpha(THEME.gold, 0.55);
      ctx.lineWidth = 1.5;
      roundRect(ctx, x + 0.75, y + 0.75, laneWidth - 1.5, laneHeight - 1.5, 8);
      ctx.stroke();
    }

    // Header: name on the left, operations or place on the right
    ctx.font = font(13, '600');
    ctx.textBaseline = 'middle';
    ctx.textAlign = 'left';
    ctx.fillStyle = place === 1 ? readable(THEME.gold, THEME.laneDone) : THEME.text;
    ctx.fillText(race.lane(i).name, x + 10, y + header / 2 + 2);
    let status: string;
    if (race.limitReached(i) && race.finished(i)) status = 'stopped by the step limit';
    else if (place > 0)
      status = `${place === 1 ? '🏆 ' : ''}${ordinal(place)}  ·  ${race.total(i)} operations`;
    else status = `${work(i)} operations`;
    ctx.font = font(12);
    ctx.textAlign = 'right';
    ctx.fillStyle = place > 0 ? THEME.text : THEME.muted;
    ctx.fillText(status, x + laneWidth - 10, y + header / 2 + 2);
    ctx.textBaseline = 'alphabetic';

    // Progress of this racer through its run (when its total is known)
    const total = race.total(i);
    if (total > 0) {
      const done = Math.min(1, work(i) / total);
      ctx.fillStyle = withAlpha(THEME.muted, 0.15);
      ctx.fillRect(x + 10, y + header + 2, laneWidth - 20, 2);
      ctx.fillStyle = place > 0 ? THEME.sorted : THEME.frontier;
      ctx.fillRect(x + 10, y + header + 2, (laneWidth - 20) * done, 2);
    }

    ctx.save();
    ctx.beginPath();
    ctx.rect(x, y + header + 6, laneWidth, laneHeight - header - 6);
    ctx.clip();
    content(i, { x, y: y + header + 6, width: laneWidth, height: laneHeight - header - 6 });
    ctx.restore();
  }
}

function roundRect(
  ctx: CanvasRenderingContext2D,
  x: number,
  y: number,
  w: number,
  h: number,
  r: number,
): void {
  ctx.beginPath();
  ctx.roundRect(x, y, w, h, r);
}
