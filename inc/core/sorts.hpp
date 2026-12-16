#pragma once

#include "core/call_stack.hpp"
#include "core/event.hpp"
#include "core/generator.hpp"
#include "core/sort_tracer.hpp"

#include <span>
#include <string_view>
#include <vector>

struct Complexity {
	std::string_view best;
	std::string_view average;
	std::string_view worst;
	std::string_view space;
};

// Everything the app shows about a sorting algorithm, and the algorithm itself
struct SortAlgorithm {
	std::string_view id;     // stable identifier used by the tests, e.g. "bubble"
	std::string_view name;   // shown in the app
	std::string_view family; // group heading in the app's list, e.g. "Exchange"
	std::string_view description;
	std::vector<std::string_view> pseudocode; // Event::line indexes into this
	Complexity complexity;
	bool stable = false;
	bool inPlace = true;
	bool usesAux = false;    // shows the helper array under the bars
	bool usesCounts = false; // shows the counts array under the bars
	// Writes back numbers it worked out instead of moving the values (bead sort): anything stored beside
	// the key (as the tests' key * 1000 + index) is lost, so such a sort is only run on plain keys
	bool rebuildsValues = false;
	int maxSize = 300; // largest input the app offers (keeps slow algorithms watchable)
	// What one coarse step is ("pass", "merge", ...): the run marks where each starts (Event::begins).
	// Empty = no coarse steps.
	std::string_view stepUnit = {};
	// The recursive functions whose calls the run pushes and pops (Frame::kind indexes this list);
	// empty = no call stack panel
	std::vector<CallSignature> calls = {};
	Generator<Event> (*run)(SortTracer&) = nullptr;
};

// All sorting algorithms in the order the app lists them
std::span<const SortAlgorithm> sortAlgorithms();
const SortAlgorithm* findSort(std::string_view id);
