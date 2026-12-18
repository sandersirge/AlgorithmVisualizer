// The data structures tab (tests/structures_test.cpp): every structure runs random operation lists
// from many seeds, and after every operation the state keeps the structure's rules (heap order,
// search tree order, AVL heights and balance, the red-black rules, hash tables holding exactly the
// live keys, union-find sets) and holds the same keys as a reference. Replaying the events rebuilds
// the tracer's state and undoing them all gives the empty state again.
import { describe, expect, it, vi } from 'vitest';
import { Event, EventType } from './event';
import { Rng } from './random';
import {
  BLACK,
  EMPTY_CELL,
  RED,
  StructOpKind,
  StructureState,
  StructureTracer,
  TOMBSTONE,
  applyStructure,
  binaryTreeLayout,
  forestLayout,
  heapLayout,
  initialStructureState,
  liveNodes,
  undoStructure,
} from './structure-state';
import {
  DATA_STRUCTURES,
  DataStructure,
  Operation,
  StructureKind,
  findDataStructure,
  operation,
  operationsText,
  parseOperations,
  randomOperations,
} from './structures';

// Many random rounds: slow machines (and a busy CI runner) need more than the default 5 s
vi.setConfig({ testTimeout: 60_000 });

/** What the structure holds, by a reference implementation */
class Reference {
  keys: number[] = []; // sorted; the heap may hold a key twice
  sets: number[] = []; // union-find: a naive set label per element

  run(op: Operation, kind: StructureKind): void {
    const at = this.keys.indexOf(op.a);
    switch (op.kind) {
      case StructOpKind.Insert:
        if (kind === StructureKind.Heap || at < 0) this.keys.push(op.a);
        break;
      case StructOpKind.Delete:
        if (at >= 0) this.keys.splice(at, 1);
        break;
      case StructOpKind.ExtractMin:
        this.keys.shift();
        break;
      case StructOpKind.Build:
        this.keys.push(...op.keys);
        break;
      case StructOpKind.Create:
        this.sets = Array.from({ length: op.a }, (_, i) => i);
        break;
      case StructOpKind.Union: {
        const from = this.sets[op.b];
        const to = this.sets[op.a];
        this.sets = this.sets.map((s) => (s === from ? to : s));
        break;
      }
      default:
        break;
    }
    this.keys.sort((a, b) => a - b);
  }
}

/** Checks the structure's rules on a state; returns the problems and the keys it holds (sorted) */
function checkRules(
  s: StructureState,
  kind: StructureKind,
): { problems: string[]; keys: number[] } {
  const problems: string[] = [];
  const require = (condition: boolean, what: string): void => {
    if (!condition && problems.length === 0) problems.push(what);
  };
  const keys: number[] = [];
  switch (kind) {
    case StructureKind.Heap: {
      const a = s.arrays[0];
      a.forEach((v, i) => {
        require(v >= 0, 'heap cells hold keys');
        if (i > 0) require(a[Math.floor((i - 1) / 2)] <= v, 'heap order');
        keys.push(v);
      });
      break;
    }
    case StructureKind.SearchTree:
    case StructureKind.Avl:
    case StructureKind.RedBlack: {
      if (s.root >= 0) {
        require(s.nodes[s.root].link[2] === -1, 'the root has no parent');
        if (kind === StructureKind.RedBlack)
          require(s.nodes[s.root].colour === BLACK, 'black root');
      }
      const order: number[] = [];
      // Returns [height, black height]
      const walk = (x: number, parent: number): [number, number] => {
        if (x < 0 || problems.length > 0 || order.length > s.nodes.length) return [0, 1];
        const n = s.nodes[x];
        require(n.alive, 'tree nodes are alive');
        require(n.link[2] === parent, 'parent links match');
        const [lh, lb] = walk(n.link[0], x);
        order.push(n.key);
        const [rh, rb] = walk(n.link[1], x);
        if (kind === StructureKind.Avl) {
          require(n.height === 1 + Math.max(lh, rh), `AVL height of ${n.key}`);
          require(Math.abs(lh - rh) <= 1, `AVL balance at ${n.key}`);
        }
        if (kind === StructureKind.RedBlack) {
          require(lb === rb, `equal black heights below ${n.key}`);
          for (const child of [n.link[0], n.link[1]]) {
            require(n.colour === BLACK ||
              child < 0 ||
              s.nodes[child].colour === BLACK, 'no red node has a red child');
          }
        }
        return [1 + Math.max(lh, rh), lb + (n.colour === BLACK ? 1 : 0)];
      };
      walk(s.root, -1);
      for (let i = 1; i < order.length; i++) require(order[i - 1] < order[i], 'search tree order');
      keys.push(...order);
      require(order.length === liveNodes(s), 'every live node is in the tree');
      break;
    }
    case StructureKind.HashChaining: {
      const buckets = s.arrays[0];
      const m = buckets.length;
      let seen = 0;
      for (let b = 0; b < m; b++) {
        for (let x = buckets[b]; x >= 0 && seen <= s.nodes.length; x = s.nodes[x].link[0]) {
          const n = s.nodes[x];
          require(n.alive, 'chained nodes are alive');
          require(n.key % m === b, `${n.key} is in its bucket`);
          keys.push(n.key);
          seen++;
        }
      }
      require(seen === liveNodes(s), 'every live node is in a chain');
      require(seen <= m, 'load factor at most 1');
      break;
    }
    case StructureKind.HashProbing: {
      const slots = s.arrays[0];
      const m = slots.length;
      let used = 0;
      for (let i = 0; i < m; i++) {
        const key = slots[i];
        if (key !== EMPTY_CELL) used++;
        if (key < 0) continue;
        keys.push(key);
        for (let j = key % m; j !== i; j = (j + 1) % m) {
          require(slots[j] !== EMPTY_CELL, `${key} is reachable`);
        }
      }
      require(used * 10 <= 7 * m, 'keys and tombstones fill at most 70%');
      break;
    }
    case StructureKind.UnionFind:
      break;
  }
  return { problems, keys: keys.sort((a, b) => a - b) };
}

/** The root of x in the parent array, without changing it */
function rootOf(s: StructureState, x: number): number {
  for (let steps = 0; s.arrays[0][x] !== x && steps <= s.arrays[0].length; steps++) {
    x = s.arrays[0][x];
  }
  return x;
}

function sameSets(s: StructureState, reference: Reference): boolean {
  const n = s.arrays[0].length;
  if (n !== reference.sets.length) return false;
  for (let a = 0; a < n; a++) {
    if (s.arrays[0][rootOf(s, a)] !== rootOf(s, a)) return false;
    for (let b = 0; b < n; b++) {
      const together = rootOf(s, a) === rootOf(s, b);
      if (together !== (reference.sets[a] === reference.sets[b])) return false;
    }
  }
  return true;
}

/**
 * Runs the operations, checking the rules and the contents before every operation and at the end;
 * then replays and undoes all events. Returns the problems found.
 */
function checkRun(structure: DataStructure, ops: Operation[]): string[] {
  const tracer = new StructureTracer();
  const events = [...structure.run(tracer, ops)];
  const state = initialStructureState();
  const reference = new Reference();
  const problems: string[] = [];
  let done = 0;
  const checkNow = (at: string): void => {
    const { problems: broken, keys } = checkRules(state, structure.kind);
    problems.push(...broken.map((p) => `${at}: ${p}`));
    if (structure.kind === StructureKind.UnionFind) {
      if (!sameSets(state, reference)) problems.push(`${at}: the same sets as the reference`);
    } else if (keys.join() !== reference.keys.join()) {
      problems.push(`${at}: the same keys as the reference`);
    }
  };
  for (const e of events) {
    if (e.line < -1 || e.line >= structure.pseudocode.length) problems.push('pseudocode lines');
    if (e.begins !== (e.type === EventType.StructOp)) problems.push('operations start steps');
    if (e.type === EventType.StructOp) {
      checkNow(`before operation ${state.ops.length}`);
      // The hash tables' own Create is not in the list
      if (e.a !== StructOpKind.Create || structure.kind === StructureKind.UnionFind) {
        if (done >= ops.length || ops[done].kind !== e.a) problems.push('operations in order');
        if (done < ops.length) reference.run(ops[done], structure.kind);
        done++;
      }
    }
    applyStructure(state, e);
  }
  checkNow('at the end');
  if (done !== ops.length) problems.push('every operation ran');
  if (JSON.stringify(state) !== JSON.stringify(tracer.state)) problems.push('replay = tracer');
  for (let i = events.length - 1; i >= 0; i--) undoStructure(state, events[i]);
  if (JSON.stringify(state) !== JSON.stringify(initialStructureState())) {
    problems.push('undo gives the empty state');
  }
  return problems;
}

function run(
  id: string,
  text: string,
): { state: StructureState; events: Event[]; messages: string[] } {
  const structure = findDataStructure(id)!;
  const ops = parseOperations(text, structure.kind).operations;
  const tracer = new StructureTracer();
  const state = initialStructureState();
  const events: Event[] = [];
  for (const e of structure.run(tracer, ops)) {
    applyStructure(state, e);
    events.push(e);
  }
  return { state, events, messages: tracer.messages };
}

describe('data structures', () => {
  it('has seven structures', () => {
    expect(DATA_STRUCTURES.length).toBe(7);
  });

  it('keeps every rule on random operation lists, and replays and undoes exactly', () => {
    for (const structure of DATA_STRUCTURES) {
      for (const size of [2, 5, 12, 24]) {
        for (let seed = 1; seed <= 40; seed++) {
          const problems = checkRun(structure, randomOperations(structure.kind, size, seed));
          expect(problems, `${structure.id} size ${size} seed ${seed}`).toEqual([]);
        }
      }
    }
  }, 60_000);

  it('keeps every rule on long mixed lists', () => {
    for (const structure of DATA_STRUCTURES) {
      if (structure.kind === StructureKind.Heap || structure.kind === StructureKind.UnionFind) {
        continue;
      }
      for (let seed = 1; seed <= 30; seed++) {
        const rng = new Rng(seed * 31 + 7);
        const ops: Operation[] = [];
        for (let i = 0; i < 80; i++) {
          const roll = rng.uniform(0, 9);
          const key = rng.uniform(1, 40);
          const kind =
            roll < 5 ? StructOpKind.Insert : roll < 8 ? StructOpKind.Delete : StructOpKind.Find;
          ops.push(operation(kind, key));
        }
        expect(checkRun(structure, ops), `${structure.id} mixed seed ${seed}`).toEqual([]);
      }
    }
  }, 60_000);

  it('takes the textbook rotations', () => {
    expect(run('avl', 'insert 3 2 1').state.rotations).toBe(1);
    expect(run('avl', 'insert 1 2 3').state.rotations).toBe(1);
    expect(run('avl', 'insert 3 1 2').state.rotations).toBe(2);
    expect(run('avl', 'insert 1 3 2').state.rotations).toBe(2);
    expect(run('avl', 'insert 2 1 3 4 delete 1').state.rotations).toBe(1);
    expect(run('bst', 'insert 1 2 3 4 5').state.rotations).toBe(0);
    expect(run('red_black', 'insert 1 2 3').state.rotations).toBe(1);
    expect(run('red_black', 'insert 3 1 2').state.rotations).toBe(2);
    // 20 10 30, then 40: the uncle 10 is red, so case 1 only recolours (30, 10, 20; the root back
    // to black; the first insert made the root black)
    const { state, events } = run('red_black', 'insert 20 10 30 40');
    expect(state.rotations).toBe(0);
    expect(events.filter((e) => e.type === EventType.StructInfo).length).toBe(5);
    expect(state.nodes.filter((n) => n.colour === RED).length).toBe(1);
  });

  it('extracts the smallest keys, probes past tombstones, rehashes and compresses paths', () => {
    const heap = run('binary_heap', 'build 5 3 8 1 9 2 7, extract extract extract');
    const taken = heap.events
      .filter((e) => e.type === EventType.Message && heap.messages[e.a].startsWith('Took out'))
      .map((e) => heap.messages[e.a]);
    expect(taken).toEqual(['Took out 1', 'Took out 2', 'Took out 3']);
    expect(heap.state.arrays[0].length).toBe(4);

    let s = run('hash_probing', 'insert 3 10, delete 3').state;
    expect([s.arrays[0][3], s.arrays[0][4]]).toEqual([TOMBSTONE, 10]);
    s = run('hash_probing', 'insert 3 10, delete 3, insert 17').state;
    expect(s.arrays[0][3]).toBe(17);
    expect(run('hash_probing', 'insert 1 2 3 4').state.arrays[0].length).toBe(7);
    expect(run('hash_probing', 'insert 1 2 3 4 5').state.arrays[0].length).toBe(15);
    expect(run('hash_chaining', 'insert 1 2 3 4 5').state.arrays[0].length).toBe(5);
    expect(run('hash_chaining', 'insert 1 2 3 4 5 6').state.arrays[0].length).toBe(11);
    s = run('union_find', 'union 0 1, union 2 3, union 0 2, find 3').state;
    expect([s.arrays[0][3], s.arrays[0][2], s.arrays[1][0]]).toEqual([0, 0, 2]);
  });

  it('reads typed operations', () => {
    const text = (typed: string, kind: StructureKind): string =>
      operationsText(parseOperations(typed, kind).operations, kind);
    expect(text('insert 5, delete 3, find 7', StructureKind.SearchTree)).toBe(
      'insert 5, delete 3, find 7',
    );
    expect(text('5 3 8', StructureKind.Avl)).toBe('insert 5, insert 3, insert 8');
    expect(text('Build 9 4 7, extract min, insert 3, delete min', StructureKind.Heap)).toBe(
      'build 9 4 7, extract, insert 3, extract',
    );
    expect(parseOperations('delete 4', StructureKind.Heap).error).toBe(
      'A heap only takes out its smallest key: use extract.',
    );
    expect(parseOperations('find 4', StructureKind.Heap).error).not.toBe('');
    expect(parseOperations('extract', StructureKind.HashChaining).error).toBe(
      '"extract" does not work here: use insert, delete or find.',
    );
    expect(parseOperations('insert 5 frobnicate 3', StructureKind.Avl).error).toBe(
      'Unknown word "frobnicate": use insert, delete or find.',
    );
    expect(parseOperations('', StructureKind.RedBlack).error).toBe(
      'Type operations, e.g. insert 50 30 70, delete 30, find 70',
    );
    let p = parseOperations('insert -4 1500', StructureKind.SearchTree);
    expect(operationsText(p.operations, StructureKind.SearchTree)).toBe('insert 4, insert 999');
    expect(p.note).toBe('Minus signs were ignored. Keys above 999 became 999.');
    p = parseOperations('1 2 3 4 5, find 2', StructureKind.UnionFind);
    expect(p.operations.length).toBe(4);
    expect(p.operations[0]).toEqual(operation(StructOpKind.Create, 5));
    expect(operationsText(p.operations, StructureKind.UnionFind)).toBe(
      'union 1 2, union 3 4, find 2',
    );
    expect(p.note).toBe('Union takes two elements: a single one was ignored.');
    expect(parseOperations('union 1 40', StructureKind.UnionFind).error).toBe(
      'Union-find elements are 0..31.',
    );
    for (const structure of DATA_STRUCTURES) {
      if (structure.kind === StructureKind.UnionFind) continue;
      const ops = randomOperations(structure.kind, 12, 9);
      const again = parseOperations(operationsText(ops, structure.kind), structure.kind);
      expect(again.error).toBe('');
      expect(again.operations).toEqual(ops);
    }
  });

  it('lays out the trees', () => {
    const s = run('bst', 'insert 4 2 6 1 3').state;
    const spots = binaryTreeLayout(s);
    expect(spots.map((spot) => s.nodes[spot.id].key)).toEqual([1, 2, 3, 4, 6]);
    expect([spots[3].depth, spots[0].depth, spots[4].x]).toEqual([0, 2, 4]);
    const heap = heapLayout(run('binary_heap', 'build 1 2 3 4 5 6').state);
    expect([heap.length, heap[0].id, heap[3].id, heap[3].depth]).toEqual([6, 3, 0, 0]);
    const forest = forestLayout(run('union_find', 'union 0 1, union 2 3').state);
    expect(forest.length).toBe(4);
    expect(forest[0].id).toBe(1);
    expect(forest[1]).toEqual({ id: 0, parent: -1, x: 0, depth: 0 });
    expect([forest[3].id, forest[3].x]).toEqual([2, 1]);
  });
});
