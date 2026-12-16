import { Frame, applyFrame, callEvent, returnEvent, undoFrame } from './call-stack';
import { Event, EventType, Operand, event } from './event';

/** What the sorting view draws: the array, the helper arrays and the markers */
export interface SortState {
  values: number[];
  aux: number[];
  counts: number[];
  sorted: Uint8Array;
  pivot: number;
  rangeLo: number;
  rangeHi: number;
  frames: Frame[];
  comparisons: number;
  swaps: number;
  writes: number;
  auxWrites: number;
  calls: number;
}

export function countsSize(input: readonly number[], keyDivisor = 1): number {
  let maxKey = 0;
  for (const v of input) maxKey = Math.max(maxKey, Math.trunc(v / keyDivisor));
  return Math.max(16, maxKey + 1, input.length);
}

export function initialSortState(input: readonly number[], keyDivisor = 1): SortState {
  return {
    values: [...input],
    aux: new Array(input.length).fill(0),
    counts: new Array(countsSize(input, keyDivisor)).fill(0),
    sorted: new Uint8Array(input.length),
    pivot: -1,
    rangeLo: -1,
    rangeHi: -1,
    frames: [],
    comparisons: 0,
    swaps: 0,
    writes: 0,
    auxWrites: 0,
    calls: 0,
  };
}

export function cloneSortState(s: SortState): SortState {
  return {
    ...s,
    values: [...s.values],
    aux: [...s.aux],
    counts: [...s.counts],
    sorted: s.sorted.slice(),
    frames: s.frames.map((f) => ({ kind: f.kind, args: [...f.args] as Frame['args'] })),
  };
}

export function applySort(s: SortState, e: Event): void {
  switch (e.type) {
    case EventType.Compare:
      s.comparisons++;
      break;
    case EventType.Swap: {
      const t = s.values[e.a];
      s.values[e.a] = s.values[e.b];
      s.values[e.b] = t;
      s.swaps++;
      break;
    }
    case EventType.Set:
      s.values[e.a] = e.value;
      s.writes++;
      break;
    case EventType.AuxSet:
      s.aux[e.a] = e.value;
      s.auxWrites++;
      break;
    case EventType.CountSet:
      s.counts[e.a] = e.value;
      s.auxWrites++;
      break;
    case EventType.MarkSorted:
      s.sorted[e.a] = 1;
      break;
    case EventType.Pivot:
      s.pivot = e.a;
      break;
    case EventType.Range:
      s.rangeLo = e.a;
      s.rangeHi = e.b;
      break;
    case EventType.Call:
    case EventType.Return:
      s.calls += applyFrame(s.frames, e);
      break;
    default:
      break;
  }
}

export function undoSort(s: SortState, e: Event): void {
  switch (e.type) {
    case EventType.Compare:
      s.comparisons--;
      break;
    case EventType.Swap: {
      const t = s.values[e.a];
      s.values[e.a] = s.values[e.b];
      s.values[e.b] = t;
      s.swaps--;
      break;
    }
    case EventType.Set:
      s.values[e.a] = e.old;
      s.writes--;
      break;
    case EventType.AuxSet:
      s.aux[e.a] = e.old;
      s.auxWrites--;
      break;
    case EventType.CountSet:
      s.counts[e.a] = e.old;
      s.auxWrites--;
      break;
    case EventType.MarkSorted:
      s.sorted[e.a] = e.old;
      break;
    case EventType.Pivot:
      s.pivot = e.old;
      break;
    case EventType.Range:
      s.rangeLo = e.old;
      s.rangeHi = e.old2;
      break;
    case EventType.Call:
    case EventType.Return:
      s.calls += undoFrame(s.frames, e);
      break;
    default:
      break;
  }
}

export const sortStateOps = { apply: applySort, undo: undoSort, clone: cloneSortState };

/**
 * The data a sorting algorithm works on. Every method does the operation on the tracer's own copy
 * and returns the event, which the algorithm yields:
 *
 *     yield t.compare(j, j + 1, LINE);
 *     if (t.greater()) yield t.swap(j, j + 1, LINE);
 *
 * Comparisons use key(value) = trunc(value / keyDivisor); the tests store key * 1000 + index with
 * keyDivisor 1000 to check stability.
 */
export class SortTracer {
  readonly values: number[];
  readonly aux: number[];
  readonly counts: number[];
  readonly sorted: Uint8Array;
  readonly messages: string[] = [];
  private readonly frames: Frame[] = [];
  private readonly keyDivisor: number;
  readonly maxKey: number;
  private result = 0;
  private pivotIndex = -1;
  private rangeLo = -1;
  private rangeHi = -1;
  private beginNext = false;

  constructor(input: readonly number[], keyDivisor = 1) {
    this.values = [...input];
    this.keyDivisor = Math.max(1, keyDivisor);
    let maxKey = 0;
    for (const v of this.values) maxKey = Math.max(maxKey, this.key(v));
    this.maxKey = maxKey;
    this.aux = new Array(this.values.length).fill(0);
    this.counts = new Array(countsSize(input, this.keyDivisor)).fill(0);
    this.sorted = new Uint8Array(this.values.length);
  }

  size(): number {
    return this.values.length;
  }
  at(i: number): number {
    return this.values[i];
  }
  auxAt(i: number): number {
    return this.aux[i];
  }
  countAt(i: number): number {
    return this.counts[i];
  }
  key(value: number): number {
    return Math.trunc(value / this.keyDivisor);
  }
  keyAt(i: number): number {
    return this.key(this.values[i]);
  }
  isSorted(i: number): boolean {
    return this.sorted[i] !== 0;
  }
  depth(): number {
    return this.frames.length;
  }
  pivotSet(): boolean {
    return this.pivotIndex !== -1;
  }
  rangeSet(): boolean {
    return this.rangeLo !== -1;
  }
  getPivot(): number {
    return this.pivotIndex;
  }

  less(): boolean {
    return this.result < 0;
  }
  greater(): boolean {
    return this.result > 0;
  }
  equal(): boolean {
    return this.result === 0;
  }
  lessOrEqual(): boolean {
    return this.result <= 0;
  }

  /** The next event starts a larger step (a pass, a merge, ...) */
  beginStep(): void {
    this.beginNext = true;
  }

  private emit(e: Event): Event {
    e.begins = this.beginNext;
    this.beginNext = false;
    return e;
  }

  private compareKeys(left: number, right: number, e: Event): Event {
    this.result = Math.sign(left - right);
    e.value = this.result;
    return this.emit(e);
  }

  compare(i: number, j: number, line: number): Event {
    return this.compareKeys(
      this.keyAt(i),
      this.keyAt(j),
      event({ type: EventType.Compare, line, a: i, b: j }),
    );
  }

  compareAux(i: number, j: number, line: number): Event {
    return this.compareKeys(
      this.key(this.aux[i]),
      this.key(this.aux[j]),
      event({ type: EventType.Compare, flags: Operand.AUX_A | Operand.AUX_B, line, a: i, b: j }),
    );
  }

  compareValue(i: number, value: number, line: number): Event {
    return this.compareKeys(
      this.keyAt(i),
      this.key(value),
      event({ type: EventType.Compare, flags: Operand.CONST_B, line, a: i, old: value }),
    );
  }

  swap(i: number, j: number, line: number): Event {
    const t = this.values[i];
    this.values[i] = this.values[j];
    this.values[j] = t;
    return this.emit(event({ type: EventType.Swap, line, a: i, b: j }));
  }

  set(i: number, value: number, line: number, auxSource = -1): Event {
    const old = this.values[i];
    this.values[i] = value;
    return this.emit(event({ type: EventType.Set, line, a: i, b: auxSource, value, old }));
  }

  setAux(i: number, value: number, line: number, source = -1): Event {
    const old = this.aux[i];
    this.aux[i] = value;
    return this.emit(event({ type: EventType.AuxSet, line, a: i, b: source, value, old }));
  }

  setCount(i: number, value: number, line: number, source = -1): Event {
    const old = this.counts[i];
    this.counts[i] = value;
    return this.emit(event({ type: EventType.CountSet, line, a: i, b: source, value, old }));
  }

  markSorted(i: number, line: number): Event {
    const old = this.sorted[i];
    this.sorted[i] = 1;
    return this.emit(event({ type: EventType.MarkSorted, line, a: i, old }));
  }

  pivot(i: number, line: number): Event {
    const old = this.pivotIndex;
    this.pivotIndex = i;
    return this.emit(event({ type: EventType.Pivot, line, a: i, old }));
  }

  range(lo: number, hi: number, line: number): Event {
    const e = event({
      type: EventType.Range,
      line,
      a: lo,
      b: hi,
      old: this.rangeLo,
      old2: this.rangeHi,
    });
    this.rangeLo = lo;
    this.rangeHi = hi;
    return this.emit(e);
  }

  message(text: string, line = -1): Event {
    this.messages.push(text);
    return this.emit(event({ type: EventType.Message, line, a: this.messages.length - 1 }));
  }

  call(kind: number, a: number, b = -1, c = -1, line = -1): Event {
    const frame: Frame = { kind, args: [a, b, c] };
    this.frames.push(frame);
    return this.emit(callEvent(frame, line));
  }

  ret(line = -1): Event {
    const frame = this.frames.pop()!;
    return this.emit(returnEvent(frame, line));
  }
}
