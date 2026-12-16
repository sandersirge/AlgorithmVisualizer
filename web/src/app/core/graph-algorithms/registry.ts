// The list of graph algorithms (src/core/graph_algorithms/registry.cpp)
import { allPairsAlgorithms } from './all-pairs';
import { GraphAlgorithm } from './common';
import { directedGraphAlgorithms } from './directed';
import { spanningTreeAlgorithms } from './spanning-trees';

/** All graph algorithms in the order the app lists them (as the desktop registry) */
export const GRAPH_ALGORITHMS: readonly GraphAlgorithm[] = [
  ...allPairsAlgorithms,
  ...spanningTreeAlgorithms,
  ...directedGraphAlgorithms,
];

export function findGraphAlgorithm(id: string): GraphAlgorithm | undefined {
  return GRAPH_ALGORITHMS.find((a) => a.id === id);
}
