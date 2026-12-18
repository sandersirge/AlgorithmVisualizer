// Hash tables: separate chaining (a linked list per bucket) and open addressing with linear probing
// (deletes leave tombstones). Both grow and rehash when they get too full. The hash of a key is the
// key modulo the table size. (src/core/structures/hashing.cpp)
import {
  EMPTY_CELL,
  StructLinkKind,
  StructMarkKind,
  StructOpKind,
  StructureTracer,
  TOMBSTONE,
  liveNodes,
} from '../structure-state';
import {
  CHAINING_BUCKETS,
  DataStructure,
  Operation,
  PROBING_SLOTS,
  Run,
  StructureKind,
} from './common';

const { Left } = StructLinkKind;
const TABLE = 0; // buckets (chaining: the first node's id) or slots (probing: keys)

// Chaining ---------------------------------------------------------------------------------------

/** The nodes of every chain, bucket by bucket, front to back */
function allChained(t: StructureTracer): number[] {
  const nodes: number[] = [];
  for (let b = 0; b < t.arraySize(TABLE); b++) {
    for (let x = t.cell(TABLE, b); x >= 0; x = t.left(x)) nodes.push(x);
  }
  return nodes;
}

function* chainRehash(t: StructureTracer): Run {
  const m = t.arraySize(TABLE);
  const grown = 2 * m + 1;
  const nodes = allChained(t);
  for (let b = 0; b < m; b++) {
    if (t.cell(TABLE, b) !== EMPTY_CELL) yield t.setCell(TABLE, b, EMPTY_CELL, 20);
  }
  yield t.resize(TABLE, grown, EMPTY_CELL, 20);
  for (const x of nodes) {
    const b = t.key(x) % grown;
    const head = t.cell(TABLE, b);
    if (t.left(x) !== head) yield t.setLink(x, Left, head, 21);
    yield t.setCell(TABLE, b, x, 21);
  }
}

function* chainInsert(t: StructureTracer, key: number): Run {
  const m = t.arraySize(TABLE);
  const b = key % m;
  yield t.markCell(TABLE, b, StructMarkKind.Focus, 1);
  for (let x = t.cell(TABLE, b); x >= 0; x = t.left(x)) {
    yield t.compareNode(key, x, 3);
    if (t.key(x) === key) {
      yield t.message(`${key} is already in the table`, 3);
      return;
    }
  }
  const z = t.nodeCount();
  const head = t.cell(TABLE, b);
  yield t.newNode(key, 4);
  if (head >= 0) yield t.setLink(z, Left, head, 4);
  yield t.setCell(TABLE, b, z, 4);
  const n = liveNodes(t.state);
  if (n > m) {
    yield t.message(
      `${n} keys in ${m} buckets: the load factor is above 1, rehash into ${2 * m + 1} buckets`,
      5,
    );
    yield* chainRehash(t);
  }
}

function* chainFind(t: StructureTracer, key: number): Run {
  const b = key % t.arraySize(TABLE);
  yield t.markCell(TABLE, b, StructMarkKind.Focus, 7);
  for (let x = t.cell(TABLE, b); x >= 0; x = t.left(x)) {
    yield t.compareNode(key, x, 9);
    if (t.key(x) === key) {
      yield t.mark(x, StructMarkKind.Found, 9);
      return;
    }
  }
  yield t.message(`${key} is not in the table`, 10);
}

function* chainDelete(t: StructureTracer, key: number): Run {
  const b = key % t.arraySize(TABLE);
  yield t.markCell(TABLE, b, StructMarkKind.Focus, 12);
  let prev = -1;
  for (let x = t.cell(TABLE, b); x >= 0; x = t.left(x)) {
    yield t.compareNode(key, x, 14);
    if (t.key(x) === key) {
      yield t.mark(x, StructMarkKind.Found, 14);
      if (prev < 0) yield t.setCell(TABLE, b, t.left(x), 15);
      else yield t.setLink(prev, Left, t.left(x), 15);
      yield t.freeNode(x, 16);
      return;
    }
    prev = x;
  }
  yield t.message(`${key} is not in the table`, 18);
}

function* chainingRun(t: StructureTracer, operations: readonly Operation[]): Run {
  yield t.op(StructOpKind.Create, CHAINING_BUCKETS, -1, 19);
  yield t.resize(TABLE, CHAINING_BUCKETS, EMPTY_CELL, 20);
  for (const op of operations) {
    if (op.kind === StructOpKind.Insert) {
      yield t.op(op.kind, op.a, -1, 0);
      yield* chainInsert(t, op.a);
    } else if (op.kind === StructOpKind.Find) {
      yield t.op(op.kind, op.a, -1, 6);
      yield* chainFind(t, op.a);
    } else if (op.kind === StructOpKind.Delete) {
      yield t.op(op.kind, op.a, -1, 11);
      yield* chainDelete(t, op.a);
    }
  }
}

// Linear probing ---------------------------------------------------------------------------------

function countCells(t: StructureTracer, tombstones: boolean): number {
  let count = 0;
  for (let i = 0; i < t.arraySize(TABLE); i++) {
    const v = t.cell(TABLE, i);
    if (tombstones ? v === TOMBSTONE : v >= 0) count++;
  }
  return count;
}

function* probeRehash(t: StructureTracer): Run {
  const m = t.arraySize(TABLE);
  const grown = 2 * m + 1;
  const keys: number[] = [];
  for (let i = 0; i < m; i++) if (t.cell(TABLE, i) >= 0) keys.push(t.cell(TABLE, i));
  for (let i = 0; i < m; i++) {
    if (t.cell(TABLE, i) !== EMPTY_CELL) yield t.setCell(TABLE, i, EMPTY_CELL, 19);
  }
  yield t.resize(TABLE, grown, EMPTY_CELL, 19);
  for (const key of keys) {
    let i = key % grown;
    while (t.cell(TABLE, i) !== EMPTY_CELL) {
      yield t.markCell(TABLE, i, StructMarkKind.Path, 20);
      i = (i + 1) % grown;
    }
    yield t.setCell(TABLE, i, key, 20);
  }
}

function* probeInsert(t: StructureTracer, key: number): Run {
  const m = t.arraySize(TABLE);
  let i = key % m;
  let tombstone = -1;
  yield t.markCell(TABLE, i, StructMarkKind.Focus, 1);
  for (let probes = 0; probes < m && t.cell(TABLE, i) !== EMPTY_CELL; probes++) {
    if (t.cell(TABLE, i) === TOMBSTONE) {
      yield t.markCell(TABLE, i, StructMarkKind.Path, 4);
      if (tombstone < 0) tombstone = i;
    } else {
      yield t.compareCell(key, TABLE, i, 3);
      if (t.cell(TABLE, i) === key) {
        yield t.message(`${key} is already in the table`, 3);
        return;
      }
    }
    i = (i + 1) % m;
  }
  if (tombstone >= 0) {
    yield t.message(`Reuse the tombstone in slot ${tombstone}`, 6);
    i = tombstone;
  }
  yield t.setCell(TABLE, i, key, 7);
  const n = countCells(t, false);
  const tombstones = countCells(t, true);
  if ((n + tombstones) * 10 > 7 * m) {
    yield t.message(
      `${n} keys and ${tombstones} tombstones fill more than 70% of ${m} slots: rehash ` +
        `into ${2 * m + 1} slots`,
      8,
    );
    yield* probeRehash(t);
  }
}

/** Find (erase = false) or delete: probe from the key's home slot until the key or an empty slot */
function* probeFind(t: StructureTracer, key: number, erase: boolean): Run {
  const m = t.arraySize(TABLE);
  let i = key % m;
  yield t.markCell(TABLE, i, StructMarkKind.Focus, erase ? 16 : 10);
  for (let probes = 0; probes < m && t.cell(TABLE, i) !== EMPTY_CELL; probes++) {
    if (t.cell(TABLE, i) === TOMBSTONE) {
      yield t.markCell(TABLE, i, StructMarkKind.Path, erase ? 16 : 13);
    } else {
      yield t.compareCell(key, TABLE, i, erase ? 16 : 12);
      if (t.cell(TABLE, i) === key) {
        yield t.markCell(TABLE, i, StructMarkKind.Found, erase ? 16 : 12);
        if (erase) yield t.setCell(TABLE, i, TOMBSTONE, 17);
        return;
      }
    }
    i = (i + 1) % m;
  }
  yield t.message(`${key} is not in the table`, erase ? 16 : 14);
}

function* probingRun(t: StructureTracer, operations: readonly Operation[]): Run {
  yield t.op(StructOpKind.Create, PROBING_SLOTS, -1, 18);
  yield t.resize(TABLE, PROBING_SLOTS, EMPTY_CELL, 19);
  for (const op of operations) {
    if (op.kind === StructOpKind.Insert) {
      yield t.op(op.kind, op.a, -1, 0);
      yield* probeInsert(t, op.a);
    } else if (op.kind === StructOpKind.Find) {
      yield t.op(op.kind, op.a, -1, 9);
      yield* probeFind(t, op.a, false);
    } else if (op.kind === StructOpKind.Delete) {
      yield t.op(op.kind, op.a, -1, 15);
      yield* probeFind(t, op.a, true);
    }
  }
}

export const hashStructures: DataStructure[] = [
  {
    id: 'hash_chaining',
    name: 'Hash table (chaining)',
    family: 'Hash tables',
    description:
      'Each key goes to bucket key mod m, and every bucket holds a linked list (a chain) of its ' +
      'keys, newest first. Keys that land in the same bucket just share its chain. When the load ' +
      'factor (keys per bucket) goes above 1, the table grows to 2m + 1 buckets and every node ' +
      'moves to its new bucket.',
    pseudocode: [
      'insert(key):',
      '  b = key mod m',
      '  for each node x in bucket b:',
      '    if x.key == key: already there, stop',
      '  z = new node(key); z.next = bucket[b]; bucket[b] = z',
      '  n = n + 1; if n / m > 1: rehash(2m + 1)',
      'find(key):',
      '  b = key mod m',
      '  for each node x in bucket b:',
      '    if x.key == key: found',
      '  not found',
      'delete(key):',
      '  b = key mod m; prev = nil',
      '  for each node x in bucket b:',
      '    if x.key == key:',
      '      unlink x: prev.next (or bucket[b]) = x.next',
      '      free x; stop',
      '    prev = x',
      '  not found',
      "rehash(m'):",
      "  take all nodes out; make m' empty buckets",
      "  for each node x: put it first in bucket[x.key mod m']",
    ],
    time: 'O(1) on average',
    space: 'O(n + m)',
    kind: StructureKind.HashChaining,
    operations: 'insert, delete, find',
    run: chainingRun,
  },
  {
    id: 'hash_probing',
    name: 'Hash table (linear probing)',
    family: 'Hash tables',
    description:
      'Open addressing: the keys live in the slots themselves. A key starts at slot key mod m and ' +
      'moves on one slot at a time until it finds itself or an empty slot. A delete leaves a ' +
      'tombstone so later searches still probe past it; an insert can reuse one. When keys and ' +
      'tombstones fill more than 70% of the slots, the table grows to 2m + 1 slots.',
    pseudocode: [
      'insert(key):',
      '  i = key mod m; t = none',
      '  while slot[i] is not empty:',
      '    if slot[i] == key: already there, stop',
      '    if slot[i] is a tombstone and t is none: t = i',
      '    i = (i + 1) mod m',
      '  if t is set: i = t  (reuse the tombstone)',
      '  slot[i] = key; n = n + 1',
      '  if (n + tombstones) / m > 0.7: rehash(2m + 1)',
      'find(key):',
      '  i = key mod m',
      '  while slot[i] is not empty:',
      '    if slot[i] == key: found',
      '    i = (i + 1) mod m',
      '  not found',
      'delete(key):',
      '  find the slot i of key as in find',
      '  slot[i] = tombstone  (probes go on past it)',
      "rehash(m'):",
      "  take all keys out; make m' empty slots",
      "  put each key in the first empty slot from key mod m'",
    ],
    time: 'O(1) on average',
    space: 'O(m)',
    kind: StructureKind.HashProbing,
    operations: 'insert, delete, find',
    run: probingRun,
  },
];
