// Sorts that insert one value at a time into an already sorted part
#include "common.hpp"

#include <string>
#include <vector>

namespace sorts {

Generator<Event> insertionRange(SortTracer& t, int lo, int hi, int lineCompare, int lineShift, int lineInsert,
                                bool stepEach) {
	for (int i = lo + 1; i <= hi; i++) {
		if (stepEach) {
			t.beginStep();
		}
		int key = t.at(i);
		co_yield t.pivot(i, lineCompare);
		int j = i - 1;
		while (j >= lo) {
			co_yield t.compareValue(j, key, lineCompare);
			if (!t.greater()) {
				break;
			}
			co_yield t.set(j + 1, t.at(j), lineShift);
			j--;
		}
		if (j + 1 != i) {
			co_yield t.set(j + 1, key, lineInsert);
		}
	}
	if (t.pivotIndex() != -1) {
		co_yield t.pivot(-1, lineInsert);
	}
}

namespace {

Generator<Event> insertionSort(SortTracer& t) {
	YIELD_FROM(insertionRange(t, 0, t.size() - 1, 3, 4, 6, true));
	YIELD_FROM(finish(t));
}

// Ciura's gaps, extended by a factor 2.25 for large arrays
std::vector<int> shellGaps(int n) {
	std::vector<int> gaps{1, 4, 10, 23, 57, 132, 301, 701};
	while (gaps.back() * 9 / 4 < n) {
		gaps.push_back(gaps.back() * 9 / 4);
	}
	std::erase_if(gaps, [n](int gap) { return gap >= n && gap != 1; });
	return {gaps.rbegin(), gaps.rend()};
}

Generator<Event> shellSort(SortTracer& t) {
	int n = t.size();
	for (int gap : shellGaps(n)) {
		t.beginStep();
		co_yield t.message("gap = " + std::to_string(gap), 0);
		for (int i = gap; i < n; i++) {
			int temp = t.at(i);
			co_yield t.pivot(i, 2);
			int j = i;
			while (j >= gap) {
				co_yield t.compareValue(j - gap, temp, 3);
				if (!t.greater()) {
					break;
				}
				co_yield t.set(j, t.at(j - gap), 4);
				j -= gap;
			}
			if (j != i) {
				co_yield t.set(j, temp, 5);
			}
		}
	}
	YIELD_FROM(finish(t));
}

// Insertion sort that finds the place with a binary search: O(n log n) comparisons, but still
// O(n^2) moves. Searching for the first larger value keeps it stable.
Generator<Event> binaryInsertionSort(SortTracer& t) {
	int n = t.size();
	for (int i = 1; i < n; i++) {
		t.beginStep();
		int key = t.at(i);
		co_yield t.pivot(i, 1);
		int lo = 0;
		int hi = i;
		while (lo < hi) {
			int mid = (lo + hi) / 2;
			co_yield t.range(lo, hi - 1, 2);
			co_yield t.compareValue(mid, key, 3);
			if (t.greater()) {
				hi = mid;
			} else {
				lo = mid + 1;
			}
		}
		for (int j = i - 1; j >= lo; j--) {
			co_yield t.set(j + 1, t.at(j), 5);
		}
		if (lo != i) {
			co_yield t.set(lo, key, 6);
		}
	}
	YIELD_FROM(finish(t));
}

} // namespace

std::vector<SortAlgorithm> insertionSorts() {
	return {
	    {
	        .id = "insertion",
	        .name = "Insertion sort",
	        .family = "Insertion",
	        .description = "Takes the values one by one and shifts each to the left until the value before "
	                       "it is not larger, like sorting playing cards in your hand. Very fast on nearly "
	                       "sorted data.",
	        .pseudocode = {"for i = 1 to n-1:", "  key = a[i]", "  j = i - 1",
	                       "  while j >= 0 and a[j] > key:", "    a[j+1] = a[j]", "    j = j - 1",
	                       "  a[j+1] = key"},
	        .complexity = {"O(n)", "O(n^2)", "O(n^2)", "O(1)"},
	        .stable = true,
	        .stepUnit = "insertion",
	        .run = insertionSort,
	    },
	    {
	        .id = "binary_insertion",
	        .name = "Binary insertion sort",
	        .family = "Insertion",
	        .description = "Insertion sort that finds each value's place with a binary search in the sorted "
	                       "part: only O(n log n) comparisons, but the values after the place still have to "
	                       "move one by one, so it stays O(n^2). Good when comparing is expensive.",
	        .pseudocode = {"for i = 1 to n-1:", "  key = a[i]", "  lo = 0; hi = i; while lo < hi:",
	                       "    mid = (lo + hi) / 2; if a[mid] > key: hi = mid; else lo = mid + 1",
	                       "  (lo is the first value larger than key)", "  shift a[lo..i-1] right by one",
	                       "  a[lo] = key"},
	        .complexity = {"O(n log n)", "O(n^2)", "O(n^2)", "O(1)"},
	        .stable = true,
	        .stepUnit = "insertion",
	        .run = binaryInsertionSort,
	    },
	    {
	        .id = "shell",
	        .name = "Shell sort",
	        .family = "Insertion",
	        .description =
	            "Insertion sort on elements a gap apart, with shrinking gaps (Ciura's sequence "
	            "701, 301, 132, 57, 23, 10, 4, 1). Large gaps move values far in few steps, so the "
	            "final gap-1 pass has little left to do.",
	        .pseudocode = {"for gap in 701, 301, 132, 57, 23, 10, 4, 1 (gap < n):", "  for i = gap to n-1:",
	                       "    temp = a[i]; j = i", "    while j >= gap and a[j-gap] > temp:",
	                       "      a[j] = a[j-gap]; j -= gap", "    a[j] = temp"},
	        .complexity = {"O(n log n)", "~O(n^1.3)", "O(n^1.5)", "O(1)"},
	        .maxSize = 2000,
	        .stepUnit = "gap",
	        .run = shellSort,
	    },
	};
}

} // namespace sorts
