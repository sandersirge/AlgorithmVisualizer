import { Event, EventType } from './event';
import { Distribution, makeData } from './random';
import { SortTracer } from './sort-state';
import { SortAlgorithm } from './sorts';

/** The work one sorting run did, counted from its events like SortState counts them */
export class SortCounts {
  comparisons = 0;
  swaps = 0;
  writes = 0; // into the array (Set events)
  helperWrites = 0; // into aux and counts
  steps = 0; // all events

  add(e: Event): void {
    this.steps++;
    switch (e.type) {
      case EventType.Compare:
        this.comparisons++;
        break;
      case EventType.Swap:
        this.swaps++;
        break;
      case EventType.Set:
        this.writes++;
        break;
      case EventType.AuxSet:
      case EventType.CountSet:
        this.helperWrites++;
        break;
      default:
        break;
    }
  }
}

/** What the benchmark chart plots */
export enum BenchmarkMetric {
  Comparisons,
  Moves,
  Steps,
}
export const ALL_METRICS = [
  BenchmarkMetric.Comparisons,
  BenchmarkMetric.Moves,
  BenchmarkMetric.Steps,
];

export function metricName(metric: BenchmarkMetric): string {
  switch (metric) {
    case BenchmarkMetric.Comparisons:
      return 'comparisons';
    case BenchmarkMetric.Moves:
      return 'swaps and writes';
    case BenchmarkMetric.Steps:
      return 'all steps';
  }
}

/** Comparisons; swaps + writes + helper writes; or every step */
export function metricValue(counts: SortCounts, metric: BenchmarkMetric): number {
  switch (metric) {
    case BenchmarkMetric.Comparisons:
      return counts.comparisons;
    case BenchmarkMetric.Moves:
      return counts.swaps + counts.writes + counts.helperWrites;
    case BenchmarkMetric.Steps:
      return counts.steps;
  }
}

/** Input sizes from 8 up to at most maxSize, about sqrt(2) apart (8, 11, 16, 23, 32, 45, 64, ...) */
export function benchmarkSizes(maxSize: number): number[] {
  const sizes: number[] = [];
  for (let k = 0; ; k++) {
    // 8 * sqrt(2)^k, rounded half away from zero as std::lround; the powers of two come out exact
    const size = Math.round(8 * Math.pow(2, k / 2));
    if (size > maxSize) break;
    sizes.push(size);
  }
  return sizes;
}

/** "950", "4.3k", "12k", "1.2M": short numbers for chart axes */
export function shortCount(value: number): string {
  let magnitude = Math.abs(value);
  if (magnitude < 999.5) return value.toFixed(0);
  const suffixes = ['k', 'M', 'G', 'T'];
  let index = -1;
  // 999.5k would print as "1000k": go on to the next unit
  while (magnitude >= 999.5 && index < 3) {
    magnitude /= 1000;
    value /= 1000;
    index++;
  }
  // One decimal below 10 ("4.3k", but "1k" rather than "1.0k"), none above ("12k")
  if (magnitude < 9.95) {
    let text = value.toFixed(1);
    if (text.endsWith('.0')) text = text.slice(0, -2);
    return text + suffixes[index];
  }
  return value.toFixed(0) + suffixes[index];
}

export interface BenchmarkPoint {
  size: number;
  counts: SortCounts;
}
export interface BenchmarkSeries {
  algorithm: SortAlgorithm;
  points: BenchmarkPoint[]; // finished runs, by size
  stoppedAt: number; // the size whose run hit the limit, 0 = none
}

/**
 * Runs sorting algorithms on random inputs of growing size and counts their work, a little at a
 * time (run() does a bounded amount), so the page stays responsive while it measures, as the
 * desktop app's SortBenchmark (inc/core/benchmark.hpp). Every algorithm sees the same input for a
 * size. A run that needs more than `limit` events stops the algorithm's series.
 */
export class SortBenchmark {
  static readonly DEFAULT_LIMIT = 4_000_000;

  readonly series: BenchmarkSeries[];
  private readonly jobs: { series: number; size: number }[] = [];
  private next = 0;
  private generator: Iterator<Event> | null = null;
  private counts = new SortCounts();

  constructor(
    algorithms: readonly SortAlgorithm[],
    readonly sizes: readonly number[],
    readonly distribution: Distribution,
    private readonly seed: number,
    private readonly limit = SortBenchmark.DEFAULT_LIMIT,
  ) {
    this.series = algorithms.map((algorithm) => ({ algorithm, points: [], stoppedAt: 0 }));
    // All algorithms at one size before the next size: the chart fills from left to right
    for (const size of sizes) {
      for (let s = 0; s < this.series.length; s++) this.jobs.push({ series: s, size });
    }
    this.startNext();
  }

  /** Processes up to `events` events. Returns false when everything is measured. */
  run(events: number): boolean {
    for (let done = 0; done < events && !this.finished();) {
      const result = this.generator!.next();
      if (result.done) {
        const job = this.jobs[this.next];
        this.series[job.series].points.push({ size: job.size, counts: this.counts });
        this.next++;
        this.startNext();
        continue;
      }
      this.counts.add(result.value);
      done++;
      if (this.counts.steps >= this.limit) {
        const job = this.jobs[this.next];
        this.series[job.series].stoppedAt = job.size;
        this.next++;
        this.startNext();
      }
    }
    return !this.finished();
  }

  finished(): boolean {
    return this.next >= this.jobs.length;
  }
  /** 0..1, by the number of runs done (slow sorts make it uneven) */
  progress(): number {
    return this.jobs.length === 0 ? 1 : this.next / this.jobs.length;
  }
  /** The run being measured now ("Merge sort, n = 512"), empty when finished */
  current(): string {
    if (this.finished()) return '';
    const job = this.jobs[this.next];
    return `${this.series[job.series].algorithm.name}, n = ${job.size}`;
  }

  /** Starts the next job that is still needed. Returns false when there is none. */
  private startNext(): boolean {
    this.generator = null;
    while (
      this.next < this.jobs.length &&
      this.series[this.jobs[this.next].series].stoppedAt !== 0
    ) {
      this.next++; // this algorithm already hit the limit at a smaller size
    }
    if (this.next >= this.jobs.length) return false;
    const job = this.jobs[this.next];
    const tracer = new SortTracer(makeData(job.size, this.distribution, this.seed));
    this.generator = this.series[job.series].algorithm.run(tracer);
    this.counts = new SortCounts();
    return true;
  }
}
