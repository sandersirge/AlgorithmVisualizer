// Sorts that do not compare values: they count keys or digits and place values by the counts.
import { SortTracer } from '../sort-state';
import { Run, SortAlgorithm, complexity, div, finish } from './common';
import { insertionRange } from './insertion';

/**
 * Stable distribution of a[lo..hi] by bucket(value) in [0, buckets): count, prefix sums, place
 * from the right into aux, copy back. Leaves counts[b] = start of bucket b.
 */
function* distribute(
  t: SortTracer,
  lo: number,
  hi: number,
  buckets: number,
  bucket: (value: number) => number,
  lines: [number, number, number, number, number],
  phases: boolean,
): Run {
  const phase = (): void => {
    if (phases) t.beginStep();
  };
  phase();
  for (let b = 0; b < buckets; b++) {
    if (t.countAt(b) !== 0) yield t.setCount(b, 0, lines[0]);
  }
  for (let i = lo; i <= hi; i++) {
    const b = bucket(t.at(i));
    yield t.setCount(b, t.countAt(b) + 1, lines[1], i);
  }
  phase();
  let end = lo;
  for (let b = 0; b < buckets; b++) {
    end += t.countAt(b);
    yield t.setCount(b, end, lines[2]);
  }
  phase();
  for (let i = hi; i >= lo; i--) {
    const b = bucket(t.at(i));
    const position = t.countAt(b) - 1;
    yield t.setCount(b, position, lines[3], i);
    yield t.setAux(position, t.at(i), lines[3], i);
  }
  phase();
  for (let i = lo; i <= hi; i++) yield t.set(i, t.auxAt(i), lines[4], i);
}

function* countingSort(t: SortTracer): Run {
  yield* distribute(t, 0, t.size() - 1, t.maxKey + 1, (v) => t.key(v), [0, 0, 1, 2, 3], true);
  yield* finish(t);
}

const digitOf = (key: number, exp: number): number => div(key, exp) % 10;

/**
 * LSD radix sort in any base: one stable counting pass per digit, the least significant first.
 * phases: count / prefix sums / place / copy back are coarse steps too (base 256 often has one pass).
 */
function* radixLsd(t: SortTracer, base: number, phases = false): Run {
  // The counts array has max(16, largest key + 1, n) entries. No digit is larger than the largest
  // key, so base 256 uses only the buckets that fit (the rest would stay empty).
  const buckets = Math.min(base, t.counts.length);
  for (let exp = 1; div(t.maxKey, exp) > 0; exp *= base) {
    t.beginStep();
    yield t.message(`sorting by the digit worth ${exp}${base === 10 ? '' : ` (base ${base})`}`, 0);
    const e = exp;
    yield* distribute(
      t,
      0,
      t.size() - 1,
      buckets,
      (v) => div(t.key(v), e) % base,
      [1, 2, 3, 4, 5],
      phases,
    );
  }
}

function* radixLsdSort(t: SortTracer): Run {
  yield* radixLsd(t, 10);
  yield* finish(t);
}
function* radixLsdSort2(t: SortTracer): Run {
  yield* radixLsd(t, 2);
  yield* finish(t);
}
function* radixLsdSort16(t: SortTracer): Run {
  yield* radixLsd(t, 16);
  yield* finish(t);
}

function* radixLsdSort256(t: SortTracer): Run {
  yield* radixLsd(t, 256, true);
  yield* finish(t);
}

function* radixMsd(t: SortTracer, lo: number, hi: number, exp: number): Run {
  if (hi <= lo || exp === 0) return;
  t.beginStep();
  yield t.call(0, lo, hi, exp, 0);
  yield t.range(lo, hi, 0);
  yield* distribute(t, lo, hi, 10, (v) => digitOf(t.key(v), exp), [2, 2, 3, 4, 4], false);
  const starts = Array.from({ length: 10 }, (_, d) => t.countAt(d));
  for (let d = 0; d < 10; d++) {
    const start = starts[d];
    const end = d === 9 ? hi : starts[d + 1] - 1;
    yield* radixMsd(t, start, end, div(exp, 10));
  }
  yield t.ret(5);
}

function* radixMsdSort(t: SortTracer): Run {
  let exp = 1;
  while (div(t.maxKey, exp) >= 10) exp *= 10;
  yield* radixMsd(t, 0, t.size() - 1, exp);
  yield* finish(t);
}

function* bucketSort(t: SortTracer): Run {
  const n = t.size();
  const buckets = Math.max(1, Math.round(Math.sqrt(n)));
  const range = t.maxKey + 1;
  const bucketOf = (v: number): number => Math.trunc((t.key(v) * buckets) / range);
  yield t.message(`${buckets} buckets`, 0);
  yield* distribute(t, 0, n - 1, buckets, bucketOf, [1, 1, 2, 3, 4], true);
  const starts = Array.from({ length: buckets }, (_, b) => t.countAt(b));
  for (let b = 0; b < buckets; b++) {
    const start = starts[b];
    const end = b === buckets - 1 ? n - 1 : starts[b + 1] - 1;
    if (end > start) {
      t.beginStep();
      yield t.range(start, end, 5);
      yield* insertionRange(t, start, end, 5, 5, 5);
    }
  }
  yield* finish(t);
}

/*
 * Bead sort (gravity sort): every value is a row of beads on vertical rods, one bead on each of the
 * first `value` rods. The beads fall, so rod r holds as many beads as there are values > r
 * (counts[r]); the rows read from the bottom are then the values in order. Only for non-negative
 * integers, and it writes back the widths it reads, not the original values (rebuildsValues).
 */
function* beadSort(t: SortTracer): Run {
  const n = t.size();
  for (let i = 0; i < n; i++) {
    t.beginStep();
    for (let rod = 0; rod < t.keyAt(i); rod++) yield t.setCount(rod, t.countAt(rod) + 1, 0, i);
  }
  // Take the rows off from the bottom. Rods are never taller than the ones on their left, so a row
  // is the run of rods that still hold beads; counts[maxKey] is 0, which ends the run.
  for (let row = 0; row < n; row++) {
    t.beginStep();
    let width = 0;
    while (t.countAt(width) > 0) {
      yield t.setCount(width, t.countAt(width) - 1, 1);
      width++;
    }
    yield t.set(n - 1 - row, width, 2);
    yield t.markSorted(n - 1 - row, 2);
  }
  yield* finish(t);
}

const distributionBase = {
  family: 'Distribution',
  stable: true,
  inPlace: false,
  usesAux: true,
  usesCounts: true,
  maxSize: 2000,
};

export const distributionSorts: SortAlgorithm[] = [
  {
    ...distributionBase,
    id: 'counting',
    name: 'Counting sort',
    description:
      'Counts how often each value occurs (lower strip), turns the counts into positions with prefix sums and places every value directly at its position. No comparisons; k is the largest value.',
    pseudocode: [
      'for each value v: counts[v]++',
      "prefix sums: counts[v] = end of v's block",
      'for i = n-1 down to 0: aux[--counts[a[i]]] = a[i]',
      'copy aux back to a',
    ],
    complexity: complexity('O(n + k)', 'O(n + k)', 'O(n + k)', 'O(n + k)'),
    stepUnit: 'phase',
    run: countingSort,
  },
  {
    ...distributionBase,
    id: 'radix_lsd',
    name: 'Radix sort (LSD)',
    description:
      'Sorts by the last decimal digit, then the tens, then the hundreds, each pass a stable counting sort on one digit. Because each pass is stable, the order of the earlier digits survives. d = number of digits.',
    pseudocode: [
      'for exp = 1, 10, 100, ... (while max / exp > 0):',
      '  counts[0..9] = 0',
      '  for each a[i]: counts[digit(a[i], exp)]++',
      '  prefix sums over counts',
      '  for i = n-1 down to 0: aux[--counts[digit]] = a[i]',
      '  copy aux back to a',
    ],
    complexity: complexity('O(d n)', 'O(d n)', 'O(d n)', 'O(n + 10)'),
    stepUnit: 'digit',
    run: radixLsdSort,
  },
  {
    ...distributionBase,
    id: 'radix_lsd_2',
    name: 'Radix sort (LSD, base 2)',
    description:
      'LSD radix sort on binary digits: each pass splits the values by one bit, zeros before ones, keeping their order. Ten passes for keys up to 999 (against three in base 10), but only two buckets each.',
    pseudocode: [
      'for exp = 1, 2, 4, ... (while max / exp > 0):',
      '  counts[0..1] = 0',
      '  for each a[i]: counts[bit(a[i], exp)]++',
      '  prefix sums over counts',
      '  for i = n-1 down to 0: aux[--counts[bit]] = a[i]',
      '  copy aux back to a',
    ],
    complexity: complexity('O(b n)', 'O(b n)', 'O(b n)', 'O(n + 2)'),
    stepUnit: 'bit',
    run: radixLsdSort2,
  },
  {
    ...distributionBase,
    id: 'radix_lsd_16',
    name: 'Radix sort (LSD, base 16)',
    description:
      'LSD radix sort on hexadecimal digits: 16 buckets per pass, so keys up to 999 need only three passes. Real implementations use base 256 (one byte per pass).',
    pseudocode: [
      'for exp = 1, 16, 256, ... (while max / exp > 0):',
      '  counts[0..15] = 0',
      '  for each a[i]: counts[hexdigit(a[i], exp)]++',
      '  prefix sums over counts',
      '  for i = n-1 down to 0: aux[--counts[digit]] = a[i]',
      '  copy aux back to a',
    ],
    complexity: complexity('O(d n)', 'O(d n)', 'O(d n)', 'O(n + 16)'),
    stepUnit: 'digit',
    run: radixLsdSort16,
  },
  {
    ...distributionBase,
    id: 'radix_lsd_256',
    name: 'Radix sort (LSD, base 256)',
    description:
      'LSD radix sort on bytes, as real implementations do: 256 buckets per pass, so keys below 256 need one pass (a counting sort) and keys up to 65535 two. The counts strip shows only the buckets up to the largest key; the others stay empty.',
    pseudocode: [
      'for exp = 1, 256, 65536, ... (while max / exp > 0):',
      '  counts[0..255] = 0',
      '  for each a[i]: counts[byte(a[i], exp)]++',
      '  prefix sums over counts',
      '  for i = n-1 down to 0: aux[--counts[byte]] = a[i]',
      '  copy aux back to a',
    ],
    complexity: complexity('O(d n)', 'O(d n)', 'O(d n)', 'O(n + 256)'),
    stepUnit: 'phase',
    run: radixLsdSort256,
  },
  {
    ...distributionBase,
    id: 'radix_msd',
    name: 'Radix sort (MSD)',
    description:
      'Sorts by the first (most significant) digit into 10 buckets, then sorts each bucket by the next digit, recursively. Like sorting words in a dictionary letter by letter.',
    pseudocode: [
      'msd(lo, hi, exp):',
      '  if hi <= lo or exp == 0: return',
      '  count the digits of a[lo..hi] at exp',
      "  prefix sums: where each digit's bucket starts",
      '  distribute a[lo..hi] into aux by digit, copy back',
      '  for each digit bucket: msd(bucket, exp / 10)',
    ],
    complexity: complexity('O(d n)', 'O(d n)', 'O(d n)', 'O(n + 10 d)'),
    stepUnit: 'bucket',
    calls: [{ name: 'msd', params: ['lo', 'hi', 'exp'] }],
    run: radixMsdSort,
  },
  {
    ...distributionBase,
    id: 'bucket',
    name: 'Bucket sort',
    description:
      'Splits the value range into about sqrt(n) buckets, moves each value into its bucket and sorts every bucket with insertion sort. Fast when the values are spread evenly; all values in one bucket make it quadratic.',
    pseudocode: [
      'k = sqrt(n) buckets; bucket(v) = v * k / (max + 1)',
      'count the values per bucket',
      'prefix sums: where each bucket ends',
      'place every value in its bucket in aux',
      'copy aux back to a',
      'insertion sort each bucket',
    ],
    complexity: complexity('O(n)', 'O(n + n^2 / k)', 'O(n^2)', 'O(n + k)'),
    stepUnit: 'phase',
    run: bucketSort,
  },
  {
    id: 'bead',
    name: 'Bead sort',
    family: 'Distribution',
    description:
      "Gravity sort: each value is a row of beads on vertical rods (an abacus). The beads fall (counts strip: beads per rod), then the rows are read off from the bottom: each row's width is a value, smallest on top. Non-negative integers only, and it writes back numbers, not the original values. S = sum of the values; in hardware the beads fall at once.",
    pseudocode: [
      'for each a[i]: one bead on each rod 0..a[i]-1 (it falls: counts[rod]++)',
      'for row = 0 (bottom) to n-1: take the row off: counts[rod]-- while counts[rod] > 0',
      '  a[n-1-row] = number of beads in the row',
    ],
    complexity: complexity('O(n + S)', 'O(n + S)', 'O(n + S)', 'O(max)'),
    inPlace: false,
    usesCounts: true,
    rebuildsValues: true,
    maxSize: 100,
    stepUnit: 'row',
    run: beadSort,
  },
];
