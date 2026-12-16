// Sorts that are famous for being slow
#include "common.hpp"

#include "core/random.hpp"

#include <string>
#include <vector>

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

// Sleep sort, simulated: every value is a thread that sleeps for `value` ticks and then appends
// itself to the output (aux). The simulated scheduler checks every sleeping thread at every tick.
// Threads that wake at the same tick leave in index order, so here it is even stable.
Generator<Event> sleepSort(SortTracer& t) {
	int n = t.size();
	std::vector<char> awake(static_cast<size_t>(n), 0);
	int out = 0;
	co_yield t.message(std::to_string(n) + " threads sleep", 0);
	for (int tick = 0; out < n; tick++) {
		t.beginStep();
		co_yield t.message("tick " + std::to_string(tick), 1);
		for (int i = 0; i < n; i++) {
			if (awake[static_cast<size_t>(i)] != 0) {
				continue;
			}
			// The timer in the array's units (the tests store key * divisor + index)
			co_yield t.compareValue(i, tick * t.keyDivisor(), 2);
			if (t.equal()) {
				awake[static_cast<size_t>(i)] = 1;
				co_yield t.setAux(out, t.at(i), 3, i);
				out++;
			}
		}
	}
	t.beginStep();
	for (int i = 0; i < n; i++) {
		co_yield t.set(i, t.auxAt(i), 4, i);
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
	    {
	        .id = "sleep",
	        .name = "Sleep sort",
	        .family = "Slow on purpose",
	        .description =
	            "A joke: start one thread per value that sleeps for that many ticks and then writes its "
	            "value out, so small values come first. Simulated here tick by tick. It looks O(n), but it "
	            "takes max-value ticks however few values there are, and the real sorting is done by the "
	            "operating system's timer queue. k = the largest value.",
	        .pseudocode = {"for each a[i]: start a thread: sleep(a[i]); aux[out++] = a[i]",
	                       "for tick = 0, 1, 2, ... until every thread is awake:",
	                       "  for each sleeping thread i: is its time a[i] == tick?",
	                       "    wake up: aux[out++] = a[i]", "copy aux back to a"},
	        .complexity = {"O(n k)", "O(n k)", "O(n k)", "O(n)"},
	        .stable = true,
	        .inPlace = false,
	        .usesAux = true,
	        .maxSize = 64,
	        .stepUnit = "tick",
	        .run = sleepSort,
	    },
	};
}

} // namespace sorts
