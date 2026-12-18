// The list of data structures (src/core/structures/registry.cpp)
import { DataStructure } from './common';
import { hashStructures } from './hashing';
import { heapStructures } from './heap';
import { searchTreeStructures } from './search-trees';
import { disjointSetStructures } from './union-find';

/** All data structures in the order the app lists them (as the desktop registry) */
export const DATA_STRUCTURES: readonly DataStructure[] = [
  ...heapStructures,
  ...searchTreeStructures,
  ...hashStructures,
  ...disjointSetStructures,
];

export function findDataStructure(id: string): DataStructure | undefined {
  return DATA_STRUCTURES.find((s) => s.id === id);
}
