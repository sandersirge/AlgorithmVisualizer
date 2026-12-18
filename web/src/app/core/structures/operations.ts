// The operation lists of the data structures tab: random ones from a seed, typed ones, and as text
// (src/core/structures/operations.cpp)
import { Rng } from '../random';
import { StructOpKind } from '../structure-state';
import {
  MAX_ELEMENTS,
  MAX_KEY,
  MAX_OPERATIONS,
  MAX_RANDOM_KEY,
  MAX_SIZE,
  MIN_SIZE,
  Operation,
  StructureKind,
  operation,
} from './common';

/** What can be typed for a structure, for the error messages */
function operationWords(kind: StructureKind): string {
  if (kind === StructureKind.Heap) return 'insert, extract or build';
  if (kind === StructureKind.UnionFind) return 'union or find';
  return 'insert, delete or find';
}

function example(kind: StructureKind): string {
  if (kind === StructureKind.Heap) return 'build 9 4 7 1, insert 3, extract';
  if (kind === StructureKind.UnionFind) return 'union 1 2, union 3 4, find 2';
  return 'insert 50 30 70, delete 30, find 70';
}

/**
 * The operations a seed makes for a structure: insert `size` random keys, then find and delete some
 * (heap: build, insert, extract; union-find: make `size` sets, union random pairs, find some)
 */
export function randomOperations(kind: StructureKind, size: number, seed: number): Operation[] {
  size = Math.min(Math.max(size, MIN_SIZE), MAX_SIZE);
  const rng = new Rng(seed);
  const ops: Operation[] = [];
  if (kind === StructureKind.UnionFind) {
    ops.push(operation(StructOpKind.Create, size));
    for (let i = 0; i < Math.floor((size * 2) / 3); i++) {
      const a = rng.uniform(0, size - 1);
      const b = rng.uniform(0, size - 1);
      ops.push(operation(StructOpKind.Union, a, b));
    }
    for (let i = 0; i < 3; i++) ops.push(operation(StructOpKind.Find, rng.uniform(0, size - 1)));
    return ops;
  }
  const keys: number[] = [];
  for (let i = 0; i < size; i++) keys.push(rng.uniform(1, MAX_RANDOM_KEY));
  if (kind === StructureKind.Heap) {
    const half = Math.floor((size + 1) / 2);
    ops.push(operation(StructOpKind.Build, 0, -1, keys.slice(0, half)));
    for (let i = half; i < size; i++) ops.push(operation(StructOpKind.Insert, keys[i]));
    for (let i = 0; i < Math.min(3, size); i++) ops.push(operation(StructOpKind.ExtractMin));
    return ops;
  }
  for (const key of keys) ops.push(operation(StructOpKind.Insert, key));
  ops.push(operation(StructOpKind.Find, keys[rng.uniform(0, size - 1)]));
  ops.push(operation(StructOpKind.Find, rng.uniform(1, MAX_RANDOM_KEY)));
  const order = [...keys];
  rng.shuffle(order);
  for (let i = 0; i < Math.floor(size / 3); i++) ops.push(operation(StructOpKind.Delete, order[i]));
  if (kind === StructureKind.HashChaining || kind === StructureKind.HashProbing) {
    for (let i = 0; i < 2; i++) {
      ops.push(operation(StructOpKind.Insert, rng.uniform(1, MAX_RANDOM_KEY)));
    }
  }
  return ops;
}

export interface ParsedOperations {
  operations: Operation[];
  /** Nothing usable; empty when fine */
  error: string;
  /** Something was changed or dropped (shown under the input) */
  note: string;
}

const INSERT_WORDS = ['insert', 'add', 'ins', 'push', 'put', 'i'];
const DELETE_WORDS = ['delete', 'remove', 'del', 'erase', 'rm', 'd'];
const FIND_WORDS = ['find', 'search', 'contains', 'lookup', 'has', 'get', 'f', 's'];
const EXTRACT_WORDS = ['extract', 'pop', 'extractmin', 'deletemin'];
const BUILD_WORDS = ['build', 'heapify'];
const UNION_WORDS = ['union', 'join', 'merge', 'u'];

const isDigit = (c: string): boolean => c >= '0' && c <= '9';
const isAlpha = (c: string): boolean => (c >= 'a' && c <= 'z') || (c >= 'A' && c <= 'Z');

/**
 * Operations typed by the user: "insert 5, delete 3, find 7", "5 3 8" (inserts; union-find: pairs
 * to union), "build 9 4 7, extract". A word sets the operation for the numbers after it. Union-find
 * lists get a Create first that makes the sets up to the largest element.
 */
export function parseOperations(text: string, kind: StructureKind): ParsedOperations {
  const heap = kind === StructureKind.Heap;
  const sets = kind === StructureKind.UnionFind;
  const standard = sets ? StructOpKind.Union : StructOpKind.Insert;
  let verb = standard;
  const ops: Operation[] = [];
  let pending = -1; // union: the first element, waiting for the second
  let negative = false;
  let clamped = false;
  let odd = false;
  let previous = ''; // the last word
  const fail = (error: string): ParsedOperations => ({ operations: [], error, note: '' });
  let i = 0;
  while (i < text.length) {
    const c = text[i];
    if (isDigit(c)) {
      negative = negative || (i > 0 && text[i - 1] === '-');
      let value = 0;
      while (i < text.length && isDigit(text[i])) {
        value = Math.min(value * 10 + Number(text[i]), 1_000_000_000);
        i++;
      }
      previous = '';
      if (sets) {
        if (value >= MAX_ELEMENTS) return fail(`Union-find elements are 0..${MAX_ELEMENTS - 1}.`);
        if (verb === StructOpKind.Find) {
          ops.push(operation(StructOpKind.Find, value));
        } else if (pending < 0) {
          pending = value;
        } else {
          ops.push(operation(StructOpKind.Union, pending, value));
          pending = -1;
        }
        continue;
      }
      if (value > MAX_KEY) {
        clamped = true;
        value = MAX_KEY;
      }
      if (heap && verb === StructOpKind.Delete) {
        return fail('A heap only takes out its smallest key: use extract.');
      }
      if (heap && verb === StructOpKind.Find) {
        return fail('A heap has no find: it only knows where its smallest key is.');
      }
      if (verb === StructOpKind.Build) ops[ops.length - 1].keys.push(value);
      else ops.push(operation(verb, value));
      continue;
    }
    if (!isAlpha(c)) {
      i++;
      continue;
    }
    let word = '';
    while (i < text.length && isAlpha(text[i])) {
      word += text[i].toLowerCase();
      i++;
    }
    const before = previous;
    previous = word;
    let next = standard;
    if (word === 'and' || word === 'then') continue;
    if (word === 'min') {
      // "extract min", "delete min"
      if (EXTRACT_WORDS.includes(before)) continue;
      if (!heap || !DELETE_WORDS.includes(before)) {
        return fail(`Unknown word "${word}": use ${operationWords(kind)}.`);
      }
      next = StructOpKind.ExtractMin;
    } else if (INSERT_WORDS.includes(word)) {
      next = StructOpKind.Insert;
    } else if (DELETE_WORDS.includes(word)) {
      next = StructOpKind.Delete;
    } else if (FIND_WORDS.includes(word)) {
      next = StructOpKind.Find;
    } else if (EXTRACT_WORDS.includes(word)) {
      next = StructOpKind.ExtractMin;
    } else if (BUILD_WORDS.includes(word)) {
      next = StructOpKind.Build;
    } else if (UNION_WORDS.includes(word)) {
      next = StructOpKind.Union;
    } else {
      return fail(`Unknown word "${word}": use ${operationWords(kind)}.`);
    }
    const allowed = sets
      ? next === StructOpKind.Union || next === StructOpKind.Find
      : heap
        ? next !== StructOpKind.Union
        : next === StructOpKind.Insert ||
          next === StructOpKind.Delete ||
          next === StructOpKind.Find;
    if (!allowed) return fail(`"${word}" does not work here: use ${operationWords(kind)}.`);
    if (pending >= 0) {
      odd = true;
      pending = -1;
    }
    if (next === StructOpKind.ExtractMin) {
      ops.push(operation(StructOpKind.ExtractMin));
      verb = standard;
    } else if (next === StructOpKind.Build) {
      ops.push(operation(StructOpKind.Build));
      verb = StructOpKind.Build;
    } else {
      verb = next;
    }
  }
  odd = odd || pending >= 0;
  let kept = ops.filter((op) => op.kind !== StructOpKind.Build || op.keys.length > 0);
  if (kept.length === 0) return fail(`Type operations, e.g. ${example(kind)}`);
  let note = '';
  if (kept.length > MAX_OPERATIONS) {
    kept = kept.slice(0, MAX_OPERATIONS);
    note += `Only the first ${MAX_OPERATIONS} operations are used. `;
  }
  if (negative) note += 'Minus signs were ignored. ';
  if (clamped) note += `Keys above ${MAX_KEY} became ${MAX_KEY}. `;
  if (odd) note += 'Union takes two elements: a single one was ignored. ';
  if (sets) {
    let largest = 1;
    for (const op of kept) largest = Math.max(largest, op.a, op.b);
    kept.unshift(operation(StructOpKind.Create, largest + 1));
  }
  return { operations: kept, error: '', note: note.trimEnd() };
}

/** "insert 5", "extract", "union 3 7", "build 4 8 1", "make 12 sets" */
export function operationText(op: Operation, kind: StructureKind): string {
  switch (op.kind) {
    case StructOpKind.Insert:
      return `insert ${op.a}`;
    case StructOpKind.Delete:
      return `delete ${op.a}`;
    case StructOpKind.Find:
      return `find ${op.a}`;
    case StructOpKind.ExtractMin:
      return 'extract';
    case StructOpKind.Build:
      return ['build', ...op.keys].join(' ');
    case StructOpKind.Union:
      return `union ${op.a} ${op.b}`;
    case StructOpKind.Create:
      return kind === StructureKind.UnionFind ? `make ${op.a} sets` : 'new table';
  }
}

/** All but Create, comma-separated: parseOperations reads it back */
export function operationsText(ops: readonly Operation[], kind: StructureKind): string {
  return ops
    .filter((op) => op.kind !== StructOpKind.Create)
    .map((op) => operationText(op, kind))
    .join(', ');
}
