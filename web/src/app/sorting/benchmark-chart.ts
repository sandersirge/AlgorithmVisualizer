import {
  BenchmarkMetric,
  SortBenchmark,
  metricName,
  metricValue,
  shortCount,
} from '../core/benchmark';
import { distributionName } from '../core/random';
import { THEME, easeOut, withAlpha } from '../shared/theme';

/** Series colours, in the order the algorithms are listed (as the desktop app) */
export const SERIES_COLOURS = [
  '#eb6e5a',
  '#f0c846',
  '#5abe78',
  '#46b9c3',
  '#788ceb',
  '#c878e6',
  '#e69646',
  '#96c85a',
  '#dc5a8c',
  '#6eaaaa',
];
const GRID = 'rgba(255,255,255,0.09)';
const REFERENCE = 'rgba(200,205,220,0.45)';
const POINT_FADE = 350;

/** The comparison curves: n, n log2 n and n² */
export const REFERENCES: { label: string; value: (n: number) => number }[] = [
  { label: 'n', value: (n) => n },
  { label: 'n log n', value: (n) => n * Math.log2(n) },
  { label: 'n²', value: (n) => n * n },
];

export function seriesColour(index: number): string {
  return SERIES_COLOURS[index % SERIES_COLOURS.length];
}

export interface ChartHover {
  size: number;
  x: number;
  y: number;
}

/**
 * Draws the benchmark on log-log axes: a curve per algorithm, the reference curves dashed, a legend,
 * and the numbers at the size under the mouse. New points grow in.
 */
export class BenchmarkChart {
  private seen = new Map<string, number>(); // "series:size" -> when it appeared
  private sizeX: { size: number; x: number }[] = [];

  /** The size whose column is nearest to x, or 0 outside the plot */
  sizeAt(x: number, y: number): number {
    if (!this.plot || y < this.plot.top || y > this.plot.bottom) return 0;
    if (x < this.plot.left - 10 || x > this.plot.right + 10) return 0;
    let best = 0;
    let distance = Infinity;
    for (const s of this.sizeX) {
      if (Math.abs(s.x - x) < distance) {
        distance = Math.abs(s.x - x);
        best = s.size;
      }
    }
    return best;
  }

  private plot: { left: number; top: number; right: number; bottom: number } | null = null;

  reset(): void {
    this.seen.clear();
  }

  draw(
    ctx: CanvasRenderingContext2D,
    w: number,
    h: number,
    benchmark: SortBenchmark,
    metric: BenchmarkMetric,
    highlighted: string,
    hover: ChartHover | null,
  ): void {
    const now = performance.now();
    ctx.clearRect(0, 0, w, h);
    const series = benchmark.series;

    // Title
    const title = `${metricName(metric)} by input size  ·  ${distributionName(benchmark.distribution)} input`;
    ctx.font = '600 15px system-ui';
    ctx.fillStyle = THEME.text;
    ctx.textAlign = 'left';
    ctx.textBaseline = 'top';
    ctx.fillText(title[0].toUpperCase() + title.slice(1), 14, 10);

    ctx.font = '13px system-ui';
    let legendWidth = 130;
    for (const s of series)
      legendWidth = Math.max(legendWidth, ctx.measureText(s.algorithm.name).width + 44);
    const plot = { left: 64, top: 48, right: w - legendWidth - 24, bottom: h - 48 };
    this.plot = plot;
    if (plot.right - plot.left < 120 || plot.bottom - plot.top < 80) return;

    // Ranges: x over the sizes, y over the measured values (whole decades)
    const sizes = benchmark.sizes;
    const xLo = Math.log2(8);
    const xHi = Math.log2(Math.max(16, sizes.length ? sizes[sizes.length - 1] : 16));
    let maxValue = 10;
    let minValue = Infinity;
    for (const s of series) {
      for (const p of s.points) {
        const v = metricValue(p.counts, metric);
        if (v > 0) {
          maxValue = Math.max(maxValue, v);
          minValue = Math.min(minValue, v);
        }
      }
    }
    minValue = Math.min(minValue, 8);
    const yLo = Math.floor(Math.log10(minValue));
    let yHi = Math.ceil(Math.log10(maxValue * 1.5));
    if (yHi - yLo < 2) yHi = yLo + 2;
    const toX = (n: number): number =>
      plot.left + ((Math.log2(n) - xLo) / (xHi - xLo)) * (plot.right - plot.left);
    const toY = (v: number): number =>
      plot.bottom - ((Math.log10(v) - yLo) / (yHi - yLo)) * (plot.bottom - plot.top);
    this.sizeX = sizes.map((size) => ({ size, x: toX(size) }));

    // Grid and axis labels
    ctx.font = '11px system-ui';
    ctx.lineWidth = 1;
    ctx.strokeStyle = GRID;
    ctx.fillStyle = THEME.muted;
    ctx.textBaseline = 'middle';
    ctx.textAlign = 'right';
    for (let decade = yLo; decade <= yHi + 1e-9; decade++) {
      const y = toY(10 ** decade);
      line(ctx, plot.left, y, plot.right, y);
      ctx.fillText(shortCount(10 ** decade), plot.left - 8, y);
    }
    ctx.textAlign = 'center';
    ctx.textBaseline = 'top';
    for (let power = xLo; power <= xHi + 1e-9; power++) {
      const n = 2 ** power;
      const x = toX(n);
      line(ctx, x, plot.top, x, plot.bottom);
      ctx.fillText(String(n), x, plot.bottom + 6);
    }
    ctx.strokeStyle = 'rgba(255,255,255,0.16)';
    ctx.strokeRect(plot.left, plot.top, plot.right - plot.left, plot.bottom - plot.top);
    ctx.fillText('n (input size)', (plot.left + plot.right) / 2, plot.bottom + 24);

    ctx.save();
    ctx.beginPath();
    ctx.rect(plot.left, plot.top, plot.right - plot.left, plot.bottom - plot.top);
    ctx.clip();
    // Reference curves, labelled where they leave the plot
    ctx.setLineDash([6, 5]);
    ctx.strokeStyle = REFERENCE;
    ctx.lineWidth = 1.5;
    ctx.textAlign = 'right';
    ctx.textBaseline = 'bottom';
    ctx.fillStyle = REFERENCE;
    for (const reference of REFERENCES) {
      ctx.beginPath();
      let label = { x: plot.left, y: plot.bottom };
      for (let i = 0; i <= 40; i++) {
        const n = 2 ** (xLo + ((xHi - xLo) * i) / 40);
        const x = toX(n);
        const y = toY(reference.value(n));
        if (i === 0) ctx.moveTo(x, y);
        else ctx.lineTo(x, y);
        if (y >= plot.top + 4) label = { x, y };
      }
      ctx.stroke();
      ctx.fillText(reference.label, label.x - 4, label.y - 2);
    }
    ctx.setLineDash([]);

    // The series; the highlighted one last, on top
    const anyHighlight = series.some((s) => s.algorithm.id === highlighted);
    const order = series
      .map((_, i) => i)
      .sort(
        (a, b) =>
          Number(series[a].algorithm.id === highlighted) -
          Number(series[b].algorithm.id === highlighted),
      );
    for (const i of order) {
      const s = series[i];
      const strong = s.algorithm.id === highlighted;
      const colour = anyHighlight && !strong ? withAlpha(seriesColour(i), 0.6) : seriesColour(i);
      const points: { x: number; y: number; grow: number }[] = [];
      for (const p of s.points) {
        const v = metricValue(p.counts, metric);
        if (v <= 0) continue; // log axes: zero (e.g. counting sort's comparisons) is not drawn
        const key = `${s.algorithm.id}:${p.size}`;
        if (!this.seen.has(key)) this.seen.set(key, now);
        const grow = easeOut(Math.min(1, (now - this.seen.get(key)!) / POINT_FADE));
        points.push({ x: toX(p.size), y: toY(v), grow });
      }
      ctx.strokeStyle = colour;
      ctx.lineWidth = strong ? 3.5 : 2;
      ctx.lineJoin = 'round';
      ctx.beginPath();
      points.forEach((p, k) => {
        if (k === 0) ctx.moveTo(p.x, p.y);
        else {
          // The newest segment grows out of the previous point
          const prev = points[k - 1];
          ctx.lineTo(prev.x + (p.x - prev.x) * p.grow, prev.y + (p.y - prev.y) * p.grow);
        }
      });
      ctx.stroke();
      ctx.fillStyle = colour;
      for (const p of points) {
        ctx.beginPath();
        ctx.arc(
          p.x,
          p.y,
          (strong ? 4 : 2.8) * (0.4 + 0.6 * p.grow) + (1 - p.grow) * 4,
          0,
          Math.PI * 2,
        );
        ctx.fill();
      }
      if (s.stoppedAt > 0 && points.length) {
        // An arrow up: the next size needed more steps than the limit
        const p = points[points.length - 1];
        ctx.beginPath();
        ctx.moveTo(p.x, p.y - 14);
        ctx.lineTo(p.x - 5, p.y - 6);
        ctx.lineTo(p.x + 5, p.y - 6);
        ctx.fill();
      }
    }

    // Hover column
    if (hover && hover.size > 0) {
      const x = toX(hover.size);
      ctx.strokeStyle = 'rgba(255,255,255,0.3)';
      ctx.lineWidth = 1;
      line(ctx, x, plot.top, x, plot.bottom);
    }
    ctx.restore();

    // Legend
    let y = plot.top;
    const lx = plot.right + 20;
    ctx.textAlign = 'left';
    ctx.textBaseline = 'top';
    series.forEach((s, i) => {
      const strong = s.algorithm.id === highlighted;
      ctx.strokeStyle = seriesColour(i);
      ctx.lineWidth = strong ? 3.5 : 2;
      line(ctx, lx, y + 8, lx + 18, y + 8);
      ctx.font = strong ? '600 13px system-ui' : '13px system-ui';
      ctx.fillStyle = strong ? '#ffffff' : '#d2d6e2';
      ctx.fillText(s.algorithm.name, lx + 24, y);
      y += 18;
      let note = '';
      if (s.stoppedAt > 0) note = `stops at n = ${s.stoppedAt}`;
      else if (s.points.length && metricValue(s.points[s.points.length - 1].counts, metric) === 0)
        note = `no ${metricName(metric)}`;
      if (note) {
        ctx.font = '11px system-ui';
        ctx.fillStyle = THEME.muted;
        ctx.fillText(note, lx + 24, y);
        y += 15;
      }
      y += 4;
    });
    if (!series.length) {
      ctx.font = '14px system-ui';
      ctx.fillStyle = THEME.muted;
      ctx.fillText('Tick some algorithms under Compare (left).', plot.left + 20, plot.top + 20);
    }

    if (hover && hover.size > 0) this.tooltip(ctx, w, h, benchmark, metric, hover);
  }

  private tooltip(
    ctx: CanvasRenderingContext2D,
    w: number,
    h: number,
    benchmark: SortBenchmark,
    metric: BenchmarkMetric,
    hover: ChartHover,
  ): void {
    const rows: { name: string; value: number; colour: string }[] = [];
    benchmark.series.forEach((s, i) => {
      for (const p of s.points) {
        if (p.size === hover.size)
          rows.push({
            name: s.algorithm.name,
            value: metricValue(p.counts, metric),
            colour: seriesColour(i),
          });
      }
    });
    rows.sort((a, b) => b.value - a.value);
    const lines: { left: string; right: string; colour: string }[] = [
      { left: `n = ${hover.size}`, right: metricName(metric), colour: THEME.text },
      ...rows.map((r) => ({ left: r.name, right: r.value.toLocaleString('en'), colour: r.colour })),
    ];
    if (!rows.length) lines.push({ left: 'not measured yet', right: '', colour: THEME.muted });
    for (const reference of REFERENCES) {
      lines.push({
        left: reference.label,
        right: Math.round(reference.value(hover.size)).toLocaleString('en'),
        colour: THEME.muted,
      });
    }
    ctx.font = '12px system-ui';
    const width = 250;
    const height = lines.length * 17 + 12;
    let x = hover.x + 16;
    let y = hover.y + 12;
    if (x + width > w - 4) x = hover.x - width - 16;
    if (y + height > h - 4) y = h - height - 4;
    ctx.fillStyle = 'rgba(24,26,32,0.94)';
    ctx.strokeStyle = 'rgba(255,255,255,0.15)';
    ctx.beginPath();
    ctx.roundRect(x, y, width, height, 6);
    ctx.fill();
    ctx.stroke();
    ctx.textBaseline = 'top';
    lines.forEach((l, k) => {
      ctx.fillStyle = l.colour;
      ctx.textAlign = 'left';
      ctx.fillText(l.left, x + 10, y + 7 + k * 17);
      ctx.textAlign = 'right';
      ctx.fillText(l.right, x + width - 10, y + 7 + k * 17);
    });
  }
}

function line(ctx: CanvasRenderingContext2D, x1: number, y1: number, x2: number, y2: number): void {
  ctx.beginPath();
  ctx.moveTo(x1, y1);
  ctx.lineTo(x2, y2);
  ctx.stroke();
}
