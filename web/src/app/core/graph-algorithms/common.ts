// Types and helpers shared by the graph algorithm files (inc/core/graph_algorithms.hpp and
// src/core/graph_algorithms/common.hpp in the desktop app)
import { CallSignature } from '../call-stack';
import { Event } from '../event';
import { Graph } from '../graph';
import { GraphTracer } from '../graph-state';

export type Run = Generator<Event, void, undefined>;

/** What kind of graph an algorithm is meant for */
export enum GraphKind {
  Any,
  Undirected, // spanning trees: a directed graph's edges are treated as undirected
  Directed, // topological sort: refuses undirected graphs
}

export interface GraphComplexity {
  time: string;
  space: string;
}

export function complexity(time: string, space: string): GraphComplexity {
  return { time, space };
}

/**
 * Graph algorithms that are not single-pair path searches: all-pairs shortest paths, minimum
 * spanning trees, topological sort, strongly connected components
 */
export interface GraphAlgorithm {
  id: string;
  name: string;
  family: string;
  description: string;
  pseudocode: string[];
  complexity: GraphComplexity;
  kind?: GraphKind; // default Any
  negativeWeights?: boolean; // gives correct results with negative weights (default true)
  usesMatrix?: boolean; // fills the all-pairs distance matrix
  distanceName?: string; // what a node's distance shows (e.g. "order", "index"), absent = nothing
  labelName?: string; // what a node's label shows (e.g. "in", "low", "h"), absent = nothing
  /** What one coarse step is ("edge", "round", ...): the run marks where each starts (Event.begins). */
  stepUnit?: string;
  /** The recursive functions whose calls the run pushes and pops (Frame.kind indexes this list) */
  calls?: CallSignature[];
  run: (t: GraphTracer, g: Graph) => Run;
}

/** Union-find over the nodes that also keeps the members of each set, so a merge can recolour them */
export class Components {
  private readonly parent: number[];
  private readonly members: number[][];
  private count_: number;

  constructor(nodes: number) {
    this.parent = Array.from({ length: nodes }, (_, i) => i);
    this.members = Array.from({ length: nodes }, (_, i) => [i]);
    this.count_ = nodes;
  }

  find(node: number): number {
    while (this.parent[node] !== node) node = this.parent[node];
    return node;
  }

  /**
   * Merges the sets of a and b; returns the root that remains and puts the nodes that changed set
   * into `moved` (an out-parameter, as in the desktop app).
   */
  merge(a: number, b: number, moved: number[]): number {
    moved.length = 0;
    let ra = this.find(a);
    let rb = this.find(b);
    if (ra === rb) return ra;
    // The smaller set joins the larger one
    if (this.members[ra].length < this.members[rb].length) [ra, rb] = [rb, ra];
    moved.push(...this.members[rb]);
    this.members[rb] = [];
    this.members[ra].push(...moved);
    this.parent[rb] = ra;
    this.count_--;
    return ra;
  }

  count(): number {
    return this.count_;
  }
}

/**
 * A binary min-heap (std::priority_queue with std::greater in the desktop app). Entries are tuples
 * compared lexicographically, so equal keys pop in the same order as there.
 */
export class MinHeap {
  private readonly items: number[][] = [];

  get size(): number {
    return this.items.length;
  }

  empty(): boolean {
    return this.items.length === 0;
  }

  private static less(a: readonly number[], b: readonly number[]): boolean {
    for (let i = 0; i < a.length; i++) {
      if (a[i] !== b[i]) return a[i] < b[i];
    }
    return false;
  }

  push(...entry: number[]): void {
    const items = this.items;
    items.push(entry);
    let i = items.length - 1;
    while (i > 0) {
      const parent = (i - 1) >> 1;
      if (!MinHeap.less(items[i], items[parent])) break;
      [items[i], items[parent]] = [items[parent], items[i]];
      i = parent;
    }
  }

  /** Removes and returns the smallest entry */
  pop(): number[] {
    const items = this.items;
    const top = items[0];
    const last = items.pop()!;
    if (items.length > 0) {
      items[0] = last;
      let i = 0;
      for (;;) {
        const l = 2 * i + 1;
        const r = l + 1;
        let smallest = i;
        if (l < items.length && MinHeap.less(items[l], items[smallest])) smallest = l;
        if (r < items.length && MinHeap.less(items[r], items[smallest])) smallest = r;
        if (smallest === i) break;
        [items[i], items[smallest]] = [items[smallest], items[i]];
        i = smallest;
      }
    }
    return top;
  }
}
