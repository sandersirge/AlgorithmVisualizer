import { CallSignature } from '../call-stack';
import { Event } from '../event';
import { GraphTracer, NodeMark } from '../graph-state';
import { SearchProblem } from '../search-space';

export type Run = Generator<Event, void, undefined>;

/** What kind of path an algorithm guarantees */
export enum Optimality {
  Cost, // the cheapest path (weights count)
  Hops, // the path with the fewest steps (weights are ignored)
  None, // some path, not necessarily a short one
}

/** Everything the app shows about a path search algorithm, and the algorithm itself */
export interface PathAlgorithm {
  id: string;
  name: string;
  family: string;
  description: string;
  pseudocode: string[];
  time: string; // complexity, V = nodes, E = edges
  space: string;
  optimality: Optimality;
  usesHeuristic?: boolean;
  gridOnly?: boolean; // needs SearchProblem.grid (jump point search)
  ignoresWeights?: boolean; // treats every move as cost 1 step (BFS, JPS)
  negativeWeights?: boolean; // correct with negative edge weights (Bellman-Ford)
  /** Repairs its result when cell costs change during the run (SearchProblem.changes): LPA*, D* Lite */
  dynamic?: boolean;
  /**
   * Walks an agent along the path, replanning when its way gets blocked (D* Lite). The agent's cell
   * is node group 1, the cells it walked group 0.
   */
  walks?: boolean;
  /** What one coarse step is ("expansion", "round", ...); empty = no coarse steps */
  stepUnit?: string;
  /** The recursive functions whose calls the run pushes and pops; empty = no call stack panel */
  calls?: CallSignature[];
  run: (t: GraphTracer, p: SearchProblem) => Run;
}

/** Follows the parents from node back to the start: returns start .. node */
export function chainTo(t: GraphTracer, node: number): number[] {
  const chain: number[] = [];
  for (let v = node; v !== -1; v = t.parentOf(v)) {
    chain.push(v);
    if (chain.length > t.nodeCount()) break; // a cycle in the parents would be a bug; do not loop forever
  }
  return chain.reverse();
}

/** Marks the nodes as the path (in order) and stores them in the tracer */
export function* markPath(t: GraphTracer, nodes: number[], line: number): Run {
  t.beginStep();
  t.path = nodes;
  yield t.message(`Path found: ${nodes.length} nodes`, line);
  for (const node of nodes) yield t.mark(node, NodeMark.Path, line);
}

/** Ends a search that found nothing */
export function* noPath(t: GraphTracer, line: number): Run {
  t.beginStep();
  t.path = [];
  yield t.message('No path: the goal cannot be reached', line);
}

/**
 * A binary min-heap of number tuples ordered lexicographically, like std::priority_queue with
 * std::greater over pairs/tuples (so ties break the same way as in the desktop app)
 */
export class MinHeap {
  private readonly items: number[][] = [];

  get size(): number {
    return this.items.length;
  }
  get empty(): boolean {
    return this.items.length === 0;
  }
  top(): number[] {
    return this.items[0];
  }

  push(...item: number[]): void {
    const a = this.items;
    a.push(item);
    let i = a.length - 1;
    while (i > 0) {
      const parent = (i - 1) >> 1;
      if (!less(a[i], a[parent])) break;
      [a[i], a[parent]] = [a[parent], a[i]];
      i = parent;
    }
  }

  pop(): number[] {
    const a = this.items;
    const top = a[0];
    const last = a.pop()!;
    if (a.length > 0) {
      a[0] = last;
      let i = 0;
      for (;;) {
        const l = 2 * i + 1;
        const r = l + 1;
        let smallest = i;
        if (l < a.length && less(a[l], a[smallest])) smallest = l;
        if (r < a.length && less(a[r], a[smallest])) smallest = r;
        if (smallest === i) break;
        [a[i], a[smallest]] = [a[smallest], a[i]];
        i = smallest;
      }
    }
    return top;
  }
}

function less(a: number[], b: number[]): boolean {
  for (let k = 0; k < a.length; k++) {
    if (a[k] !== b[k]) return a[k] < b[k];
  }
  return false;
}
