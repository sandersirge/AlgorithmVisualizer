// Every registered sorting algorithm: correct result, stability, and that its recorded steps
// replay (and undo) to the same states the algorithm went through.
#include "call_check.hpp"
#include "check.hpp"
#include "core/random.hpp"
#include "core/sort_state.hpp"
#include "core/sorts.hpp"

#include <algorithm>
#include <format>
#include <numeric>
#include <string>
#include <vector>

using test::check;

namespace {

// Values are key * TAG + original index, compared by key only: a stable sort must then produce
// exactly the fully sorted vector.
constexpr int TAG = 1000;

void testRun(const SortAlgorithm& algorithm, int size, Distribution distribution, std::uint64_t seed) {
	// Sorts that write back numbers they worked out (bead sort) get the plain keys
	int tag = algorithm.rebuildsValues ? 1 : TAG;
	std::vector<int> keys = makeData(size, distribution, seed);
	std::vector<int> input(keys.size());
	for (size_t i = 0; i < keys.size(); i++) {
		input[i] = tag == 1 ? keys[i] : keys[i] * TAG + static_cast<int>(i);
	}
	std::string name =
	    std::format("{} n={} {} seed={}", algorithm.id, size, distributionName(distribution), seed);

	SortTracer tracer(input, tag);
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
	check(std::ranges::is_sorted(result, {}, [tag](int v) { return v / tag; }), name + ": keys are sorted");
	if (algorithm.stable) {
		check(result == sortedInput, name + ": stable (equal keys keep their order)");
	}

	// Replaying the events on the input gives the algorithm's result, everything marked sorted
	SortState start = SortState::initial(input, tag);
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

// Runs a sort on plain values (key divisor 1) and returns the events
std::vector<Event> runPlain(std::string_view id, SortTracer& tracer) {
	std::vector<Event> events;
	for (const Event& event : findSort(id)->run(tracer)) {
		events.push_back(event);
	}
	return events;
}

long long countType(const std::vector<Event>& events, EventType type) {
	return std::ranges::count(events, type, &Event::type);
}

bool hasMessage(const SortTracer& tracer, std::string_view start) {
	return std::ranges::any_of(tracer.messages(),
	                           [start](const std::string& m) { return m.starts_with(start); });
}

// A permutation of 1..100 on which pdqsort runs out of bad partitions (log2 100 = 6), found by a hill
// climb that swapped values while the number of bad partitions did not drop
const std::vector<int> PDQ_KILLER{
    50, 64, 94, 41, 24, 82, 29, 89, 57,  96, 27, 76, 56, 31, 48, 2,  8,  5,  25, 11, 26, 30, 93, 10, 47,
    46, 81, 92, 51, 16, 84, 42, 23, 58,  74, 80, 21, 12, 71, 43, 28, 40, 87, 19, 55, 49, 70, 9,  99, 14,
    52, 7,  63, 65, 53, 34, 22, 13, 95,  4,  33, 1,  86, 88, 35, 83, 98, 32, 97, 90, 78, 36, 73, 75, 69,
    67, 61, 54, 60, 18, 77, 38, 59, 100, 85, 3,  37, 79, 39, 62, 91, 72, 20, 66, 68, 44, 45, 15, 6,  17,
};

void testPdq() {
	// Sorted input: one partition that needs no swap, then insertion sort finishes both sides
	std::vector<int> sorted(200);
	std::iota(sorted.begin(), sorted.end(), 1);
	SortTracer onSorted(sorted);
	std::vector<Event> events = runPlain("pdq", onSorted);
	check(countType(events, EventType::Compare) < 3 * 200, "pdq: linear on sorted input");
	check(countType(events, EventType::Call) == 1 && hasMessage(onSorted, "already partitioned"),
	      "pdq: sorted input is done after the first partition");
	check(!hasMessage(onSorted, "too many bad"), "pdq: no heap sort on sorted input");

	// All equal: the values equal to a[lo-1] are put aside, no heap sort
	SortTracer onEqual(std::vector<int>(300, 7));
	events = runPlain("pdq", onEqual);
	check(countType(events, EventType::Compare) < 4 * 300 && !hasMessage(onEqual, "too many bad"),
	      "pdq: linear on equal values");

	// A killer input: the bad partitions use up the limit and the range is heap sorted
	SortTracer onKiller(PDQ_KILLER);
	events = runPlain("pdq", onKiller);
	check(hasMessage(onKiller, "bad partition") && hasMessage(onKiller, "too many bad partitions: heap sort"),
	      "pdq: falls back to heap sort after log2 n bad partitions");
	check(std::ranges::is_sorted(onKiller.values()), "pdq: killer input sorted");
}

void testInPlaceMerge() {
	std::vector<int> input = makeData(100, Distribution::Random, 3);
	SortTracer tracer(input);
	std::vector<Event> events = runPlain("inplace_merge", tracer);
	SortState state = SortState::initial(input);
	for (const Event& event : events) {
		apply(state, event);
	}
	check(std::ranges::is_sorted(tracer.values()), "inplace_merge: sorted");
	check(state.auxWrites == 0 && countType(events, EventType::AuxSet) == 0,
	      "inplace_merge: no helper array");
}

void testBead() {
	// Duplicates and zeros; the beads fall and leave the counts empty again
	std::vector<int> input{3, 0, 2, 0, 3, 1, 5, 2};
	SortTracer tracer(input);
	std::vector<Event> events = runPlain("bead", tracer);
	check(tracer.values() == std::vector<int>{0, 0, 1, 2, 2, 3, 3, 5}, "bead: zeros and duplicates sorted");
	check(std::ranges::all_of(tracer.counts(), [](int c) { return c == 0; }), "bead: all beads taken off");
	// Every bead falls once and is taken off once; one write per row
	check(countType(events, EventType::CountSet) == 2 * 16 && countType(events, EventType::Set) == 8,
	      "bead: two counter writes per bead, one write per row");
	check(countType(events, EventType::Compare) == 0, "bead: no comparisons");

	SortTracer zeros(std::vector<int>(5, 0));
	runPlain("bead", zeros);
	check(zeros.values() == std::vector<int>(5, 0), "bead: only zeros");
}

void testSleep() {
	// Duplicates and zeros, tagged: equal values wake at the same tick in index order (stable)
	std::vector<int> keys{3, 0, 2, 0, 3, 1};
	std::vector<int> input(keys.size());
	for (size_t i = 0; i < keys.size(); i++) {
		input[i] = keys[i] * TAG + static_cast<int>(i);
	}
	SortTracer tracer(input, TAG);
	std::vector<Event> events = runPlain("sleep", tracer);
	std::vector<int> expected = input;
	std::ranges::sort(expected);
	check(tracer.values() == expected, "sleep: zeros and duplicates sorted, stable");
	// One tick per value up to the largest, whatever n is
	auto ticks =
	    std::ranges::count_if(tracer.messages(), [](const std::string& m) { return m.starts_with("tick"); });
	check(ticks == 4, "sleep: ticks 0..max");
	check(countType(events, EventType::AuxSet) == 6 && countType(events, EventType::Set) == 6,
	      "sleep: each value is written out once and copied back once");

	SortTracer slow(std::vector<int>{999, 1});
	runPlain("sleep", slow);
	check(std::ranges::count_if(slow.messages(),
	                            [](const std::string& m) { return m.starts_with("tick"); }) == 1000,
	      "sleep: two values still take max + 1 ticks");
}

void testRadix256() {
	auto passes = [](const std::vector<int>& input) {
		SortTracer tracer(input);
		runPlain("radix_lsd_256", tracer);
		check(std::ranges::is_sorted(tracer.values()), "radix 256: sorted");
		return std::ranges::count_if(tracer.messages(),
		                             [](const std::string& m) { return m.starts_with("sorting by"); });
	};
	check(passes({200, 3, 255, 0, 17}) == 1, "radix 256: keys below 256 in one pass");
	check(passes({999, 256, 3, 0, 512, 255}) == 2, "radix 256: keys up to 999 in two passes");
}

} // namespace

int main() {
	check(sortAlgorithms().size() == 32, "registry lists all 32 sorting algorithms");
	testPdq();
	testInPlaceMerge();
	testBead();
	testSleep();
	testRadix256();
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
