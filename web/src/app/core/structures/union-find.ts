// Union-find (disjoint sets): union by rank and find with path compression, on a parent array
// (src/core/structures/union_find.cpp)
import { EMPTY_CELL, StructMarkKind, StructOpKind, StructureTracer } from '../structure-state';
import { DataStructure, Operation, Run, StructureKind } from './common';

const PARENT = 0;
const RANK = 1;

/** Walks up to the root, then points every node on the way straight at it */
function* find(t: StructureTracer, x: number, root: { value: number }): Run {
  let r = x;
  yield t.markCell(PARENT, r, StructMarkKind.Path, 3);
  while (t.cell(PARENT, r) !== r) {
    r = t.cell(PARENT, r);
    yield t.markCell(PARENT, r, StructMarkKind.Path, 4);
  }
  yield t.markCell(PARENT, r, StructMarkKind.Found, 4);
  while (t.cell(PARENT, x) !== r) {
    const next = t.cell(PARENT, x);
    yield t.setCell(PARENT, x, r, 6);
    x = next;
  }
  root.value = r;
}

function* unionFindRun(t: StructureTracer, operations: readonly Operation[]): Run {
  for (const op of operations) {
    switch (op.kind) {
      case StructOpKind.Create:
        yield t.op(op.kind, op.a, -1, 0);
        yield t.resize(RANK, op.a, 0, 1);
        yield t.resize(PARENT, op.a, EMPTY_CELL, 1);
        for (let i = 0; i < op.a; i++) yield t.setCell(PARENT, i, i, 1);
        break;
      case StructOpKind.Find: {
        yield t.op(op.kind, op.a, -1, 2);
        const root = { value: -1 };
        yield* find(t, op.a, root);
        yield t.message(`${op.a} is in the set of ${root.value}`, 7);
        break;
      }
      case StructOpKind.Union: {
        yield t.op(op.kind, op.a, op.b, 8);
        const x = { value: -1 };
        const y = { value: -1 };
        yield* find(t, op.a, x);
        yield* find(t, op.b, y);
        let rx = x.value;
        let ry = y.value;
        if (rx === ry) {
          yield t.message(`${op.a} and ${op.b} are already in the same set`, 10);
          break;
        }
        yield t.compareCell(t.cell(RANK, rx), RANK, ry, 11);
        if (t.cell(RANK, rx) < t.cell(RANK, ry)) [rx, ry] = [ry, rx];
        yield t.setCell(PARENT, ry, rx, 12);
        if (t.cell(RANK, rx) === t.cell(RANK, ry)) {
          yield t.setCell(RANK, rx, t.cell(RANK, rx) + 1, 13);
        }
        break;
      }
      default:
        break;
    }
  }
}

export const disjointSetStructures: DataStructure[] = [
  {
    id: 'union_find',
    name: 'Union-find',
    family: 'Disjoint sets',
    description:
      'Keeps elements in disjoint sets, each a tree whose root names the set (parent[root] = root). ' +
      'Union hangs the root of the lower tree (by rank, an upper bound on its height) below the ' +
      'other root. Find walks up to the root and then points every node on the way straight at it ' +
      '(path compression). Together they make each operation take nearly constant time (the inverse Ackermann function of n, at most 4 in practice).',
    pseudocode: [
      'makeSet(x):',
      '  parent[x] = x; rank[x] = 0',
      'find(x):',
      '  r = x',
      '  while parent[r] != r: r = parent[r]',
      '  while parent[x] != r:  (path compression)',
      '    next = parent[x]; parent[x] = r; x = next',
      '  return r',
      'union(x, y):',
      '  rx = find(x); ry = find(y)',
      '  if rx == ry: already in the same set, stop',
      '  if rank[rx] < rank[ry]: swap rx and ry',
      '  parent[ry] = rx',
      '  if rank[rx] == rank[ry]: rank[rx] = rank[rx] + 1',
    ],
    time: 'nearly O(1) amortized',
    space: 'O(n)',
    kind: StructureKind.UnionFind,
    operations: 'union, find',
    run: unionFindRun,
  },
];
