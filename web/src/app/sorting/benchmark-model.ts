import { computed, signal } from '@angular/core';
import {
  BenchmarkMetric,
  SortBenchmark,
  benchmarkSizes,
  metricValue,
  shortCount,
} from '../core/benchmark';
import { Distribution } from '../core/random';
import { SORT_ALGORITHMS } from '../core/sorts';
import { FrameLoop } from '../shared/race-controller';
import { BenchmarkChart, ChartHover } from './benchmark-chart';

export const MAX_SIZES = [256, 1024, 2048, 4096];
export const DEFAULT_SELECTION = [
  'bubble',
  'selection',
  'insertion',
  'shell',
  'merge',
  'quick',
  'heap',
];
export const LIMIT_TEXT = shortCount(SortBenchmark.DEFAULT_LIMIT);

export interface MeasuredRow {
  size: number;
  value: string;
  perNLogN: string;
  perN2: string;
}

/**
 * The sorting tab's benchmark (as the desktop BenchmarkView): runs the chosen sorts on growing inputs
 * (8 .. max n) and plots their comparisons, moves or steps on log-log axes next to n, n log n and
 * n². Measuring happens a slice per frame, so the chart grows while the page stays responsive.
 */
export class BenchmarkModel {
  readonly selected = signal<readonly string[]>(DEFAULT_SELECTION);
  readonly metric = signal(BenchmarkMetric.Comparisons);
  readonly order = signal(Distribution.Random);
  readonly maxSize = signal(1024);
  readonly running = signal(false);
  /** Bumped while measuring, a few times a second */
  readonly version = signal(0);
  readonly chart = new BenchmarkChart();
  hover: ChartHover | null = null;
  benchmark = new SortBenchmark([], [], Distribution.Random, 1);
  private started = false;
  private lastRefresh = 0;
  readonly loop = new FrameLoop((seconds) => this.update(seconds));

  private follow<T>(fn: () => T) {
    return computed(() => {
      this.version();
      return fn();
    });
  }

  readonly progress = this.follow(() => this.benchmark.progress());
  readonly current = this.follow(() => this.benchmark.current());
  readonly finished = this.follow(() => this.benchmark.finished());

  /** The table of the highlighted algorithm: null when it is not measured */
  measured(id: string): { rows: MeasuredRow[]; stoppedAt: number } | null {
    this.version();
    const series = this.benchmark.series.find((s) => s.algorithm.id === id);
    if (!series) return null;
    const metric = this.metric();
    return {
      stoppedAt: series.stoppedAt,
      rows: series.points.map((p) => {
        const v = metricValue(p.counts, metric);
        const n = p.size;
        return {
          size: n,
          value: v.toLocaleString('en'),
          perNLogN: (v / (n * Math.log2(n))).toFixed(2),
          perN2: (v / (n * n)).toFixed(3),
        };
      }),
    };
  }

  toggle(id: string, on: boolean): void {
    const now = this.selected();
    if (on && !now.includes(id))
      this.selected.set(
        SORT_ALGORITHMS.map((a) => a.id).filter((x) => x === id || now.includes(x)),
      );
    if (!on) this.selected.set(now.filter((x) => x !== id));
    this.start();
  }
  selectAll(on: boolean): void {
    this.selected.set(on ? SORT_ALGORITHMS.map((a) => a.id) : []);
    this.start();
  }

  /** Starts measuring again with the current choices */
  start(): void {
    const max = this.maxSize();
    const algorithms = SORT_ALGORITHMS.filter((a) => this.selected().includes(a.id));
    this.benchmark = new SortBenchmark(algorithms, benchmarkSizes(max), this.order(), 1);
    this.chart.reset();
    this.started = true;
    this.running.set(!this.benchmark.finished());
    this.version.update((v) => v + 1);
  }

  toggleRunning(): void {
    if (this.benchmark.finished()) this.start();
    else this.running.set(!this.running());
  }

  /** Measures everything at once (for pictures) */
  runToEnd(): void {
    if (!this.started) this.start();
    while (this.benchmark.run(1_000_000)) {
      /* measure */
    }
    this.running.set(false);
    this.version.update((v) => v + 1);
  }

  private update(seconds: number): void {
    if (!this.started) this.start(); // the first visit measures right away
    if (!this.running()) return;
    // About half a frame of work: the page stays responsive
    const deadline = performance.now() + Math.min(20, Math.max(4, seconds * 500));
    while (performance.now() < deadline) {
      if (!this.benchmark.run(5_000)) {
        this.running.set(false);
        break;
      }
    }
    const now = performance.now();
    if (!this.running() || now - this.lastRefresh > 150) {
      this.lastRefresh = now;
      this.version.update((v) => v + 1);
    }
  }
}
