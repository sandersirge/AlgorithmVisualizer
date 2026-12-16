#pragma once

// Helpers shared by the sorting algorithm files (not part of the public headers)
#include "core/sorts.hpp"

namespace sorts {

// Marks every index not yet marked as sorted and clears the range and pivot markers
Generator<Event> finish(SortTracer& t, int line = -1);

// Each file defines the algorithms of one family and returns their descriptions
std::vector<SortAlgorithm> exchangeSorts();     // bubble, cocktail, odd-even, gnome, comb
std::vector<SortAlgorithm> selectionSorts();    // selection, cycle, pancake, heap
std::vector<SortAlgorithm> insertionSorts();    // insertion, shell
std::vector<SortAlgorithm> divideSorts();       // merge, Tim, in-place merge, quicks, intro, pdq, bitonic
std::vector<SortAlgorithm> distributionSorts(); // counting, radix LSD, radix MSD, bucket, bead
std::vector<SortAlgorithm> noveltySorts();      // stooge, bogo, sleep

// Shared pieces
// Sorts [lo, hi] by inserting each value into the sorted part on its left (stable)
// stepEach: every inserted value starts a coarse step (Event::begins)
Generator<Event> insertionRange(SortTracer& t, int lo, int hi, int lineCompare, int lineShift, int lineInsert,
                                bool stepEach = false);
// Merges the sorted runs [lo, mid] and [mid+1, hi] through aux (stable)
Generator<Event> mergeRuns(SortTracer& t, int lo, int mid, int hi, int lineCopy, int lineMerge);
} // namespace sorts
