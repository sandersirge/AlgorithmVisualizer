// Sorts that only compare and swap neighbours (or elements a gap apart)
#include "common.hpp"

namespace sorts {
namespace {

Generator<Event> bubbleSort(SortTracer& t) {
	int n = t.size();
	for (int i = 0; i < n - 1; i++) {
		co_yield t.range(0, n - 1 - i, 0);
		bool swapped = false;
		for (int j = 0; j < n - 1 - i; j++) {
			co_yield t.compare(j, j + 1, 3);
			if (t.greater()) {
				co_yield t.swap(j, j + 1, 4);
				swapped = true;
			}
		}
		co_yield t.markSorted(n - 1 - i, 5);
		if (!swapped) {
			break;
		}
	}
	for (const Event& event : finish(t, 6)) {
		co_yield event;
	}
}

} // namespace

std::vector<SortAlgorithm> exchangeSorts() {
	return {
	    {
	        .id = "bubble",
	        .name = "Bubble sort",
	        .description = "Walks through the array again and again, swapping neighbours that are in the "
	                       "wrong order. After pass i the i largest values are in place. Stops early when a "
	                       "pass makes no swaps.",
	        .pseudocode = {"for i = 0 to n-2:", "  swapped = false", "  for j = 0 to n-2-i:",
			               "    if a[j] > a[j+1]:", "      swap a[j], a[j+1]; swapped = true",
			               "  a[n-1-i] is in place", "  if not swapped: stop"},
	        .complexity = {"O(n)", "O(n^2)", "O(n^2)", "O(1)"},
	        .stable = true,
	        .run = bubbleSort,
	    },
	};
}

} // namespace sorts
