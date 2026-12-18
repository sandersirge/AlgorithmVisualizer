// What the data structures tab draws, as in the desktop app (inc/core/structure_state.hpp): nodes
// with a key, links and labels (search trees, hash chains), up to two arrays (a heap, hash slots or
// buckets, union-find parents and ranks), and the operations run so far. The player builds it by
// applying events and goes back by undoing them (the Struct* events in event.ts).
import { Frame } from './call-stack';
import { Event, EventType, event } from './event';

/** What an operation does (StructOp's a) */
export enum StructOpKind {
  Insert,
  Delete,
  Find,
  ExtractMin, // heap: take out the smallest key
  Build, // heap: append keys and restore the heap order bottom-up (value = how many)
  Union, // union-find: union(value, b)
  Create, // the empty structure is made (hash table: value = buckets; union-find: value = sets)
}

/** Which link of a node StructLink sets (hash chains use Left as "next") */
export enum StructLinkKind {
  Left,
  Right,
  Parent,
}

/** How an item is highlighted during the current operation (StructMark, StructCompare) */
export enum StructMarkKind {
  None,
  Path, // looked at on the way (compared, probed, walked past)
  Found, // the item the operation is after
  Focus, // being worked on (the new node, the ancestor being checked)
  Pivot, // a rotation turns around this node
}

export const EMPTY_CELL = -1; // an unused cell (hash slot, bucket without a chain)
export const TOMBSTONE = -2; // open addressing: a deleted key's slot
export const BLACK = 0; // red-black colours (StructInfo label 1)
export const RED = 1;
export const HEIGHT_LABEL = 0;
export const COLOUR_LABEL = 1;
const MARK_KINDS = 8;

export interface StructNode {
  key: number;
  link: [number, number, number]; // by StructLinkKind
  height: number;
  colour: number;
  alive: boolean;
  /** Packed: operation number * 8 + StructMarkKind (marks of earlier operations are gone) */
  mark: number;
}

export interface StructOperation {
  kind: StructOpKind;
  value: number;
  b: number;
}

export interface StructureState {
  nodes: StructNode[]; // by id; removed nodes stay (not alive) so ids never change
  root: number;
  arrays: [number[], number[]];
  cellMarks: [number[], number[]]; // packed like StructNode.mark
  ops: StructOperation[]; // the operations started so far
  frames: Frame[]; // unused (no call stack), the tabs expect it
  comparisons: number;
  writes: number; // key, link, label and cell changes
  rotations: number; // Pivot marks
}

export function initialStructureState(): StructureState {
  return {
    nodes: [],
    root: -1,
    arrays: [[], []],
    cellMarks: [[], []],
    ops: [],
    frames: [],
    comparisons: 0,
    writes: 0,
    rotations: 0,
  };
}

export function cloneStructureState(s: StructureState): StructureState {
  return {
    ...s,
    nodes: s.nodes.map((n) => ({ ...n, link: [...n.link] as StructNode['link'] })),
    arrays: [[...s.arrays[0]], [...s.arrays[1]]],
    cellMarks: [[...s.cellMarks[0]], [...s.cellMarks[1]]],
    ops: s.ops.map((o) => ({ ...o })),
    frames: [],
  };
}

function packedMark(s: StructureState, kind: StructMarkKind): number {
  return s.ops.length * MARK_KINDS + kind;
}

function visible(s: StructureState, packed: number): StructMarkKind {
  if (Math.floor(packed / MARK_KINDS) !== s.ops.length) return StructMarkKind.None;
  return (packed % MARK_KINDS) as StructMarkKind;
}

/** The highlight of a node in the current operation */
export function markOf(s: StructureState, node: number): StructMarkKind {
  return visible(s, s.nodes[node].mark);
}

/** The highlight of a cell in the current operation */
export function cellMarkOf(s: StructureState, array: number, cell: number): StructMarkKind {
  return visible(s, s.cellMarks[array][cell]);
}

export function liveNodes(s: StructureState): number {
  return s.nodes.filter((n) => n.alive).length;
}

/** The mark of the item an event names: node a (b = -1) or cell a of array b */
function getMark(s: StructureState, e: Event): number {
  return e.b < 0 ? s.nodes[e.a].mark : s.cellMarks[e.b][e.a];
}

function setMark(s: StructureState, e: Event, mark: number): void {
  if (e.b < 0) s.nodes[e.a].mark = mark;
  else s.cellMarks[e.b][e.a] = mark;
}

function resizeArray(s: StructureState, array: number, size: number, fill: number): void {
  const cells = s.arrays[array];
  const marks = s.cellMarks[array];
  while (cells.length > size) {
    cells.pop();
    marks.pop();
  }
  while (cells.length < size) {
    cells.push(fill);
    marks.push(0);
  }
}

export function applyStructure(s: StructureState, e: Event): void {
  switch (e.type) {
    case EventType.StructOp:
      s.ops.push({ kind: e.a, value: e.value, b: e.b });
      break;
    case EventType.StructNew:
      s.nodes.push({
        key: e.value,
        link: [-1, -1, -1],
        height: 1,
        colour: RED,
        alive: true,
        mark: 0,
      });
      break;
    case EventType.StructFree:
      s.nodes[e.a].alive = false;
      break;
    case EventType.StructKey:
      s.nodes[e.a].key = e.value;
      s.writes++;
      break;
    case EventType.StructLink:
      if (e.a < 0) s.root = e.c;
      else s.nodes[e.a].link[e.b] = e.c;
      s.writes++;
      break;
    case EventType.StructInfo:
      if (e.b === HEIGHT_LABEL) s.nodes[e.a].height = e.value;
      else s.nodes[e.a].colour = e.value;
      s.writes++;
      break;
    case EventType.StructCell:
      s.arrays[e.b][e.a] = e.value;
      s.writes++;
      break;
    case EventType.StructResize:
      resizeArray(s, e.a, e.value, e.c);
      break;
    case EventType.StructCompare:
      if (visible(s, getMark(s, e)) === StructMarkKind.None) {
        setMark(s, e, packedMark(s, StructMarkKind.Path));
      }
      s.comparisons++;
      break;
    case EventType.StructMark:
      setMark(s, e, packedMark(s, e.value));
      if (e.value === StructMarkKind.Pivot) s.rotations++;
      break;
    default:
      break;
  }
}

export function undoStructure(s: StructureState, e: Event): void {
  switch (e.type) {
    case EventType.StructOp:
      s.ops.pop();
      break;
    case EventType.StructNew:
      s.nodes.pop();
      break;
    case EventType.StructFree:
      s.nodes[e.a].alive = true;
      break;
    case EventType.StructKey:
      s.nodes[e.a].key = e.old;
      s.writes--;
      break;
    case EventType.StructLink:
      if (e.a < 0) s.root = e.old;
      else s.nodes[e.a].link[e.b] = e.old;
      s.writes--;
      break;
    case EventType.StructInfo:
      if (e.b === HEIGHT_LABEL) s.nodes[e.a].height = e.old;
      else s.nodes[e.a].colour = e.old;
      s.writes--;
      break;
    case EventType.StructCell:
      s.arrays[e.b][e.a] = e.old;
      s.writes--;
      break;
    case EventType.StructResize:
      // Cells that come back were empty when the array shrank (the runs clear them first)
      resizeArray(s, e.a, e.old, EMPTY_CELL);
      break;
    case EventType.StructCompare:
      setMark(s, e, e.c);
      s.comparisons--;
      break;
    case EventType.StructMark:
      setMark(s, e, e.old);
      if (e.value === StructMarkKind.Pivot) s.rotations--;
      break;
    default:
      break;
  }
}

export const structureStateOps = {
  apply: applyStructure,
  undo: undoStructure,
  clone: cloneStructureState,
};

// Layouts ----------------------------------------------------------------------------------------

/**
 * Where the tree views put an item: x in slots of one node width (from 0), depth in levels. id is a
 * node id (search trees) or a cell index (heap, union-find); parent = -1 at a root.
 */
export interface TreeSpot {
  id: number;
  parent: number;
  x: number;
  depth: number;
}

/** A search tree from its root: x = in-order position */
export function binaryTreeLayout(s: StructureState): TreeSpot[] {
  const spots: TreeSpot[] = [];
  const n = s.nodes.length;
  const placed = new Array<boolean>(n).fill(false);
  // In-order walk from a root with an explicit stack of [node, depth, parent]
  const walk = (root: number): void => {
    const stack: [number, number, number][] = [];
    let next: [number, number, number] = [root, 0, -1];
    while ((next[0] >= 0 || stack.length > 0) && spots.length < n) {
      while (next[0] >= 0 && !placed[next[0]]) {
        placed[next[0]] = true; // also guards against a broken tree
        stack.push(next);
        next = [s.nodes[next[0]].link[0], next[1] + 1, next[0]];
      }
      if (stack.length === 0) break;
      const [top, depth, parent] = stack.pop()!;
      spots.push({ id: top, parent, x: spots.length, depth });
      next = [s.nodes[top].link[1], depth + 1, top];
    }
  };
  if (s.root >= 0) walk(s.root);
  // Live nodes cut off in the middle of a step (a rotation, a delete) stand to the right as their own
  // trees, so they do not vanish and come back
  const isChild = new Array<boolean>(n).fill(false);
  for (const node of s.nodes) {
    for (const child of [node.link[0], node.link[1]]) {
      if (node.alive && child >= 0) isChild[child] = true;
    }
  }
  for (let id = 0; id < n; id++) {
    if (s.nodes[id].alive && !placed[id] && !isChild[id]) walk(id);
  }
  return spots;
}

/** The heap in array 0 as a complete binary tree (children of i: 2i + 1, 2i + 2), x in order */
export function heapLayout(s: StructureState): TreeSpot[] {
  const n = s.arrays[0].length;
  const spots: TreeSpot[] = [];
  const stack: [number, number][] = [];
  let i = n > 0 ? 0 : -1;
  let depth = 0;
  while (i >= 0 || stack.length > 0) {
    while (i >= 0) {
      stack.push([i, depth]);
      i = 2 * i + 1 < n ? 2 * i + 1 : -1;
      depth++;
    }
    const [top, level] = stack.pop()!;
    spots.push({
      id: top,
      parent: top === 0 ? -1 : Math.floor((top - 1) / 2),
      x: spots.length,
      depth: level,
    });
    i = 2 * top + 2 < n ? 2 * top + 2 : -1;
    depth = level + 1;
  }
  return spots;
}

/**
 * The union-find forest of the parent array 0: leaves side by side, a parent above the middle of its
 * children; trees by root index
 */
export function forestLayout(s: StructureState): TreeSpot[] {
  const parent = s.arrays[0];
  const n = parent.length;
  const children: number[][] = Array.from({ length: n }, () => []);
  const roots: number[] = [];
  for (let i = 0; i < n; i++) {
    const p = parent[i];
    if (p === i) roots.push(i);
    else if (p >= 0 && p < n) children[p].push(i);
  }
  const spots: TreeSpot[] = [];
  let nextLeaf = 0;
  const x = new Array<number>(n).fill(0);
  for (const root of roots) {
    // Post-order with an explicit stack
    const stack: { id: number; depth: number; next: number }[] = [{ id: root, depth: 0, next: 0 }];
    while (stack.length > 0 && spots.length <= n) {
      const top = stack[stack.length - 1];
      const kids = children[top.id];
      if (top.next < kids.length && stack.length <= n) {
        const child = kids[top.next++];
        stack.push({ id: child, depth: top.depth + 1, next: 0 });
        continue;
      }
      const at = kids.length === 0 ? nextLeaf++ : (x[kids[0]] + x[kids[kids.length - 1]]) / 2;
      x[top.id] = at;
      spots.push({
        id: top.id,
        parent: top.id === root ? -1 : parent[top.id],
        x: at,
        depth: top.depth,
      });
      stack.pop();
    }
  }
  return spots;
}

// Tracer -----------------------------------------------------------------------------------------

/**
 * Builds the events of a data structure run. Like GraphTracer, every method applies its event to the
 * tracer's own state (so the run can read the structure as it is) and returns it to be yielded.
 */
export class StructureTracer {
  readonly state = initialStructureState();
  readonly messages: string[] = [];

  root(): number {
    return this.state.root;
  }
  key(node: number): number {
    return this.state.nodes[node].key;
  }
  link(node: number, kind: StructLinkKind): number {
    return node < 0 ? -1 : this.state.nodes[node].link[kind];
  }
  left(node: number): number {
    return this.link(node, StructLinkKind.Left);
  }
  right(node: number): number {
    return this.link(node, StructLinkKind.Right);
  }
  parent(node: number): number {
    return this.link(node, StructLinkKind.Parent);
  }
  /** Height 0 for the empty subtree (-1) */
  height(node: number): number {
    return node < 0 ? 0 : this.state.nodes[node].height;
  }
  /** Black for the empty subtree (-1) */
  colour(node: number): number {
    return node < 0 ? BLACK : this.state.nodes[node].colour;
  }
  cell(array: number, index: number): number {
    return this.state.arrays[array][index];
  }
  arraySize(array: number): number {
    return this.state.arrays[array].length;
  }
  nodeCount(): number {
    return this.state.nodes.length;
  }

  private record(e: Event): Event {
    applyStructure(this.state, e);
    return e;
  }

  /** A new operation starts (always the start of a coarse step) */
  op(kind: StructOpKind, value: number, b: number, line: number): Event {
    return this.record(event({ type: EventType.StructOp, begins: true, line, a: kind, b, value }));
  }
  /** The node gets the next id, nodeCount() before the call */
  newNode(key: number, line: number): Event {
    return this.record(event({ type: EventType.StructNew, line, a: this.nodeCount(), value: key }));
  }
  freeNode(node: number, line: number): Event {
    return this.record(event({ type: EventType.StructFree, line, a: node, value: this.key(node) }));
  }
  setKey(node: number, key: number, line: number): Event {
    return this.record(
      event({ type: EventType.StructKey, line, a: node, value: key, old: this.key(node) }),
    );
  }
  setLink(node: number, kind: StructLinkKind, target: number, line: number): Event {
    return this.record(
      event({
        type: EventType.StructLink,
        line,
        a: node,
        b: kind,
        c: target,
        old: this.link(node, kind),
      }),
    );
  }
  setRoot(target: number, line: number): Event {
    return this.record(
      event({ type: EventType.StructLink, line, a: -1, b: 0, c: target, old: this.root() }),
    );
  }
  setInfo(node: number, label: number, value: number, line: number): Event {
    const n = this.state.nodes[node];
    return this.record(
      event({
        type: EventType.StructInfo,
        line,
        a: node,
        b: label,
        value,
        old: label === HEIGHT_LABEL ? n.height : n.colour,
      }),
    );
  }
  /** from = the cell the value is copied from (-1 = none); swapHalf = 1 or 2 in a swap, else 0 */
  setCell(
    array: number,
    index: number,
    value: number,
    line: number,
    from = -1,
    swapHalf = 0,
  ): Event {
    return this.record(
      event({
        type: EventType.StructCell,
        flags: swapHalf,
        line,
        a: index,
        b: array,
        c: from,
        value,
        old: this.cell(array, index),
      }),
    );
  }
  resize(array: number, size: number, fill: number, line: number): Event {
    return this.record(
      event({
        type: EventType.StructResize,
        line,
        a: array,
        c: fill,
        value: size,
        old: this.arraySize(array),
      }),
    );
  }
  compareNode(key: number, node: number, line: number): Event {
    const there = this.key(node);
    return this.record(
      event({
        type: EventType.StructCompare,
        line,
        a: node,
        b: -1,
        c: this.state.nodes[node].mark,
        value: key,
        old: Math.sign(key - there),
      }),
    );
  }
  compareCell(key: number, array: number, index: number, line: number): Event {
    const there = this.cell(array, index);
    return this.record(
      event({
        type: EventType.StructCompare,
        line,
        a: index,
        b: array,
        c: this.state.cellMarks[array][index],
        value: key,
        old: Math.sign(key - there),
      }),
    );
  }
  mark(node: number, kind: StructMarkKind, line: number): Event {
    return this.record(
      event({
        type: EventType.StructMark,
        line,
        a: node,
        b: -1,
        value: kind,
        old: this.state.nodes[node].mark,
      }),
    );
  }
  markCell(array: number, index: number, kind: StructMarkKind, line: number): Event {
    return this.record(
      event({
        type: EventType.StructMark,
        line,
        a: index,
        b: array,
        value: kind,
        old: this.state.cellMarks[array][index],
      }),
    );
  }
  message(text: string, line = -1): Event {
    this.messages.push(text);
    return this.record(event({ type: EventType.Message, line, a: this.messages.length - 1 }));
  }
}
