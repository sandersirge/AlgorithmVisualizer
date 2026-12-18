// Types shared by the data structure files (inc/core/structures.hpp in the desktop app)
import { Event } from '../event';
import { StructOpKind, StructureTracer } from '../structure-state';

export type Run = Generator<Event, void, undefined>;

export enum StructureKind {
  Heap,
  SearchTree,
  Avl,
  RedBlack,
  HashChaining,
  HashProbing,
  UnionFind,
}

/** One operation of a run. Build takes keys; Union takes a and b; Create takes a (union-find: sets) */
export interface Operation {
  kind: StructOpKind;
  a: number;
  b: number;
  keys: number[];
}

export function operation(kind: StructOpKind, a = 0, b = -1, keys: number[] = []): Operation {
  return { kind, a, b, keys };
}

export interface DataStructure {
  id: string;
  name: string;
  family: string;
  description: string;
  /** All operations' pseudocode in one list, each starting with its signature line */
  pseudocode: string[];
  time: string;
  space: string;
  kind: StructureKind;
  /** What the user can type, e.g. "insert, delete, find" */
  operations: string;
  run: (t: StructureTracer, operations: readonly Operation[]) => Run;
}

export const MAX_KEY = 999; // typed keys
export const MAX_RANDOM_KEY = 99; // random keys: two digits fit in a node
export const MAX_ELEMENTS = 32; // union-find: elements 0..31
export const MIN_SIZE = 2; // the size setting: keys inserted / union-find elements
export const MAX_SIZE = 24;
export const MAX_OPERATIONS = 200; // typed operations beyond this are dropped
export const CHAINING_BUCKETS = 5; // the hash tables' first sizes
export const PROBING_SLOTS = 7;
