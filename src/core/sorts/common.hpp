#pragma once

// Helpers shared by the sorting algorithm files (not part of the public headers)
#include "core/sorts.hpp"

namespace sorts {

// Marks every index not yet marked as sorted and clears the range and pivot markers
Generator<Event> finish(SortTracer& t, int line = -1);

// Each file defines the algorithms of one family and returns their descriptions
std::vector<SortAlgorithm> exchangeSorts();  // bubble, cocktail, odd-even, gnome, comb
std::vector<SortAlgorithm> insertionSorts(); // insertion, shell, Tim
std::vector<SortAlgorithm> divideSorts();    // merge, quick, 3-way quick
} // namespace sorts
