#pragma once

#include "core/call_stack.hpp"
#include "core/event.hpp"

#include <cstdint>
#include <vector>

// What the sorting view draws: the array, the helper array and the markers. The player builds it
// from the input by applying events and goes back by undoing them.
struct SortState {
	std::vector<int> values;
	std::vector<int> aux;
	std::vector<int> counts;
	std::vector<std::uint8_t> sorted;
	int pivot = -1;
	int rangeLo = -1;
	int rangeHi = -1;
	std::vector<Frame> frames; // the call stack of recursive sorts, outermost first

	long long comparisons = 0;
	long long swaps = 0;
	long long writes = 0;    // Set events
	long long auxWrites = 0; // AuxSet and CountSet events
	long long calls = 0;     // Call events

	// The state before the first step: aux and counts are sized like the tracer's (see SortTracer)
	static SortState initial(const std::vector<int>& input, int keyDivisor = 1);

	bool operator==(const SortState&) const = default;
};

void apply(SortState& state, const Event& event);
void undo(SortState& state, const Event& event);
