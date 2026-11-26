// Sorts that compare and swap pairs: neighbours, or elements a gap apart
#include "common.hpp"

#include <algorithm>

namespace sorts {
namespace {

Generator<Event> bubbleSort(SortTracer& t) {
	int n = t.size();
	for (int i = 0; i < n - 1; i++) {
		t.beginStep();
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
	YIELD_FROM(finish(t, 6));
}

Generator<Event> cocktailSort(SortTracer& t) {
	int lo = 0;
	int hi = t.size() - 1;
	while (lo < hi) {
		bool swapped = false;
		t.beginStep();
		co_yield t.range(lo, hi, 1);
		for (int j = lo; j < hi; j++) {
			co_yield t.compare(j, j + 1, 3);
			if (t.greater()) {
				co_yield t.swap(j, j + 1, 3);
				swapped = true;
			}
		}
		co_yield t.markSorted(hi, 4);
		hi--;
		if (!swapped) {
			break;
		}
		swapped = false;
		t.beginStep();
		for (int j = hi - 1; j >= lo; j--) {
			co_yield t.compare(j, j + 1, 6);
			if (t.greater()) {
				co_yield t.swap(j, j + 1, 6);
				swapped = true;
			}
		}
		co_yield t.markSorted(lo, 7);
		lo++;
		if (!swapped) {
			break;
		}
	}
	YIELD_FROM(finish(t, 8));
}

Generator<Event> oddEvenSort(SortTracer& t) {
	int n = t.size();
	bool sorted = false;
	while (!sorted) {
		sorted = true;
		for (int start : {1, 0}) {
			t.beginStep();
			int line = start == 1 ? 3 : 4;
			for (int i = start; i + 1 < n; i += 2) {
				co_yield t.compare(i, i + 1, line);
				if (t.greater()) {
					co_yield t.swap(i, i + 1, line);
					sorted = false;
				}
			}
		}
	}
	YIELD_FROM(finish(t));
}

Generator<Event> gnomeSort(SortTracer& t) {
	int i = 0;
	while (i < t.size()) {
		co_yield t.pivot(i, 1);
		if (i == 0) {
			i++;
			continue;
		}
		co_yield t.compare(i - 1, i, 2);
		if (t.lessOrEqual()) {
			i++;
		} else {
			co_yield t.swap(i, i - 1, 3);
			i--;
		}
	}
	YIELD_FROM(finish(t));
}

Generator<Event> combSort(SortTracer& t) {
	int n = t.size();
	int gap = n;
	bool swapped = true;
	while (gap > 1 || swapped) {
		gap = std::max(1, gap * 10 / 13);
		swapped = false;
		t.beginStep();
		for (int i = 0; i + gap < n; i++) {
			co_yield t.compare(i, i + gap, 5);
			if (t.greater()) {
				co_yield t.swap(i, i + gap, 5);
				swapped = true;
			}
		}
	}
	YIELD_FROM(finish(t));
}

} // namespace

std::vector<SortAlgorithm> exchangeSorts() {
	return {
	    {
	        .id = "bubble",
	        .name = "Bubble sort",
	        .family = "Exchange",
	        .description = "Walks through the array again and again, swapping neighbours that are in the "
	                       "wrong order. After pass i the i largest values are in place. Stops early when a "
	                       "pass makes no swaps.",
	        .pseudocode = {"for i = 0 to n-2:", "  swapped = false", "  for j = 0 to n-2-i:",
	                       "    if a[j] > a[j+1]:", "      swap a[j], a[j+1]; swapped = true",
	                       "  a[n-1-i] is in place", "  if not swapped: stop"},
	        .complexity = {"O(n)", "O(n^2)", "O(n^2)", "O(1)"},
	        .stable = true,
	        .stepUnit = "pass",
	        .run = bubbleSort,
	    },
	    {
	        .id = "cocktail",
	        .name = "Cocktail shaker sort",
	        .family = "Exchange",
	        .description = "Bubble sort in both directions: a forward pass carries the largest value to the "
	                       "right end, a backward pass carries the smallest to the left end. Small values "
	                       "near the end (\"turtles\") move quickly.",
	        .pseudocode = {"lo = 0; hi = n-1", "while lo < hi:", "  for j = lo to hi-1:",
	                       "    if a[j] > a[j+1]: swap", "  a[hi] is in place; hi--",
	                       "  for j = hi-1 down to lo:", "    if a[j] > a[j+1]: swap",
	                       "  a[lo] is in place; lo++", "  stop when a pass made no swaps"},
	        .complexity = {"O(n)", "O(n^2)", "O(n^2)", "O(1)"},
	        .stable = true,
	        .stepUnit = "sweep",
	        .run = cocktailSort,
	    },
	    {
	        .id = "odd_even",
	        .name = "Odd-even sort",
	        .family = "Exchange",
	        .description = "Alternates between comparing pairs (1,2), (3,4), ... and pairs (0,1), (2,3), ... "
	                       "The pairs of one phase are independent, so on parallel hardware each phase takes "
	                       "one step.",
	        .pseudocode = {"sorted = false", "while not sorted:", "  sorted = true",
	                       "  for odd i: if a[i] > a[i+1]: swap; sorted = false",
	                       "  for even i: if a[i] > a[i+1]: swap; sorted = false"},
	        .complexity = {"O(n)", "O(n^2)", "O(n^2)", "O(1)"},
	        .stable = true,
	        .stepUnit = "phase",
	        .run = oddEvenSort,
	    },
	    {
	        .id = "gnome",
	        .name = "Gnome sort",
	        .family = "Exchange",
	        .description =
	            "A garden gnome sorting flower pots: if the pot before it is larger, swap them and "
	            "step back; otherwise step forward. Like insertion sort done with swaps only.",
	        .pseudocode = {"i = 0", "while i < n:", "  if i == 0 or a[i-1] <= a[i]: i++",
	                       "  else: swap a[i], a[i-1]; i--"},
	        .complexity = {"O(n)", "O(n^2)", "O(n^2)", "O(1)"},
	        .stable = true,
	        .run = gnomeSort,
	    },
	    {
	        .id = "comb",
	        .name = "Comb sort",
	        .family = "Exchange",
	        .description =
	            "Bubble sort with a gap: compares elements gap apart and shrinks the gap by 1.3 each "
	            "pass, which moves small values from the end forward early. Finishes with gap 1 "
	            "passes until no swaps happen.",
	        .pseudocode = {"gap = n; swapped = true",
	                       "while gap > 1 or swapped:", "  gap = max(1, gap / 1.3)", "  swapped = false",
	                       "  for i = 0 to n-1-gap:", "    if a[i] > a[i+gap]: swap; swapped = true"},
	        .complexity = {"O(n log n)", "O(n^2 / 2^p)", "O(n^2)", "O(1)"},
	        .maxSize = 1000,
	        .stepUnit = "pass",
	        .run = combSort,
	    },
	};
}

} // namespace sorts
