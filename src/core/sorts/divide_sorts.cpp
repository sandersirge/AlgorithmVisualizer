// Divide and conquer sorts
#include "common.hpp"

#include <utility>
#include <vector>

namespace sorts {
namespace {

// Recursion depth is log2(n), so forwarding events through the nested generators is cheap
Generator<Event> mergeSortRange(SortTracer& t, int lo, int hi) {
	if (hi - lo < 1) {
		co_return;
	}
	int mid = (lo + hi) / 2;
	for (const Event& event : mergeSortRange(t, lo, mid)) {
		co_yield event;
	}
	for (const Event& event : mergeSortRange(t, mid + 1, hi)) {
		co_yield event;
	}
	co_yield t.range(lo, hi, 4);
	for (int k = lo; k <= hi; k++) {
		co_yield t.setAux(k, t.at(k), 4);
	}
	int i = lo;
	int j = mid + 1;
	for (int k = lo; k <= hi; k++) {
		if (i > mid) {
			co_yield t.set(k, t.auxAt(j++), 7);
		} else if (j > hi) {
			co_yield t.set(k, t.auxAt(i++), 8);
		} else {
			co_yield t.compareAux(j, i, 9);
			if (t.less()) {
				co_yield t.set(k, t.auxAt(j++), 9);
			} else {
				co_yield t.set(k, t.auxAt(i++), 10);
			}
		}
	}
}

Generator<Event> mergeSort(SortTracer& t) {
	for (const Event& event : mergeSortRange(t, 0, t.size() - 1)) {
		co_yield event;
	}
	for (const Event& event : finish(t)) {
		co_yield event;
	}
}

// Recursion on sorted input would be n levels deep, so the ranges wait on an explicit stack
Generator<Event> quickSort(SortTracer& t) {
	std::vector<std::pair<int, int>> stack{{0, t.size() - 1}};
	while (!stack.empty()) {
		auto [lo, hi] = stack.back();
		stack.pop_back();
		if (lo >= hi) {
			if (lo == hi) {
				co_yield t.markSorted(lo, 1);
			}
			continue;
		}
		co_yield t.range(lo, hi, 0);
		co_yield t.pivot(hi, 2);
		int i = lo;
		for (int j = lo; j < hi; j++) {
			co_yield t.compare(j, hi, 5);
			if (t.less()) {
				if (i != j) {
					co_yield t.swap(i, j, 6);
				}
				i++;
			}
		}
		if (i != hi) {
			co_yield t.swap(i, hi, 7);
		}
		co_yield t.markSorted(i, 7);
		// The left part is sorted first, so it goes on the stack last
		stack.emplace_back(i + 1, hi);
		stack.emplace_back(lo, i - 1);
	}
	for (const Event& event : finish(t)) {
		co_yield event;
	}
}

} // namespace

std::vector<SortAlgorithm> divideSorts() {
	return {
	    {
	        .id = "merge",
	        .name = "Merge sort",
	        .description = "Splits the array in halves, sorts each half and merges the two sorted halves "
	                       "through a helper array (shown below the bars). Always O(n log n), but needs "
	                       "O(n) extra memory.",
	        .pseudocode = {"mergeSort(lo, hi):", "  if hi - lo < 1: return", "  mid = (lo + hi) / 2",
			               "  mergeSort(lo, mid); mergeSort(mid+1, hi)", "  copy a[lo..hi] to aux",
			               "  i = lo; j = mid + 1", "  for k = lo to hi:", "    if i > mid: a[k] = aux[j++]",
			               "    elif j > hi: a[k] = aux[i++]", "    elif aux[j] < aux[i]: a[k] = aux[j++]",
			               "    else: a[k] = aux[i++]"},
	        .complexity = {"O(n log n)", "O(n log n)", "O(n log n)", "O(n)"},
	        .stable = true,
	        .inPlace = false,
	        .usesAux = true,
	        .maxSize = 2000,
	        .run = mergeSort,
	    },
	    {
	        .id = "quick",
	        .name = "Quick sort (Lomuto)",
	        .description = "Picks the last value as pivot, moves everything smaller to the left of it "
	                       "(Lomuto partition) and sorts both sides. Fast on average; already sorted input "
	                       "or many equal values make it quadratic.",
	        .pseudocode = {"quickSort(lo, hi):", "  if lo >= hi: return", "  pivot = a[hi]", "  i = lo",
			               "  for j = lo to hi-1:", "    if a[j] < pivot:", "      swap a[i], a[j]; i++",
			               "  swap a[i], a[hi]  (pivot in place)",
			               "  quickSort(lo, i-1); quickSort(i+1, hi)"},
	        .complexity = {"O(n log n)", "O(n log n)", "O(n^2)", "O(log n)"},
	        .stable = false,
	        .maxSize = 1000,
	        .run = quickSort,
	    },
	};
}

} // namespace sorts
