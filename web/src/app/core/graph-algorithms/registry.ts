// The list of graph algorithms (src/core/graph_algorithms/registry.cpp)
import { allPairsAlgorithms } from './all-pairs';
import { colouringAlgorithms } from './colouring';
import { GraphAlgorithm } from './common';
import { connectivityAlgorithms } from './connectivity';
import { directedGraphAlgorithms } from './directed';
import { eulerAlgorithms } from './euler';
import { flowAlgorithms } from './flow';
import { spanningTreeAlgorithms } from './spanning-trees';
import { tspAlgorithms } from './tsp';

/** All graph algorithms in the order the app lists them (as the desktop registry) */
export const GRAPH_ALGORITHMS: readonly GraphAlgorithm[] = [
  ...allPairsAlgorithms,
  ...spanningTreeAlgorithms,
  ...directedGraphAlgorithms,
  ...connectivityAlgorithms,
  ...eulerAlgorithms,
  ...colouringAlgorithms,
  ...tspAlgorithms,
  // The desktop registry lists the flow family after all the others
  ...flowAlgorithms,
];

export function findGraphAlgorithm(id: string): GraphAlgorithm | undefined {
  return GRAPH_ALGORITHMS.find((a) => a.id === id);
}
