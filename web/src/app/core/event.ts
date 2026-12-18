// One step of an algorithm, as in the desktop app (inc/core/event.hpp). Algorithms are generator
// functions that yield events; the player applies them to a visual state one by one and can undo
// them again, so every event that changes the state also stores what it overwrote ("old").

export enum EventType {
  // Sorting
  Compare, // a and b were compared (see Operand flags); value = sign of a - b (-1, 0, 1)
  Swap, // values[a] <-> values[b]
  Set, // values[a] = value (old = previous value; b = aux index it came from, or -1)
  AuxSet, // aux[a] = value (old = previous value; b = values index it came from, or -1)
  CountSet, // counts[a] = value (old = previous; b = element read or -1)
  MarkSorted, // a is in its final place (old = previous mark)
  Pivot, // the pivot is now index a (-1 = none; old = previous pivot)
  Range, // the algorithm works on [a, b] (-1 = whole array; old / old2 = previous range)
  // Graphs and grids
  Reach, // node a reached from parent b with distance value; flags = old mark | new mark << 4,
  // old = previous distance, c = previous parent
  Mark, // node a gets mark value (NodeMark); old = previous mark
  EdgeMark, // edge a gets mark value (EdgeMark); old = previous mark
  MatrixSet, // matrix [a][b] = value, next hop [a][b] = c; old = previous value, flags = previous next + 1
  NodeLabel, // node a shows the number value; old = previous
  NodeGroup, // node a belongs to group value; old = previous group
  // Any algorithm
  Call, // a recursive call starts: push frame {kind = value, args = a, b, c}
  Return, // the top frame returns: pop it (the event repeats the frame, for undo)
  Message, // a = index into the tracer's message list
  // Graphs, appended later
  EdgeLabel, // edge a shows the number value (the flow through it); old = previous
  // Maze generation, appended later
  CellWeight, // grid cell a gets weight value (0 = wall); old = previous weight (see mazes.ts)
  // Data structures, appended later (see structure-state.ts)
  StructOp, // an operation starts: a = StructOpKind, value = key (or count), b = second argument
  StructNew, // node a (always the next id) is created with key value, height 1, red
  StructFree, // node a is removed (nothing links to it any more); value = its key
  StructKey, // node a's key = value; old = previous
  StructLink, // node a's link b (StructLinkKind) = c; a = -1: the root; old = previous
  StructInfo, // node a's label b (0 height, 1 colour) = value; old = previous
  StructCell, // cell a of array b = value; old = previous; c = source cell or -1; flags = swap half
  StructResize, // array a has value cells now (new cells = c); old = previous size
  StructCompare, // key value compared with node a (b = -1) or cell a of array b; old = sign; c = old mark
  StructMark, // node a (b = -1) or cell a of array b gets mark value (StructMark); old = previous
}

/** Flags for Compare: which array each side refers to (sorting) */
export const Operand = {
  AUX_A: 1, // a is an index into aux, not values
  AUX_B: 2, // b is an index into aux
  CONST_B: 4, // b is not an index: the compared value is in "old"
} as const;

export interface Event {
  type: EventType;
  flags: number;
  /** The first event of a larger step (a pass, a merge, a node expansion) */
  begins: boolean;
  /** Pseudocode line to highlight (0-based), -1 = none */
  line: number;
  a: number;
  b: number;
  c: number;
  value: number;
  old: number;
  /** A second old value (Range: the previous hi) */
  old2: number;
}

export function event(fields: Partial<Event> & { type: EventType }): Event {
  return {
    flags: 0,
    begins: false,
    line: -1,
    a: -1,
    b: -1,
    c: -1,
    value: 0,
    old: 0,
    old2: 0,
    ...fields,
  };
}

/**
 * The recorded events of a run, kept in typed arrays (a run can have a million steps; one object per
 * step would take several times the memory).
 */
export class EventLog {
  private capacity = 1024;
  private count = 0;
  private ints = new Int32Array(this.capacity * 6); // type, flags | begins << 8, line, a, b, c
  private numbers = new Float64Array(this.capacity * 3); // value, old, old2

  get length(): number {
    return this.count;
  }

  push(e: Event): void {
    if (this.count === this.capacity) {
      this.capacity *= 2;
      const ints = new Int32Array(this.capacity * 6);
      ints.set(this.ints);
      this.ints = ints;
      const numbers = new Float64Array(this.capacity * 3);
      numbers.set(this.numbers);
      this.numbers = numbers;
    }
    const i = this.count * 6;
    this.ints[i] = e.type;
    this.ints[i + 1] = e.flags | (e.begins ? 256 : 0);
    this.ints[i + 2] = e.line;
    this.ints[i + 3] = e.a;
    this.ints[i + 4] = e.b;
    this.ints[i + 5] = e.c;
    const k = this.count * 3;
    this.numbers[k] = e.value;
    this.numbers[k + 1] = e.old;
    this.numbers[k + 2] = e.old2;
    this.count++;
  }

  at(index: number): Event {
    const i = index * 6;
    const k = index * 3;
    return {
      type: this.ints[i] as EventType,
      flags: this.ints[i + 1] & 255,
      begins: (this.ints[i + 1] & 256) !== 0,
      line: this.ints[i + 2],
      a: this.ints[i + 3],
      b: this.ints[i + 4],
      c: this.ints[i + 5],
      value: this.numbers[k],
      old: this.numbers[k + 1],
      old2: this.numbers[k + 2],
    };
  }

  begins(index: number): boolean {
    return (this.ints[index * 6 + 1] & 256) !== 0;
  }

  line(index: number): number {
    return this.ints[index * 6 + 2];
  }

  type(index: number): EventType {
    return this.ints[index * 6] as EventType;
  }

  clear(): void {
    this.count = 0;
  }
}
