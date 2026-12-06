// Sorts that are famous for being slow
#include "common.hpp"

#include "core/random.hpp"

#include <string>

namespace sorts {
namespace {

// Recursion depth is about log1.5(n), which is small for n <= 64. callLine = the caller's line,
// highlighted again when the call returns.
Generator<Event> stoogeRange(SortTracer& t, int lo, int hi, int callLine) {
	co_yield t.call(0, lo, hi, -1, 0);
	co_yield t.compare(lo, hi, 1);
	if (t.greater()) {
		co_yield t.swap(lo, hi, 1);
	}
	if (hi - lo + 1 > 2) {
		int third = (hi - lo + 1) / 3;
		co_yield t.range(lo, hi - third, 4);
		YIELD_FROM(stoogeRange(t, lo, hi - third, 4));
		co_yield t.range(lo + third, hi, 5);
		YIELD_FROM(stoogeRange(t, lo + third, hi, 5));
		co_yield t.range(lo, hi - third, 6);
		YIELD_FROM(stoogeRange(t, lo, hi - third, 6));
	}
	co_yield t.ret(callLine);
}

Generator<Event> stoogeSort(SortTracer& t) {
	if (t.size() > 1) {
		YIELD_FROM(stoogeRange(t, 0, t.size() - 1, 0));
	}
	YIELD_FROM(finish(t));
}

Generator<Event> bogoSort(SortTracer& t) {
	int n = t.size();
	Rng rng(0xB0605EEDULL + static_cast<unsigned>(n)); // the same shuffles every run
	for (long long shuffles = 0;; shuffles++) {
		t.beginStep();
		bool sorted = true;
		for (int i = 0; i + 1 < n; i++) {
			co_yield t.compare(i, i + 1, 0);
			if (t.greater()) {
				sorted = false;
				break;
			}
		}
		if (sorted) {
			co_yield t.message("sorted after " + std::to_string(shuffles) + " shuffles", 0);
			break;
		}
		for (int i = n - 1; i > 0; i--) {
			int j = rng.uniform(0, i);
			if (j != i) {
				co_yield t.swap(i, j, 1);
			}
		}
	}
	YIELD_FROM(finish(t));
}

} // namespace

std::vector<SortAlgorithm> noveltySorts() {
	return {
	    {
	        .id = "stooge",
	        .name = "Stooge sort",
	        .family = "Slow on purpose",
	        .description = "Sorts the first two thirds, then the last two thirds, then the first two thirds "
	                       "again. Correct, but each call makes three calls on 2/3 of the data: "
	                       "O(n^(log 3 / log 1.5)) = O(n^2.71).",
	        .pseudocode = {"stooge(lo, hi):", "  if a[lo] > a[hi]: swap a[lo], a[hi]",
	                       "  if hi - lo + 1 > 2:", "    t = (hi - lo + 1) / 3", "    stooge(lo, hi - t)",
	                       "    stooge(lo + t, hi)", "    stooge(lo, hi - t)"},
	        .complexity = {"O(n^2.71)", "O(n^2.71)", "O(n^2.71)", "O(log n)"},
	        .maxSize = 64,
	        .calls = {{"stooge", {"lo", "hi"}}},
	        .run = stoogeSort,
	    },
	    {
	        .id = "bogo",
	        .name = "Bogo sort",
	        .family = "Slow on purpose",
	        .description = "Shuffles the array at random until it happens to be sorted. On average n! "
	                       "shuffles; with no upper bound in the worst case. Limited to 7 values.",
	        .pseudocode = {"while a is not sorted:", "  shuffle a"},
	        .complexity = {"O(n)", "O(n * n!)", "unbounded", "O(1)"},
	        .maxSize = 7,
	        .stepUnit = "attempt",
	        .run = bogoSort,
	    },
	};
}

} // namespace sorts
