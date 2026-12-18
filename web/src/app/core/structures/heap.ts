// A binary min-heap in an array: insert (sift up), extract-min (sift down) and build-heap
// (src/core/structures/heap.cpp)
import { EMPTY_CELL, StructMarkKind, StructOpKind, StructureTracer } from '../structure-state';
import { DataStructure, Operation, Run, StructureKind } from './common';

const HEAP = 0; // the array

/** Moves the key at i down while a child is smaller (lines 10-13) */
function* siftDown(t: StructureTracer, i: number): Run {
  const n = t.arraySize(HEAP);
  while (2 * i + 1 < n) {
    let c = 2 * i + 1;
    if (c + 1 < n) {
      yield t.compareCell(t.cell(HEAP, c + 1), HEAP, c, 11);
      if (t.cell(HEAP, c + 1) < t.cell(HEAP, c)) c++;
    }
    yield t.compareCell(t.cell(HEAP, c), HEAP, i, 12);
    if (t.cell(HEAP, c) >= t.cell(HEAP, i)) break;
    const atI = t.cell(HEAP, i);
    yield t.setCell(HEAP, i, t.cell(HEAP, c), 13, c, 1);
    yield t.setCell(HEAP, c, atI, 13, i, 2);
    i = c;
  }
}

function* insert(t: StructureTracer, key: number): Run {
  const n = t.arraySize(HEAP);
  yield t.resize(HEAP, n + 1, EMPTY_CELL, 1);
  yield t.setCell(HEAP, n, key, 1);
  let i = n;
  while (i > 0) {
    const p = Math.floor((i - 1) / 2);
    yield t.compareCell(t.cell(HEAP, i), HEAP, p, 3);
    if (t.cell(HEAP, i) >= t.cell(HEAP, p)) break;
    const atI = t.cell(HEAP, i);
    yield t.setCell(HEAP, i, t.cell(HEAP, p), 4, p, 1);
    yield t.setCell(HEAP, p, atI, 4, i, 2);
    i = p;
  }
}

function* extractMin(t: StructureTracer): Run {
  const n = t.arraySize(HEAP);
  if (n === 0) {
    yield t.message('The heap is empty: nothing to take out', 6);
    return;
  }
  const min = t.cell(HEAP, 0);
  yield t.message(`The smallest key is a[0] = ${min}`, 6);
  if (n > 1) yield t.setCell(HEAP, 0, t.cell(HEAP, n - 1), 7, n - 1);
  yield t.setCell(HEAP, n - 1, EMPTY_CELL, 7);
  yield t.resize(HEAP, n - 1, EMPTY_CELL, 7);
  yield* siftDown(t, 0);
  yield t.message(`Took out ${min}`, 8);
}

function* build(t: StructureTracer, keys: readonly number[]): Run {
  const start = t.arraySize(HEAP);
  const n = start + keys.length;
  yield t.resize(HEAP, n, EMPTY_CELL, 15);
  for (let j = 0; j < keys.length; j++) yield t.setCell(HEAP, start + j, keys[j], 15);
  for (let i = Math.floor(n / 2) - 1; i >= 0; i--) {
    yield t.markCell(HEAP, i, StructMarkKind.Focus, 16);
    yield* siftDown(t, i);
  }
}

function* heapRun(t: StructureTracer, operations: readonly Operation[]): Run {
  for (const op of operations) {
    switch (op.kind) {
      case StructOpKind.Insert:
        yield t.op(op.kind, op.a, -1, 0);
        yield* insert(t, op.a);
        break;
      case StructOpKind.ExtractMin:
        yield t.op(op.kind, 0, -1, 5);
        yield* extractMin(t);
        break;
      case StructOpKind.Build:
        yield t.op(op.kind, op.keys.length, -1, 14);
        yield* build(t, op.keys);
        break;
      default:
        break; // not a heap operation (parseOperations does not make these)
    }
  }
}

export const heapStructures: DataStructure[] = [
  {
    id: 'binary_heap',
    name: 'Binary heap',
    family: 'Heaps',
    description:
      'A complete binary tree kept in an array: the children of a[i] are a[2i + 1] and a[2i + 2]. ' +
      "In a min-heap every key is at most its children's, so the smallest is always a[0]. A new key " +
      'sifts up from the end; extract-min moves the last key to the top and sifts it down. ' +
      'Build-heap sifts down every inner node from the bottom up, which takes only linear time.',
    pseudocode: [
      'insert(key):',
      '  append key at the end of a',
      '  i = the last index',
      '  while i > 0 and a[i] < a[parent(i)]:',
      '    swap a[i] and a[parent(i)]; i = parent(i)',
      'extractMin():',
      '  min = a[0]',
      '  move the last key to a[0]; drop the last cell',
      '  siftDown(0); return min',
      'siftDown(i):',
      '  while i has a child:',
      '    c = the child of i with the smaller key',
      '    if a[c] >= a[i]: stop',
      '    swap a[i] and a[c]; i = c',
      'buildHeap(keys):',
      '  append the keys at the end of a',
      '  for i = n/2 - 1 down to 0:',
      '    siftDown(i)',
    ],
    time: 'O(log n); build O(n)',
    space: 'O(n)',
    kind: StructureKind.Heap,
    operations: 'insert, extract, build',
    run: heapRun,
  },
];
