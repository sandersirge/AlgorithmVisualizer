import { CallSignature } from '../call-stack';
import { Event } from '../event';
import { SortTracer } from '../sort-state';

export type Run = Generator<Event, void, undefined>;

export interface Complexity {
  best: string;
  average: string;
  worst: string;
  space: string;
}

export function complexity(
  best: string,
  average: string,
  worst: string,
  space: string,
): Complexity {
  return { best, average, worst, space };
}

/** Everything the app shows about a sorting algorithm, and the algorithm itself */
export interface SortAlgorithm {
  id: string;
  name: string;
  family: string;
  description: string;
  pseudocode: string[];
  complexity: Complexity;
  stable?: boolean;
  inPlace?: boolean; // default true
  usesAux?: boolean;
  usesCounts?: boolean;
  /**
   * Writes back numbers it worked out instead of moving the values (bead sort): anything stored
   * beside the key (as the tests' key * 1000 + index) is lost, so such a sort is only run on plain keys
   */
  rebuildsValues?: boolean;
  maxSize?: number; // default 300
  stepUnit?: string;
  calls?: CallSignature[];
  run: (t: SortTracer) => Run;
}

/** Marks every index not yet marked as sorted and clears the range and pivot markers */
export function* finish(t: SortTracer, line = -1): Run {
  // The tracer keeps no public pivot/range getters; clear them unconditionally only when set
  if (t.pivotSet()) yield t.pivot(-1, line);
  if (t.rangeSet()) yield t.range(-1, -1, line);
  for (let i = 0; i < t.size(); i++) {
    if (!t.isSorted(i)) yield t.markSorted(i, line);
  }
}

export const div = (a: number, b: number): number => Math.trunc(a / b);
