// Divide and conquer sorts
import { CallRange } from '../call-stack';
import { SortTracer } from '../sort-state';
import { Run, SortAlgorithm, complexity, div, finish } from './common';
import { insertionRange } from './insertion';

/** Merges the sorted runs [lo, mid] and [mid+1, hi] through aux (stable) */
export function* mergeRuns(
  t: SortTracer,
  lo: number,
  mid: number,
  hi: number,
  lineCopy: number,
  lineMerge: number,
): Run {
  t.beginStep();
  yield t.range(lo, hi, lineCopy);
  for (let k = lo; k <= hi; k++) yield t.setAux(k, t.at(k), lineCopy, k);
  let i = lo;
  let j = mid + 1;
  for (let k = lo; k <= hi; k++) {
    if (i > mid) {
      yield t.set(k, t.auxAt(j), lineMerge, j);
      j++;
    } else if (j > hi) {
      yield t.set(k, t.auxAt(i), lineMerge + 1, i);
      i++;
    } else {
      // Taking from the left run on ties keeps the sort stable
      yield t.compareAux(j, i, lineMerge + 2);
      if (t.less()) {
        yield t.set(k, t.auxAt(j), lineMerge + 2, j);
        j++;
      } else {
        yield t.set(k, t.auxAt(i), lineMerge + 3, i);
        i++;
      }
    }
  }
}

function* mergeSortRange(t: SortTracer, lo: number, hi: number): Run {
  if (hi - lo < 1) return;
  yield t.call(0, lo, hi, -1, 0);
  const mid = div(lo + hi, 2);
  yield* mergeSortRange(t, lo, mid);
  yield* mergeSortRange(t, mid + 1, hi);
  yield* mergeRuns(t, lo, mid, hi, 4, 7);
  yield t.ret(3);
}

function* mergeSort(t: SortTracer): Run {
  yield* mergeSortRange(t, 0, t.size() - 1);
  yield* finish(t);
}

function timMinRun(n: number): number {
  let r = 0;
  while (n >= 16) {
    r |= n & 1;
    n >>= 1;
  }
  return n + r;
}

interface TimRun {
  start: number;
  length: number;
}

function* timMergeAt(t: SortTracer, runs: TimRun[], k: number): Run {
  const a = { ...runs[k] };
  const b = { ...runs[k + 1] };
  runs[k].length += b.length;
  runs.splice(k + 1, 1);
  t.beginStep();
  yield t.range(a.start, b.start + b.length - 1, 4);
  for (let i = a.start; i < b.start + b.length; i++) yield t.setAux(i, t.at(i), 4, i);
  let i = a.start;
  let j = b.start;
  const mid = b.start - 1;
  const hi = b.start + b.length - 1;
  for (let k2 = a.start; k2 <= hi; k2++) {
    if (i > mid) {
      yield t.set(k2, t.auxAt(j), 4, j);
      j++;
    } else if (j > hi) {
      yield t.set(k2, t.auxAt(i), 4, i);
      i++;
    } else {
      yield t.compareAux(j, i, 4);
      const from = t.less() ? j++ : i++;
      yield t.set(k2, t.auxAt(from), 4, from);
    }
  }
}

function* timSort(t: SortTracer): Run {
  const n = t.size();
  const minRun = timMinRun(n);
  yield t.message(`minrun = ${minRun}`, 0);
  const runs: TimRun[] = [];
  let lo = 0;
  while (lo < n) {
    t.beginStep();
    let end = lo + 1;
    if (end < n) {
      yield t.compare(end, lo, 1);
      if (t.less()) {
        end++;
        while (end < n) {
          yield t.compare(end, end - 1, 1);
          if (!t.less()) break;
          end++;
        }
        for (let i = lo, j = end - 1; i < j; i++, j--) yield t.swap(i, j, 1);
      } else {
        end++;
        while (end < n) {
          yield t.compare(end, end - 1, 1);
          if (t.less()) break;
          end++;
        }
      }
    }
    if (end - lo < minRun) {
      const forced = Math.min(n, lo + minRun);
      yield t.range(lo, forced - 1, 2);
      yield* insertionRange(t, lo, forced - 1, 2, 2, 2);
      end = forced;
    }
    runs.push({ start: lo, length: end - lo });
    lo = end;

    while (runs.length > 1) {
      let k = runs.length - 2;
      const topThree = k > 0 && runs[k - 1].length <= runs[k].length + runs[k + 1].length;
      const topFour = k > 1 && runs[k - 2].length <= runs[k - 1].length + runs[k].length;
      if (topThree || topFour) {
        if (runs[k - 1].length < runs[k + 1].length) k--;
      } else if (runs[k].length > runs[k + 1].length) {
        break;
      }
      yield* timMergeAt(t, runs, k);
    }
  }
  while (runs.length > 1) yield* timMergeAt(t, runs, runs.length - 2);
  yield* finish(t, 5);
}

/** Explicit-stack marker: pops the frame of a call whose parts are both done */
const RETURN: [number, number] = [-1, -2];
const isReturn = (p: [number, number]): boolean => p[0] === RETURN[0] && p[1] === RETURN[1];

function* quickSort(t: SortTracer): Run {
  const stack: [number, number][] = [[0, t.size() - 1]];
  while (stack.length) {
    const top = stack.pop()!;
    if (isReturn(top)) {
      yield t.ret(8);
      continue;
    }
    const [lo, hi] = top;
    if (lo >= hi) {
      if (lo === hi) yield t.markSorted(lo, 1);
      continue;
    }
    t.beginStep();
    yield t.call(0, lo, hi, -1, 0);
    yield t.range(lo, hi, 0);
    yield t.pivot(hi, 2);
    let i = lo;
    for (let j = lo; j < hi; j++) {
      yield t.compare(j, hi, 5);
      if (t.less()) {
        if (i !== j) yield t.swap(i, j, 6);
        i++;
      }
    }
    if (i !== hi) yield t.swap(i, hi, 7);
    yield t.markSorted(i, 7);
    stack.push(RETURN, [i + 1, hi], [lo, i - 1]);
  }
  yield* finish(t);
}

function* quickSort3Way(t: SortTracer): Run {
  const stack: [number, number][] = [[0, t.size() - 1]];
  while (stack.length) {
    const top = stack.pop()!;
    if (isReturn(top)) {
      yield t.ret(8);
      continue;
    }
    const [lo, hi] = top;
    if (lo >= hi) {
      if (lo === hi) yield t.markSorted(lo, 1);
      continue;
    }
    t.beginStep();
    yield t.call(0, lo, hi, -1, 0);
    yield t.range(lo, hi, 0);
    const pivot = t.at(lo);
    let lt = lo;
    let gt = hi;
    let i = lo + 1;
    yield t.pivot(lt, 2);
    while (i <= gt) {
      yield t.compareValue(i, pivot, 3);
      if (t.less()) {
        yield t.swap(lt, i, 4);
        lt++;
        i++;
        yield t.pivot(lt, 4);
      } else if (t.greater()) {
        yield t.swap(i, gt, 5);
        gt--;
      } else {
        i++;
      }
    }
    for (let k = lt; k <= gt; k++) yield t.markSorted(k, 7);
    stack.push(RETURN, [gt + 1, hi], [lo, lt - 1]);
  }
  yield* finish(t);
}

function powerOfTwoBelow(n: number): number {
  let k = 1;
  while (k * 2 < n) k *= 2;
  return k;
}

function* bitonicMerge(t: SortTracer, lo: number, n: number, up: boolean): Run {
  if (n <= 1) return;
  yield t.call(1, lo, n, up ? 1 : 0, 5);
  const m = powerOfTwoBelow(n);
  for (let i = lo; i < lo + n - m; i++) {
    yield t.compare(i, i + m, 8);
    if (up ? t.greater() : t.less()) yield t.swap(i, i + m, 8);
  }
  yield* bitonicMerge(t, lo, m, up);
  yield* bitonicMerge(t, lo + m, n - m, up);
  yield t.ret(8);
}

function* bitonicSortRange(t: SortTracer, lo: number, n: number, up: boolean): Run {
  if (n <= 1) return;
  yield t.call(0, lo, n, up ? 1 : 0, 0);
  const m = div(n, 2);
  yield* bitonicSortRange(t, lo, m, !up);
  yield* bitonicSortRange(t, lo + m, n - m, up);
  t.beginStep();
  yield t.range(lo, lo + n - 1, 4);
  yield* bitonicMerge(t, lo, n, up);
  yield t.ret(3);
}

function* bitonicSort(t: SortTracer): Run {
  yield* bitonicSortRange(t, 0, t.size(), true);
  yield* finish(t);
}

function* dualPivotQuickSort(t: SortTracer): Run {
  const stack: [number, number][] = [[0, t.size() - 1]];
  while (stack.length) {
    const top = stack.pop()!;
    if (isReturn(top)) {
      yield t.ret(10);
      continue;
    }
    const [lo, hi] = top;
    if (lo >= hi) {
      if (lo === hi) yield t.markSorted(lo, 1);
      continue;
    }
    t.beginStep();
    yield t.call(0, lo, hi, -1, 0);
    yield t.range(lo, hi, 0);
    yield t.compare(lo, hi, 2);
    if (t.greater()) yield t.swap(lo, hi, 2);
    const p = t.at(lo);
    const q = t.at(hi);
    yield t.pivot(lo, 2);
    let lt = lo + 1;
    let gt = hi - 1;
    let k = lo + 1;
    while (k <= gt) {
      yield t.compareValue(k, p, 4);
      if (t.less()) {
        if (k !== lt) yield t.swap(k, lt, 4);
        lt++;
      } else {
        yield t.compareValue(k, q, 5);
        if (t.greater()) {
          while (k < gt) {
            yield t.compareValue(gt, q, 6);
            if (!t.greater()) break;
            gt--;
          }
          yield t.swap(k, gt, 6);
          gt--;
          yield t.compareValue(k, p, 6);
          if (t.less()) {
            if (k !== lt) yield t.swap(k, lt, 6);
            lt++;
          }
        }
      }
      k++;
    }
    lt--;
    gt++;
    if (lo !== lt) yield t.swap(lo, lt, 8);
    if (hi !== gt) yield t.swap(hi, gt, 8);
    yield t.markSorted(lt, 8);
    yield t.markSorted(gt, 8);
    yield t.pivot(-1, 8);
    stack.push(RETURN, [gt + 1, hi], [lt + 1, gt - 1], [lo, lt - 1]);
  }
  yield* finish(t);
}

function* siftDownRange(t: SortTracer, lo: number, i: number, size: number): Run {
  for (;;) {
    let child = 2 * i + 1;
    if (child >= size) return;
    if (child + 1 < size) {
      yield t.compare(lo + child + 1, lo + child, 5);
      if (t.greater()) child++;
    }
    yield t.compare(lo + child, lo + i, 5);
    if (!t.greater()) return;
    yield t.swap(lo + child, lo + i, 5);
    i = child;
  }
}

function* heapSortRange(t: SortTracer, lo: number, hi: number): Run {
  const n = hi - lo + 1;
  for (let i = div(n, 2) - 1; i >= 0; i--) yield* siftDownRange(t, lo, i, n);
  for (let end = n - 1; end > 0; end--) {
    yield t.swap(lo, lo + end, 5);
    yield* siftDownRange(t, lo, 0, end);
  }
}

const INTRO_SMALL = 16;

function* introRange(t: SortTracer, lo: number, hi: number, depth: number, callLine: number): Run {
  if (hi - lo + 1 <= INTRO_SMALL) return;
  yield t.call(0, lo, hi, depth, 0);
  t.beginStep();
  yield t.range(lo, hi, 1);
  if (depth === 0) {
    yield t.message(`depth limit reached: heap sort on a[${lo}..${hi}]`, 4);
    yield* heapSortRange(t, lo, hi);
    yield t.ret(callLine);
    return;
  }
  const mid = lo + div(hi - lo, 2);
  yield t.compare(mid, lo, 6);
  if (t.less()) yield t.swap(mid, lo, 6);
  yield t.compare(hi, lo, 6);
  if (t.less()) yield t.swap(hi, lo, 6);
  yield t.compare(mid, hi, 6);
  if (t.less()) yield t.swap(mid, hi, 6);
  yield t.pivot(hi, 7);
  let i = lo;
  for (let j = lo; j < hi; j++) {
    yield t.compare(j, hi, 7);
    if (t.less()) {
      if (i !== j) yield t.swap(i, j, 7);
      i++;
    }
  }
  if (i !== hi) yield t.swap(i, hi, 7);
  yield t.pivot(-1, 7);
  yield* introRange(t, lo, i - 1, depth - 1, 8);
  yield* introRange(t, i + 1, hi, depth - 1, 8);
  yield t.ret(callLine);
}

function* introSort(t: SortTracer): Run {
  let depth = 0;
  for (let n = t.size(); n > 1; n = div(n, 2)) depth += 2;
  yield* introRange(t, 0, t.size() - 1, depth, 0);
  if (t.rangeSet()) yield t.range(-1, -1, 9);
  t.beginStep();
  yield* insertionRange(t, 0, t.size() - 1, 9, 9, 9);
  yield* finish(t, 9);
}

export const divideSorts: SortAlgorithm[] = [
  {
    id: 'merge',
    name: 'Merge sort',
    family: 'Merge and partition',
    description:
      'Splits the array in halves, sorts each half and merges the two sorted halves through a helper array (shown below the bars). Always O(n log n), but needs O(n) extra memory.',
    pseudocode: [
      'mergeSort(lo, hi):',
      '  if hi - lo < 1: return',
      '  mid = (lo + hi) / 2',
      '  mergeSort(lo, mid); mergeSort(mid+1, hi)',
      '  copy a[lo..hi] to aux',
      '  i = lo; j = mid + 1',
      '  for k = lo to hi:',
      '    if i > mid: a[k] = aux[j++]',
      '    elif j > hi: a[k] = aux[i++]',
      '    elif aux[j] < aux[i]: a[k] = aux[j++]',
      '    else: a[k] = aux[i++]',
    ],
    complexity: complexity('O(n log n)', 'O(n log n)', 'O(n log n)', 'O(n)'),
    stable: true,
    inPlace: false,
    usesAux: true,
    maxSize: 2000,
    stepUnit: 'merge',
    calls: [{ name: 'mergeSort', params: ['lo', 'hi'] }],
    run: mergeSort,
  },
  {
    id: 'tim',
    name: 'Timsort',
    family: 'Merge and partition',
    description:
      'The sort of Python and Java. Finds the runs that are already sorted (reversing descending ones), extends short runs with insertion sort and merges the runs, keeping their lengths balanced. Linear on sorted data. (Simplified: no galloping, and minrun is computed for 16 instead of 64 so the merges are visible.)',
    pseudocode: [
      'minrun = 8..16, from n',
      'find the next natural run (reverse it if descending)',
      'if shorter than minrun: extend it with insertion sort',
      'push the run; merge while run lengths break the rules',
      'merge two neighbouring runs through aux',
      'at the end merge all runs',
    ],
    complexity: complexity('O(n)', 'O(n log n)', 'O(n log n)', 'O(n)'),
    stable: true,
    inPlace: false,
    usesAux: true,
    maxSize: 2000,
    stepUnit: 'run or merge',
    run: timSort,
  },
  {
    id: 'quick',
    name: 'Quick sort (Lomuto)',
    family: 'Merge and partition',
    description:
      'Picks the last value as pivot, moves everything smaller to the left of it (Lomuto partition) and sorts both sides. Fast on average; already sorted input or many equal values make it quadratic.',
    pseudocode: [
      'quickSort(lo, hi):',
      '  if lo >= hi: return',
      '  pivot = a[hi]',
      '  i = lo',
      '  for j = lo to hi-1:',
      '    if a[j] < pivot:',
      '      swap a[i], a[j]; i++',
      '  swap a[i], a[hi]  (pivot in place)',
      '  quickSort(lo, i-1); quickSort(i+1, hi)',
    ],
    complexity: complexity('O(n log n)', 'O(n log n)', 'O(n^2)', 'O(log n)'),
    maxSize: 1000,
    stepUnit: 'partition',
    calls: [{ name: 'quickSort', params: ['lo', 'hi'] }],
    run: quickSort,
  },
  {
    id: 'quick3',
    name: '3-way quick sort',
    family: 'Merge and partition',
    description:
      "Dijkstra's Dutch national flag partition: values smaller than the pivot go left, larger right, and all values equal to the pivot end up in the middle and are done. Many duplicates make it faster, not slower.",
    pseudocode: [
      'quick3(lo, hi):',
      '  if lo >= hi: return',
      '  pivot = a[lo]; lt = lo; gt = hi; i = lo + 1',
      '  while i <= gt:',
      '    if a[i] < pivot: swap a[lt], a[i]; lt++; i++',
      '    elif a[i] > pivot: swap a[i], a[gt]; gt--',
      '    else: i++',
      '  a[lt..gt] == pivot: in place',
      '  quick3(lo, lt-1); quick3(gt+1, hi)',
    ],
    complexity: complexity('O(n)', 'O(n log n)', 'O(n^2)', 'O(log n)'),
    maxSize: 1000,
    stepUnit: 'partition',
    calls: [{ name: 'quick3', params: ['lo', 'hi'] }],
    run: quickSort3Way,
  },
  {
    id: 'dual_pivot_quick',
    name: 'Dual-pivot quick sort',
    family: 'Merge and partition',
    description:
      "Java's sort for numbers (Yaroslavskiy): two pivots p <= q split the range into three parts, smaller than p, between p and q, and larger than q, which are sorted the same way. Fewer passes over memory than quick sort with one pivot.",
    pseudocode: [
      'dualPivot(lo, hi):',
      '  if lo >= hi: return',
      '  if a[lo] > a[hi]: swap; p = a[lo]; q = a[hi]',
      '  lt = lo + 1; gt = hi - 1; k = lo + 1; while k <= gt:',
      '    if a[k] < p: swap a[k], a[lt]; lt++',
      '    elif a[k] > q:',
      '      while a[gt] > q: gt--; swap a[k], a[gt--]; if a[k] < p: swap a[k], a[lt++]',
      '    k++',
      '  swap a[lo], a[--lt]; swap a[hi], a[++gt]  (pivots in place)',
      '  dualPivot(lo, lt-1); dualPivot(lt+1, gt-1); dualPivot(gt+1, hi)',
      '  return',
    ],
    complexity: complexity('O(n log n)', 'O(n log n)', 'O(n^2)', 'O(log n)'),
    maxSize: 1000,
    stepUnit: 'partition',
    calls: [{ name: 'dualPivot', params: ['lo', 'hi'] }],
    run: dualPivotQuickSort,
  },
  {
    id: 'intro',
    name: 'Introsort',
    family: 'Merge and partition',
    description:
      'What std::sort does: quick sort with a median-of-three pivot, but when the recursion gets deeper than 2 log2 n it switches to heap sort for that range, so it is never O(n^2). Ranges of 16 or fewer values are left alone and one insertion sort pass at the end finishes them.',
    pseudocode: [
      'intro(lo, hi, depth):',
      '  if hi - lo + 1 <= 16: return (insertion sort later)',
      '  depth limit starts at 2 log2 n',
      '  if depth == 0:',
      '    heap sort a[lo..hi]; return',
      '    (sift down: the larger child moves up)',
      '  median of a[lo], a[mid], a[hi] -> a[hi]',
      '  partition around a[hi] (as quick sort)',
      '  intro(lo, p-1, depth-1); intro(p+1, hi, depth-1)',
      'insertion sort over the whole array',
    ],
    complexity: complexity('O(n log n)', 'O(n log n)', 'O(n log n)', 'O(log n)'),
    maxSize: 2000,
    stepUnit: 'partition',
    calls: [{ name: 'intro', params: ['lo', 'hi', 'depth'] }],
    run: introSort,
  },
  {
    id: 'bitonic',
    name: 'Bitonic sort',
    family: 'Merge and partition',
    description:
      'A sorting network: which pairs are compared does not depend on the data, so all comparisons of a stage can run in parallel (GPUs). Builds bitonic sequences (up then down) and merges them. This variant works for any n.',
    pseudocode: [
      'bitonicSort(lo, n, up):',
      '  if n <= 1: return',
      '  m = n / 2',
      '  bitonicSort(lo, m, !up); bitonicSort(lo+m, n-m, up)',
      '  bitonicMerge(lo, n, up)',
      'bitonicMerge(lo, n, up):',
      '  if n <= 1: return',
      '  m = largest power of 2 below n',
      '  for i in lo..lo+n-m-1: order a[i], a[i+m]; merge both parts',
    ],
    complexity: complexity('O(n log^2 n)', 'O(n log^2 n)', 'O(n log^2 n)', 'O(1)'),
    maxSize: 1024,
    stepUnit: 'merge',
    calls: [
      { name: 'bitonicSort', params: ['lo', 'n', 'up'], range: CallRange.LoLength },
      { name: 'bitonicMerge', params: ['lo', 'n', 'up'], range: CallRange.LoLength },
    ],
    run: bitonicSort,
  },
];
