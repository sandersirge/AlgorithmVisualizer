// Sorts that insert one value at a time into an already sorted part
import { SortTracer } from '../sort-state';
import { Run, SortAlgorithm, complexity, div, finish } from './common';

/** Sorts [lo, hi] by inserting each value into the sorted part on its left (stable) */
export function* insertionRange(
  t: SortTracer,
  lo: number,
  hi: number,
  lineCompare: number,
  lineShift: number,
  lineInsert: number,
  stepEach = false,
): Run {
  for (let i = lo + 1; i <= hi; i++) {
    if (stepEach) t.beginStep();
    const key = t.at(i);
    yield t.pivot(i, lineCompare);
    let j = i - 1;
    while (j >= lo) {
      yield t.compareValue(j, key, lineCompare);
      if (!t.greater()) break;
      yield t.set(j + 1, t.at(j), lineShift);
      j--;
    }
    if (j + 1 !== i) yield t.set(j + 1, key, lineInsert);
  }
  if (t.pivotSet()) yield t.pivot(-1, lineInsert);
}

function* insertionSort(t: SortTracer): Run {
  yield* insertionRange(t, 0, t.size() - 1, 3, 4, 6, true);
  yield* finish(t);
}

/** Ciura's gaps, extended by a factor 2.25 for large arrays */
function shellGaps(n: number): number[] {
  const gaps = [1, 4, 10, 23, 57, 132, 301, 701];
  while (div(gaps[gaps.length - 1] * 9, 4) < n) gaps.push(div(gaps[gaps.length - 1] * 9, 4));
  return gaps.filter((gap) => !(gap >= n && gap !== 1)).reverse();
}

function* shellSort(t: SortTracer): Run {
  const n = t.size();
  for (const gap of shellGaps(n)) {
    t.beginStep();
    yield t.message(`gap = ${gap}`, 0);
    for (let i = gap; i < n; i++) {
      const temp = t.at(i);
      yield t.pivot(i, 2);
      let j = i;
      while (j >= gap) {
        yield t.compareValue(j - gap, temp, 3);
        if (!t.greater()) break;
        yield t.set(j, t.at(j - gap), 4);
        j -= gap;
      }
      if (j !== i) yield t.set(j, temp, 5);
    }
  }
  yield* finish(t);
}

function* binaryInsertionSort(t: SortTracer): Run {
  const n = t.size();
  for (let i = 1; i < n; i++) {
    t.beginStep();
    const key = t.at(i);
    yield t.pivot(i, 1);
    let lo = 0;
    let hi = i;
    while (lo < hi) {
      const mid = div(lo + hi, 2);
      yield t.range(lo, hi - 1, 2);
      yield t.compareValue(mid, key, 3);
      if (t.greater()) hi = mid;
      else lo = mid + 1;
    }
    for (let j = i - 1; j >= lo; j--) yield t.set(j + 1, t.at(j), 5);
    if (lo !== i) yield t.set(lo, key, 6);
  }
  yield* finish(t);
}

export const insertionSorts: SortAlgorithm[] = [
  {
    id: 'insertion',
    name: 'Insertion sort',
    family: 'Insertion',
    description:
      'Takes the values one by one and shifts each to the left until the value before it is not larger, like sorting playing cards in your hand. Very fast on nearly sorted data.',
    pseudocode: [
      'for i = 1 to n-1:',
      '  key = a[i]',
      '  j = i - 1',
      '  while j >= 0 and a[j] > key:',
      '    a[j+1] = a[j]',
      '    j = j - 1',
      '  a[j+1] = key',
    ],
    complexity: complexity('O(n)', 'O(n^2)', 'O(n^2)', 'O(1)'),
    stable: true,
    stepUnit: 'insertion',
    run: insertionSort,
  },
  {
    id: 'binary_insertion',
    name: 'Binary insertion sort',
    family: 'Insertion',
    description:
      "Insertion sort that finds each value's place with a binary search in the sorted part: only O(n log n) comparisons, but the values after the place still have to move one by one, so it stays O(n^2). Good when comparing is expensive.",
    pseudocode: [
      'for i = 1 to n-1:',
      '  key = a[i]',
      '  lo = 0; hi = i; while lo < hi:',
      '    mid = (lo + hi) / 2; if a[mid] > key: hi = mid; else lo = mid + 1',
      '  (lo is the first value larger than key)',
      '  shift a[lo..i-1] right by one',
      '  a[lo] = key',
    ],
    complexity: complexity('O(n log n)', 'O(n^2)', 'O(n^2)', 'O(1)'),
    stable: true,
    stepUnit: 'insertion',
    run: binaryInsertionSort,
  },
  {
    id: 'shell',
    name: 'Shell sort',
    family: 'Insertion',
    description:
      "Insertion sort on elements a gap apart, with shrinking gaps (Ciura's sequence 701, 301, 132, 57, 23, 10, 4, 1). Large gaps move values far in few steps, so the final gap-1 pass has little left to do.",
    pseudocode: [
      'for gap in 701, 301, 132, 57, 23, 10, 4, 1 (gap < n):',
      '  for i = gap to n-1:',
      '    temp = a[i]; j = i',
      '    while j >= gap and a[j-gap] > temp:',
      '      a[j] = a[j-gap]; j -= gap',
      '    a[j] = temp',
    ],
    complexity: complexity('O(n log n)', '~O(n^1.3)', 'O(n^1.5)', 'O(1)'),
    maxSize: 2000,
    stepUnit: 'gap',
    run: shellSort,
  },
];
