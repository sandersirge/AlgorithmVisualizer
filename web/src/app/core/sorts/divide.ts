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

/** Heap sort of a[lo..hi] only: the heap's root is lo (the fallback of introsort and pdqsort) */
function* siftDownRange(t: SortTracer, lo: number, i: number, size: number, line: number): Run {
  for (;;) {
    let child = 2 * i + 1;
    if (child >= size) return;
    if (child + 1 < size) {
      yield t.compare(lo + child + 1, lo + child, line);
      if (t.greater()) child++;
    }
    yield t.compare(lo + child, lo + i, line);
    if (!t.greater()) return;
    yield t.swap(lo + child, lo + i, line);
    i = child;
  }
}

function* heapSortRange(t: SortTracer, lo: number, hi: number, line: number): Run {
  const n = hi - lo + 1;
  for (let i = div(n, 2) - 1; i >= 0; i--) yield* siftDownRange(t, lo, i, n, line);
  for (let end = n - 1; end > 0; end--) {
    yield t.swap(lo, lo + end, line);
    yield* siftDownRange(t, lo, 0, end, line);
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
    yield* heapSortRange(t, lo, hi, 5);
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

/*
 * Pattern-defeating quicksort (Orson Peters' pdqsort, Rust's sort_unstable and Boost's pdqsort),
 * simplified: both sides are recursive calls (the original loops on the right side) and the
 * insertion sort threshold is 16 instead of 24.
 */
const PDQ_SMALL = 16; // smaller ranges are insertion sorted right away
const PDQ_NINTHER = 128; // larger ranges take the median of three medians
const PDQ_PARTIAL_LIMIT = 8; // values a partial insertion sort may move before giving up

/** Orders a[i] <= a[j] */
function* sort2(t: SortTracer, i: number, j: number, line: number): Run {
  yield t.compare(j, i, line);
  if (t.less()) yield t.swap(i, j, line);
}

/** Orders a[i] <= a[j] <= a[k]: the median ends up in the middle index */
function* sort3(t: SortTracer, i: number, j: number, k: number, line: number): Run {
  yield* sort2(t, i, j, line);
  yield* sort2(t, j, k, line);
  yield* sort2(t, i, j, line);
}

interface Partition {
  split: number; // the last index of the left part (lo when it is empty)
  already: boolean; // no swap was needed
}

/** Partitions a[lo+1..hi] around the pivot a[lo]: values < pivot (equalLeft: <= pivot) first */
function* pdqPartition(
  t: SortTracer,
  lo: number,
  hi: number,
  equalLeft: boolean,
  line: number,
  out: Partition,
): Run {
  const goesLeft = (): boolean => (equalLeft ? t.lessOrEqual() : t.less());
  let i = lo + 1;
  let j = hi;
  let first = true;
  for (;;) {
    while (i <= j) {
      yield t.compare(i, lo, line);
      if (!goesLeft()) break;
      i++;
    }
    while (i <= j) {
      yield t.compare(j, lo, line);
      if (goesLeft()) break;
      j--;
    }
    if (first) {
      out.already = i > j;
      first = false;
    }
    if (i >= j) break;
    yield t.swap(i, j, line);
    i++;
    j--;
  }
  out.split = j;
}

/**
 * Insertion sort that gives up once it has moved more than PDQ_PARTIAL_LIMIT values; result.sorted =
 * it finished. Cheap on ranges that are already (nearly) sorted, which makes pdqsort linear on them.
 */
function* partialInsertion(
  t: SortTracer,
  lo: number,
  hi: number,
  result: { sorted: boolean },
): Run {
  let moved = 0;
  result.sorted = true;
  for (let i = lo + 1; i <= hi && result.sorted; i++) {
    const key = t.at(i);
    yield t.pivot(i, 9);
    let j = i - 1;
    while (j >= lo) {
      yield t.compareValue(j, key, 9);
      if (!t.greater()) break;
      yield t.set(j + 1, t.at(j), 9);
      j--;
      moved++;
    }
    if (j + 1 !== i) yield t.set(j + 1, key, 9);
    result.sorted = moved <= PDQ_PARTIAL_LIMIT;
  }
  if (t.pivotSet()) yield t.pivot(-1, 9);
  if (!result.sorted)
    yield t.message(`more than ${PDQ_PARTIAL_LIMIT} moves: give up, partition`, 9);
}

/**
 * Swaps a few values of a[lo..hi] (one side of a bad partition) so that a pattern which fooled the
 * pivot choice is not met again
 */
function* breakPatterns(t: SortTracer, lo: number, hi: number): Run {
  const size = hi - lo + 1;
  if (size < PDQ_SMALL) return;
  const quarter = div(size, 4);
  yield t.swap(lo, lo + quarter, 8);
  yield t.swap(hi, hi + 1 - quarter, 8);
  if (size > PDQ_NINTHER) {
    yield t.swap(lo + 1, lo + quarter + 1, 8);
    yield t.swap(lo + 2, lo + quarter + 2, 8);
    yield t.swap(hi - 1, hi - quarter, 8);
    yield t.swap(hi - 2, hi - 1 - quarter, 8);
  }
}

function* pdqRange(
  t: SortTracer,
  lo: number,
  hi: number,
  bad: number,
  leftmost: boolean,
  callLine: number,
): Run {
  if (hi <= lo) return;
  yield t.call(0, lo, hi, bad, 0);
  t.beginStep();
  yield t.range(lo, hi, 1);
  const size = hi - lo + 1;
  if (size < PDQ_SMALL) {
    yield* insertionRange(t, lo, hi, 1, 1, 1);
    yield t.ret(callLine);
    return;
  }
  // Pivot to a[lo]: the median of a[lo], a[mid], a[hi], or Tukey's ninther for large ranges
  const mid = lo + div(size, 2);
  if (size > PDQ_NINTHER) {
    yield* sort3(t, lo, mid, hi, 2);
    yield* sort3(t, lo + 1, mid - 1, hi - 1, 2);
    yield* sort3(t, lo + 2, mid + 1, hi - 2, 2);
    yield* sort3(t, mid - 1, mid, mid + 1, 2);
    yield t.swap(lo, mid, 2);
  } else {
    yield* sort3(t, mid, lo, hi, 2);
  }
  yield t.pivot(lo, 2);
  const part: Partition = { split: lo, already: false };
  // a[lo-1] is from an earlier partition, so it is <= every value here. If it equals the pivot,
  // the values equal to the pivot are done: move them to the front and sort only the rest.
  if (!leftmost) {
    yield t.compare(lo - 1, lo, 3);
    if (!t.less()) {
      yield* pdqPartition(t, lo, hi, true, 4, part);
      yield t.pivot(-1, 4);
      yield* pdqRange(t, part.split + 1, hi, bad, false, 4);
      yield t.ret(callLine);
      return;
    }
  }
  yield* pdqPartition(t, lo, hi, false, 5, part);
  if (part.split !== lo) yield t.swap(lo, part.split, 5);
  const p = part.split;
  yield t.pivot(-1, 5);
  const leftSize = p - lo;
  const rightSize = hi - p;
  if (leftSize < div(size, 8) || rightSize < div(size, 8)) {
    bad--;
    yield t.message(`bad partition (${leftSize} | ${rightSize}): ${bad} more allowed`, 6);
    if (bad === 0) {
      yield t.message(`too many bad partitions: heap sort on a[${lo}..${hi}]`, 7);
      yield* heapSortRange(t, lo, hi, 7);
      yield t.ret(callLine);
      return;
    }
    yield* breakPatterns(t, lo, p - 1);
    yield* breakPatterns(t, p + 1, hi);
  } else if (part.already) {
    yield t.message('already partitioned: try insertion sort on both sides', 9);
    const result = { sorted: false };
    yield* partialInsertion(t, lo, p - 1, result);
    if (result.sorted) yield* partialInsertion(t, p + 1, hi, result);
    if (result.sorted) {
      yield t.ret(callLine);
      return;
    }
  }
  yield* pdqRange(t, lo, p - 1, bad, leftmost, 10);
  yield* pdqRange(t, p + 1, hi, bad, false, 10);
  yield t.ret(callLine);
}

function* pdqSort(t: SortTracer): Run {
  let bad = 0; // bad partitions allowed before heap sort: log2 n
  for (let n = t.size(); n > 1; n = div(n, 2)) bad++;
  yield* pdqRange(t, 0, t.size() - 1, bad, true, 0);
  yield* finish(t);
}

/*
 * In-place merge sort as Go's sort.Stable: insertion sort blocks of 8 (Go: 20), then merge
 * neighbouring runs bottom-up with SymMerge (Kim and Kutzner 2004), which needs no buffer: it
 * rotates the middle part into place and recurses. O(n log n) comparisons, O(n log^2 n) swaps.
 */
const SYM_BLOCK = 8;

/** Reverses a[lo..hi] by swaps; three reversals rotate a range */
function* reverseRange(t: SortTracer, lo: number, hi: number, line: number): Run {
  for (; lo < hi; lo++, hi--) yield t.swap(lo, hi, line);
}

/** Merges the sorted runs a[lo..mid-1] and a[mid..hi] (Go's symMerge(lo, mid, hi + 1)) */
function* symMerge(t: SortTracer, lo: number, mid: number, hi: number, callLine: number): Run {
  yield t.call(0, lo, hi, mid, 2);
  yield t.range(lo, hi, 2);
  const end = hi + 1;
  if (mid - lo === 1) {
    // One value on the left: binary search the first right value >= it, shift it there
    let i = mid;
    let j = end;
    while (i < j) {
      const h = div(i + j, 2);
      yield t.compare(h, lo, 3);
      if (t.less()) i = h + 1;
      else j = h;
    }
    for (let k = lo; k < i - 1; k++) yield t.swap(k, k + 1, 3);
  } else if (end - mid === 1) {
    // One value on the right: binary search the first left value > it, shift it there
    let i = lo;
    let j = mid;
    while (i < j) {
      const h = div(i + j, 2);
      yield t.compare(mid, h, 3);
      if (!t.less()) i = h + 1;
      else j = h;
    }
    for (let k = mid; k > i; k--) yield t.swap(k, k - 1, 3);
  } else {
    // Find the cut: a[start..mid-1] (the left run's large values) and a[mid..cut-1] (the right
    // run's small values) are symmetric around the middle of the whole range and change places
    const half = div(lo + end, 2);
    const n = half + mid;
    let start = mid > half ? n - end : lo;
    let r = mid > half ? half : mid;
    const p = n - 1;
    while (start < r) {
      const c = div(start + r, 2);
      yield t.compare(p - c, c, 4);
      if (!t.less()) start = c + 1;
      else r = c;
    }
    const cut = n - start;
    if (start < mid && mid < cut) {
      yield* reverseRange(t, start, mid - 1, 5);
      yield* reverseRange(t, mid, cut - 1, 5);
      yield* reverseRange(t, start, cut - 1, 5);
    }
    if (lo < start && start < half) yield* symMerge(t, lo, start, half - 1, 6);
    if (half < cut && cut < end) yield* symMerge(t, half, cut, hi, 6);
  }
  yield t.ret(callLine);
}

function* inPlaceMergeSort(t: SortTracer): Run {
  const n = t.size();
  for (let lo = 0; lo < n - 1; lo += SYM_BLOCK) {
    const hi = Math.min(n, lo + SYM_BLOCK) - 1;
    t.beginStep();
    yield t.range(lo, hi, 0);
    yield* insertionRange(t, lo, hi, 0, 0, 0);
  }
  for (let width = SYM_BLOCK; width < n; width *= 2) {
    for (let lo = 0; lo + width < n; lo += 2 * width) {
      t.beginStep();
      if (lo === 0) yield t.message(`merging runs of ${width}`, 1);
      yield* symMerge(t, lo, lo + width, Math.min(n, lo + 2 * width) - 1, 1);
    }
  }
  yield* finish(t);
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
    id: 'inplace_merge',
    name: 'In-place merge sort (SymMerge)',
    family: 'Merge and partition',
    description:
      "Stable merge sort without a helper array, as Go's sort.Stable: insertion sort on blocks of 8, then neighbouring runs are merged bottom-up with SymMerge (Kim and Kutzner), which binary searches a cut, rotates the middle part into place by three reversals and merges the two smaller halves the same way. O(n log^2 n) swaps instead of O(n) memory. (Not a true block merge sort: WikiSort and GrailSort reach O(n log n) with much more code.)",
    pseudocode: [
      'insertion sort each block of 8',
      'for width = 8, 16, 32, ...: symMerge each pair of neighbouring runs',
      'symMerge(lo, hi, mid):  (merge a[lo..mid-1] and a[mid..hi])',
      '  if a run has one value: binary search its place, swap it there',
      '  binary search the cut: a[start..mid-1] > a[mid..cut-1], symmetric around the middle',
      '  rotate them: reverse both, then reverse a[start..cut-1]',
      '  symMerge(lo, middle-1, start); symMerge(middle, hi, cut)',
    ],
    complexity: complexity('O(n)', 'O(n log^2 n)', 'O(n log^2 n)', 'O(log n)'),
    stable: true,
    maxSize: 1000,
    stepUnit: 'block or merge',
    calls: [{ name: 'symMerge', params: ['lo', 'hi', 'mid'] }],
    run: inPlaceMergeSort,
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
    id: 'pdq',
    name: 'Pattern-defeating quicksort',
    family: 'Merge and partition',
    description:
      "pdqsort (Rust's sort_unstable, Boost): introsort's idea with a few tricks. A partition that needed no swap hints at sorted data, so a short insertion sort is tried that gives up after 8 moves (linear on sorted input). A very uneven partition counts as bad and breaks patterns by swapping a few values; after log2 n bad ones that range is heap sorted. Values equal to the value before the range are put aside at once (linear on many duplicates).",
    pseudocode: [
      'pdq(lo, hi, bad):',
      '  if hi - lo + 1 < 16: insertion sort a[lo..hi]; return',
      '  pivot = median of 3 (ninther over 128 values), moved to a[lo]',
      '  if not leftmost and a[lo-1] == pivot:',
      '    put the values == pivot first; pdq(the rest); return',
      '  partition: < pivot left, >= pivot right; already = no swaps needed',
      '  if one side < size / 8: bad partition',
      '    if --bad == 0: heap sort a[lo..hi]; return',
      '    break patterns: swap a few values on both sides',
      '  elif already: insertion sort both sides (give up after 8 moves); if done: return',
      '  pdq(lo, p-1, bad); pdq(p+1, hi, bad)',
    ],
    complexity: complexity('O(n)', 'O(n log n)', 'O(n log n)', 'O(log n)'),
    maxSize: 2000,
    stepUnit: 'range',
    calls: [{ name: 'pdq', params: ['lo', 'hi', 'bad'] }],
    run: pdqSort,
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
