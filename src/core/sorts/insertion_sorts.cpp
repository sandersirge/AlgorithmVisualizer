// Sorts that insert one value at a time into an already sorted part
#include "common.hpp"

namespace sorts {
namespace {

Generator<Event> insertionSort(SortTracer& t) {
	int n = t.size();
	for (int i = 1; i < n; i++) {
		co_yield t.range(0, i, 0);
		int key = t.at(i);
		co_yield t.pivot(i, 1);
		int j = i - 1;
		while (j >= 0) {
			co_yield t.compareValue(j, key, 3);
			if (!t.greater()) {
				break;
			}
			co_yield t.set(j + 1, t.at(j), 4);
			j--;
		}
		if (j + 1 != i) {
			co_yield t.set(j + 1, key, 6);
		}
	}
	for (const Event& event : finish(t)) {
		co_yield event;
	}
}

} // namespace

std::vector<SortAlgorithm> insertionSorts() {
	return {
	    {
	        .id = "insertion",
	        .name = "Insertion sort",
	        .description = "Takes the values one by one and shifts each to the left until the value before "
	                       "it is not larger, like sorting playing cards in your hand. Very fast on nearly "
	                       "sorted data.",
	        .pseudocode = {"for i = 1 to n-1:", "  key = a[i]", "  j = i - 1",
			               "  while j >= 0 and a[j] > key:", "    a[j+1] = a[j]", "    j = j - 1",
			               "  a[j+1] = key"},
	        .complexity = {"O(n)", "O(n^2)", "O(n^2)", "O(1)"},
	        .stable = true,
	        .run = insertionSort,
	    },
	};
}

} // namespace sorts
