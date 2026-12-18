#pragma once

// Helpers shared by the data structure files (not part of the public headers)
#include "core/structures.hpp"

#include <vector>

namespace structures {

// The families, one per source file, in registry order
std::vector<DataStructure> heapStructures();        // heap.cpp: binary min-heap
std::vector<DataStructure> searchTreeStructures();  // search_trees.cpp: BST, AVL, red-black
std::vector<DataStructure> hashStructures();        // hashing.cpp: chaining, linear probing
std::vector<DataStructure> disjointSetStructures(); // union_find.cpp: union by rank, path compression

} // namespace structures
