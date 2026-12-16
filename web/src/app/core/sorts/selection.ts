// Sorts that repeatedly select the value for a position
import { SortTracer } from '../sort-state';
import { Run, SortAlgorithm, complexity, div, finish } from './common';

function* selectionSort(t: SortTracer): Run {
  const n = t.size();
  for (let i = 0; i < n - 1; i++) {
    t.beginStep();
    yield t.range(i, n - 1, 0);
    let min = i;
    yield t.pivot(min, 1);
    for (let j = i + 1; j < n; j++) {
      yield t.compare(j, min, 3);
      if (t.less()) {
        min = j;
        yield t.pivot(min, 3);
      }
    }
    if (min !== i) yield t.swap(i, min, 4);
    yield t.markSorted(i, 5);
  }
  yield* finish(t);
}

/** Counts the values smaller than item to the right of start: that is item's final position */
function* cyclePosition(
  t: SortTracer,
  start: number,
  item: number,
  pos: { value: number },
  lineCount: number,
  lineSkip: number,
): Run {
  pos.value = start;
  for (let i = start + 1; i < t.size(); i++) {
    yield t.compareValue(i, item, lineCount);
    if (t.less()) pos.value++;
  }
  if (pos.value === start) return;
  // Equal values go after each other
  for (;;) {
    yield t.compareValue(pos.value, item, lineSkip);
    if (!t.equal()) break;
    pos.value++;
  }
}

function* cycleSort(t: SortTracer): Run {
  const n = t.size();
  for (let start = 0; start < n - 1; start++) {
    t.beginStep();
    yield t.range(start, n - 1, 0);
    yield t.pivot(start, 1);
    let item = t.at(start);
    const pos = { value: start };
    yield* cyclePosition(t, start, item, pos, 2, 4);
    if (pos.value === start) {
      yield t.markSorted(start, 3);
      continue;
    }
    let taken = t.at(pos.value);
    yield t.set(pos.value, item, 5);
    yield t.markSorted(pos.value, 5);
    item = taken;
    while (pos.value !== start) {
      yield* cyclePosition(t, start, item, pos, 7, 8);
      if (pos.value === start) {
        yield t.set(start, item, 8);
        yield t.markSorted(start, 8);
        break;
      }
      taken = t.at(pos.value);
      yield t.set(pos.value, item, 8);
      yield t.markSorted(pos.value, 8);
      item = taken;
    }
  }
  yield* finish(t);
}

function* flip(t: SortTracer, k: number, line: number): Run {
  for (let i = 0, j = k; i < j; i++, j--) yield t.swap(i, j, line);
}

function* pancakeSort(t: SortTracer): Run {
  for (let size = t.size(); size > 1; size--) {
    t.beginStep();
    yield t.range(0, size - 1, 0);
    let max = 0;
    yield t.pivot(max, 1);
    for (let j = 1; j < size; j++) {
      yield t.compare(j, max, 1);
      if (t.greater()) {
        max = j;
        yield t.pivot(max, 1);
      }
    }
    if (max !== size - 1) {
      yield t.pivot(-1, 2);
      yield* flip(t, max, 2);
      yield* flip(t, size - 1, 3);
    }
    yield t.markSorted(size - 1, 4);
  }
  yield* finish(t);
}

function* siftDown(t: SortTracer, i: number, size: number): Run {
  for (;;) {
    let child = 2 * i + 1;
    if (child >= size) return;
    if (child + 1 < size) {
      yield t.compare(child + 1, child, 6);
      if (t.greater()) child++;
    }
    yield t.compare(child, i, 7);
    if (!t.greater()) return;
    yield t.swap(child, i, 7);
    i = child;
  }
}

function* heapSort(t: SortTracer): Run {
  const n = t.size();
  for (let i = div(n, 2) - 1; i >= 0; i--) {
    t.beginStep();
    yield t.pivot(i, 0);
    yield* siftDown(t, i, n);
  }
  yield t.pivot(-1, 1);
  for (let end = n - 1; end > 0; end--) {
    t.beginStep();
    yield t.range(0, end, 1);
    yield t.swap(0, end, 2);
    yield t.markSorted(end, 3);
    yield* siftDown(t, 0, end);
  }
  yield* finish(t);
}

export const selectionSorts: SortAlgorithm[] = [
  {
    id: 'selection',
    name: 'Selection sort',
    family: 'Selection',
    description:
      'Finds the smallest value of the unsorted part (purple) and swaps it to the front. Always n^2/2 comparisons but at most n-1 swaps.',
    pseudocode: [
      'for i = 0 to n-2:',
      '  min = i',
      '  for j = i+1 to n-1:',
      '    if a[j] < a[min]: min = j',
      '  swap a[i], a[min]',
      '  a[i] is in place',
    ],
    complexity: complexity('O(n^2)', 'O(n^2)', 'O(n^2)', 'O(1)'),
    stepUnit: 'pass',
    run: selectionSort,
  },
  {
    id: 'cycle',
    name: 'Cycle sort',
    family: 'Selection',
    description:
      'Picks up a value, counts how many values are smaller to find its final place, puts it there and picks up the value it replaced, until the cycle returns to the start. Writes every value at most once: the minimum number of writes.',
    pseudocode: [
      'for start = 0 to n-2:',
      '  item = a[start]',
      '  pos = start + count of a[i] < item (i > start)',
      '  if pos == start: continue',
      '  while a[pos] == item: pos++',
      '  put item at a[pos], pick up the old a[pos]',
      '  while pos != start:',
      '    pos = start + count of a[i] < item',
      '    skip equal values; put item at a[pos], pick up the old value',
    ],
    complexity: complexity('O(n^2)', 'O(n^2)', 'O(n^2)', 'O(1)'),
    stepUnit: 'cycle',
    run: cycleSort,
  },
  {
    id: 'pancake',
    name: 'Pancake sort',
    family: 'Selection',
    description:
      'The only allowed operation is flipping a prefix, like a spatula in a pancake stack: flip the largest pancake to the top, then flip the whole unsorted stack so it lands at the bottom.',
    pseudocode: [
      'for size = n down to 2:',
      '  m = index of the max of a[0..size-1]',
      '  flip a[0..m]',
      '  flip a[0..size-1]',
      '  a[size-1] is in place',
    ],
    complexity: complexity('O(n^2)', 'O(n^2)', 'O(n^2)', 'O(1)'),
    stepUnit: 'round',
    run: pancakeSort,
  },
  {
    id: 'heap',
    name: 'Heap sort',
    family: 'Selection',
    description:
      'Turns the array into a max-heap (every parent >= its children), then repeatedly swaps the root, the largest value, to the end and sifts the new root down. O(n log n) in every case with no extra memory.',
    pseudocode: [
      'for i = n/2-1 down to 0: siftDown(i, n)  (build max-heap)',
      'for end = n-1 down to 1:',
      '  swap a[0], a[end]',
      '  a[end] is in place',
      '  siftDown(0, end)',
      'siftDown(i, size):',
      '  child = the larger child of i',
      '  if a[child] > a[i]: swap; i = child; repeat',
    ],
    complexity: complexity('O(n log n)', 'O(n log n)', 'O(n log n)', 'O(1)'),
    maxSize: 2000,
    stepUnit: 'sift',
    run: heapSort,
  },
];
