// Every registered sorting algorithm: correct result, stability, and that its recorded steps
// replay (and undo) to the same states the algorithm went through.
#include "call_check.hpp"
#include "check.hpp"
#include "core/random.hpp"
#include "core/sort_state.hpp"
#include "core/sorts.hpp"

#include <algorithm>
#include <format>
#include <vector>

using test::check;

namespace {

// Values are key * TAG + original index, compared by key only: a stable sort must then produce
// exactly the fully sorted vector.
constexpr int TAG = 1000;

void testRun(const SortAlgorithm& algorithm, int size, Distribution distribution, std::uint64_t seed) {
	std::vector<int> keys = makeData(size, distribution, seed);
	std::vector<int> input(keys.size());
	for (size_t i = 0; i < keys.size(); i++) {
		input[i] = keys[i] * TAG + static_cast<int>(i);
	}
	std::string name =
	    std::format("{} n={} {} seed={}", algorithm.id, size, distributionName(distribution), seed);

	SortTracer tracer(input, TAG);
	std::vector<Event> events;
	for (const Event& event : algorithm.run(tracer)) {
		events.push_back(event);
		if (events.size() > 5'000'000) {
			check(false, name + ": too many steps");
			return;
		}
	}

	// Result: keys in order, same values as the input
	std::vector<int> result = tracer.values();
	std::vector<int> sortedInput = input;
	std::ranges::sort(sortedInput);
	std::vector<int> resultSorted = result;
	std::ranges::sort(resultSorted);
	check(resultSorted == sortedInput, name + ": result is a permutation of the input");
	check(std::ranges::is_sorted(result, {}, [](int v) { return v / TAG; }), name + ": keys are sorted");
	if (algorithm.stable) {
		check(result == sortedInput, name + ": stable (equal keys keep their order)");
	}

	// Replaying the events on the input gives the algorithm's result, everything marked sorted
	SortState start = SortState::initial(input, TAG);
	SortState state = start;
	long long comparisons = 0;
	for (const Event& event : events) {
		apply(state, event);
		comparisons += event.type == EventType::Compare;
		check(event.line < static_cast<int>(algorithm.pseudocode.size()), name + ": line in pseudocode");
	}
	check(state.values == result, name + ": replay gives the result");
	check(state.aux == tracer.aux() && state.counts == tracer.counts(),
	      name + ": replay gives the helper arrays");
	check(std::ranges::all_of(state.sorted, [](auto mark) { return mark == 1; }),
	      name + ": all marked sorted");
	check(state.pivot == -1 && state.rangeLo == -1 && state.rangeHi == -1, name + ": markers cleared at end");
	check(state.comparisons == comparisons, name + ": comparison counter");

	// Call stack: balanced, empty at the end, as deep as the recursion can be
	test::CallStats calls = test::checkCalls(events, algorithm.calls, name);
	check(calls.openAtEnd == 0 && state.frames.empty(), name + ": every call returns");
	check(state.calls == calls.calls, name + ": call counter");
	if (algorithm.id == "merge") {
		// One call per range of two or more values: n - 1, at most ceil(log2 n) deep
		int depth = 0;
		while ((1 << depth) < size) {
			depth++;
		}
		check(calls.calls == std::max(0, size - 1), name + ": merge sort makes n - 1 calls");
		check(calls.maxDepth <= depth, name + ": merge sort depth is at most ceil(log2 n)");
	}
	if (algorithm.id == "quick" || algorithm.id == "quick3") {
		check(calls.maxDepth <= std::max(0, size - 1), name + ": quicksort depth below n");
	}

	// Undoing every event goes back to the input
	for (auto it = events.rbegin(); it != events.rend(); ++it) {
		undo(state, *it);
	}
	check(state == start, name + ": undoing all steps restores the input");
}

} // namespace

int main() {
	check(sortAlgorithms().size() == 27, "registry lists all 27 sorting algorithms");
	for (const SortAlgorithm& algorithm : sortAlgorithms()) {
		check(findSort(algorithm.id) == &algorithm, std::string(algorithm.id) + ": findSort");
		check(!algorithm.pseudocode.empty() && algorithm.run != nullptr,
		      std::string(algorithm.id) + ": info");
		std::vector<int> sizes;
		for (int n = 0; n <= std::min(40, algorithm.maxSize); n++) {
			sizes.push_back(n);
		}
		if (algorithm.maxSize >= 200) {
			sizes.push_back(200);
		}
		for (int size : sizes) {
			for (Distribution distribution : ALL_DISTRIBUTIONS) {
				for (std::uint64_t seed : {1u, 2u, 3u}) {
					testRun(algorithm, size, distribution, seed);
				}
			}
		}
	}
	return test::report("sort_test");
}
