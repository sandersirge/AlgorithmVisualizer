// Random inputs of random sizes through every algorithm, with the checks that hold for any input:
// the recorded steps replay to the tracer's final state and undo back to the start, every pseudocode
// line exists, calls and returns pair up, sorts sort, and the player's seeks match a plain replay.
// The other tests compare results against reference implementations on chosen inputs; this one
// looks for inputs nobody chose. Under the sanitizers it also finds memory errors.
//
//     fuzz_test [rounds] [seed]      (defaults: 150 rounds, seed 1; the nightly CI run uses more)
#include "call_check.hpp"
#include "check.hpp"
#include "core/graph.hpp"
#include "core/graph_algorithms.hpp"
#include "core/grid.hpp"
#include "core/paths.hpp"
#include "core/player.hpp"
#include "core/random.hpp"
#include "core/sort_state.hpp"
#include "core/sorts.hpp"

#include <algorithm>
#include <cstdlib>
#include <format>
#include <string>
#include <vector>

using test::check;

namespace {

constexpr std::size_t MAX_EVENTS = 3'000'000;
constexpr int TAG = 1000; // values are key * TAG + original index (see sort_test)

template <typename T>
const T& pick(Rng& rng, std::span<const T> items) {
	return items[static_cast<size_t>(rng.uniform(0, static_cast<int>(items.size()) - 1))];
}

// Keys with a random shape: any of the app's distributions, all equal, or two values only
std::vector<int> randomKeys(Rng& rng, int size) {
	int shape = rng.uniform(0, 6);
	if (shape <= 4) {
		auto seed = static_cast<std::uint64_t>(rng.uniform(1, 1'000'000));
		return makeData(size, ALL_DISTRIBUTIONS[static_cast<size_t>(shape)], seed);
	}
	std::vector<int> keys(static_cast<size_t>(size));
	int value = rng.uniform(0, 999);
	for (int& key : keys) {
		key = shape == 5 ? value : rng.uniform(0, 1) * value;
	}
	return keys;
}

void fuzzSort(Rng& rng, int round) {
	const SortAlgorithm& algorithm = pick(rng, sortAlgorithms());
	// Mostly small inputs (where edge cases live), sometimes up to the algorithm's limit
	int size = rng.chance(0.8) ? rng.uniform(0, std::min(12, algorithm.maxSize))
	                           : rng.uniform(0, std::min(algorithm.maxSize, 400));
	std::vector<int> keys = randomKeys(rng, size);
	// Sorts that rebuild the values (bead sort) lose a tag, so they get the plain keys
	int tag = algorithm.rebuildsValues ? 1 : TAG;
	std::vector<int> input(keys.size());
	for (size_t i = 0; i < keys.size(); i++) {
		input[i] = tag == 1 ? keys[i] : keys[i] * TAG + static_cast<int>(i);
	}
	std::string name = std::format("round {}: {} n={}", round, algorithm.id, size);

	SortTracer tracer(input, tag);
	std::vector<Event> events;
	for (const Event& event : algorithm.run(tracer)) {
		events.push_back(event);
		if (events.size() > MAX_EVENTS) {
			check(algorithm.id == "bogo", name + ": too many steps");
			return;
		}
	}
	std::vector<int> expected = input;
	std::ranges::sort(expected);
	if (algorithm.stable) {
		check(tracer.values() == expected, name + ": sorted and stable");
	} else {
		std::vector<int> result = tracer.values();
		check(std::ranges::is_sorted(result, {}, [tag](int v) { return v / tag; }), name + ": sorted");
		std::ranges::sort(result);
		check(result == expected, name + ": a permutation of the input");
	}

	SortState start = SortState::initial(input, tag);
	SortState state = start;
	bool linesOk = true;
	for (const Event& event : events) {
		apply(state, event);
		linesOk = linesOk && event.line < static_cast<int>(algorithm.pseudocode.size());
	}
	check(linesOk, name + ": lines in the pseudocode");
	check(state.values == tracer.values() && state.aux == tracer.aux() && state.counts == tracer.counts(),
	      name + ": replay gives the tracer's arrays");
	test::CallStats calls = test::checkCalls(events, algorithm.calls, name);
	check(calls.openAtEnd == 0, name + ": every call returns");
	for (auto it = events.rbegin(); it != events.rend(); ++it) {
		undo(state, *it);
	}
	check(state == start, name + ": undo restores the input");

	// The player: random seeks give the same states as stepping there one event at a time
	if (events.size() > 1) {
		SortTracer playerTracer(input, tag);
		Player<SortState> player;
		player.load(start, algorithm.run(playerTracer));
		bool same = true;
		for (int i = 0; i < 6; i++) {
			auto target = static_cast<std::size_t>(rng.uniform(0, static_cast<int>(events.size())));
			player.seek(target);
			SortState expectedState = start;
			for (std::size_t k = 0; k < target; k++) {
				apply(expectedState, events[k]);
			}
			same = same && player.cursor() == target && player.state() == expectedState;
		}
		check(same, name + ": player seeks match the replay");
	}
}

// Replays a graph run and checks it against the tracer; undo must restore the start
void checkGraphRun(const std::vector<Event>& events, const GraphTracer& tracer, const GraphState& start,
                   std::size_t lines, const std::vector<CallSignature>& signatures, const std::string& name) {
	GraphState state = start;
	bool linesOk = true;
	for (const Event& event : events) {
		apply(state, event);
		linesOk = linesOk && event.line < static_cast<int>(lines);
	}
	check(linesOk, name + ": lines in the pseudocode");
	check(state == tracer.state(), name + ": replay gives the tracer's state");
	test::checkCalls(events, signatures, name);
	for (auto it = events.rbegin(); it != events.rend(); ++it) {
		undo(state, *it);
	}
	check(state == start, name + ": undo restores the start");
}

Grid randomGrid(Rng& rng) {
	int width = rng.uniform(1, 24);
	int height = rng.uniform(width == 1 ? 2 : 1, 24);
	Grid grid(width, height);
	grid.setDiagonal(rng.chance(0.5));
	int start = rng.uniform(0, grid.nodeCount() - 1);
	int goal = rng.uniform(0, grid.nodeCount() - 1);
	if (start == goal) {
		goal = (goal + 1) % grid.nodeCount();
	}
	grid.setStartAndGoal(start, goal);
	double walls = 0.1 * rng.uniform(0, 6);
	bool weights = rng.chance(0.4);
	for (int cell = 0; cell < grid.nodeCount(); cell++) {
		if (rng.chance(walls)) {
			grid.setWeight(cell, Grid::WALL);
		} else if (weights) {
			grid.setWeight(cell, rng.uniform(1, Grid::MAX_WEIGHT));
		}
	}
	return grid;
}

Graph randomGraph(Rng& rng, bool negative) {
	Graph g;
	g.setDirected(rng.chance(0.5));
	int nodes = rng.uniform(0, 12);
	for (int i = 0; i < nodes; i++) {
		float x = static_cast<float>(rng.uniform(0, 1000)) / 1000.f;
		float y = static_cast<float>(rng.uniform(0, 1000)) / 1000.f;
		g.addNode(x, y);
	}
	double density = 0.1 * rng.uniform(0, 7);
	for (int u = 0; u < nodes; u++) {
		for (int v = 0; v < nodes; v++) {
			if (u != v && (g.directed() || u < v) && rng.chance(density)) {
				g.addEdge(u, v, rng.uniform(negative ? -6 : 0, 30));
			}
		}
	}
	if (nodes >= 2) {
		int start = rng.uniform(0, nodes - 1);
		int goal = rng.uniform(0, nodes - 2);
		g.setStart(start);
		g.setGoal(goal >= start ? goal + 1 : goal);
	}
	return g;
}

void fuzzGridSearch(Rng& rng, int round) {
	const PathAlgorithm& algorithm = pick(rng, pathAlgorithms());
	Grid grid = randomGrid(rng);
	std::string name =
	    std::format("round {}: {} on a {}x{} grid", round, algorithm.id, grid.width(), grid.height());
	SearchProblem problem{grid, &grid, grid.start(), grid.goal()};
	GraphTracer tracer(grid.nodeCount());
	std::vector<Event> events;
	for (const Event& event : algorithm.run(tracer, problem)) {
		events.push_back(event);
		if (events.size() > MAX_EVENTS) {
			check(algorithm.id == "idastar", name + ": too many steps");
			return;
		}
	}
	const std::vector<int>& path = tracer.path();
	if (!path.empty()) {
		check(path.front() == grid.start() && path.back() == grid.goal(), name + ": path from start to goal");
	}
	checkGraphRun(events, tracer, GraphState::initial(grid.nodeCount()), algorithm.pseudocode.size(),
	              algorithm.calls, name);
}

void fuzzGraph(Rng& rng, int round) {
	bool pathSearch = rng.chance(0.5);
	if (pathSearch) {
		const PathAlgorithm& algorithm = pick(rng, pathAlgorithms());
		if (algorithm.gridOnly) {
			return;
		}
		Graph g = randomGraph(rng, algorithm.negativeWeights && rng.chance(0.5));
		if (g.nodeCount() < 2) {
			return;
		}
		std::string name =
		    std::format("round {}: {} on a graph of {} nodes", round, algorithm.id, g.nodeCount());
		SearchProblem problem{g, nullptr, g.start(), g.goal()};
		GraphTracer tracer(g.nodeCount(), g.edgeCount());
		std::vector<Event> events;
		for (const Event& event : algorithm.run(tracer, problem)) {
			events.push_back(event);
			if (events.size() > MAX_EVENTS) {
				check(false, name + ": too many steps");
				return;
			}
		}
		checkGraphRun(events, tracer, GraphState::initial(g.nodeCount(), g.edgeCount()),
		              algorithm.pseudocode.size(), algorithm.calls, name);
		return;
	}
	const GraphAlgorithm& algorithm = pick(rng, graphAlgorithms());
	Graph g = randomGraph(rng, algorithm.negativeWeights && rng.chance(0.5));
	std::string name = std::format("round {}: {} on a graph of {} nodes", round, algorithm.id, g.nodeCount());
	GraphTracer tracer(g.nodeCount(), g.edgeCount(), algorithm.usesMatrix);
	std::vector<Event> events;
	for (const Event& event : algorithm.run(tracer, g)) {
		events.push_back(event);
		if (events.size() > MAX_EVENTS) {
			check(false, name + ": too many steps");
			return;
		}
	}
	checkGraphRun(events, tracer, GraphState::initial(g.nodeCount(), g.edgeCount(), algorithm.usesMatrix),
	              algorithm.pseudocode.size(), algorithm.calls, name);
}

} // namespace

int main(int argc, char** argv) {
	int rounds = argc > 1 ? std::atoi(argv[1]) : 150;
	auto seed = static_cast<std::uint64_t>(argc > 2 ? std::atoll(argv[2]) : 1);
	std::cout << std::format("fuzz_test: {} rounds, seed {}\n", rounds, seed);
	Rng rng(seed);
	for (int round = 0; round < rounds; round++) {
		fuzzSort(rng, round);
		fuzzGridSearch(rng, round);
		fuzzGraph(rng, round);
	}
	return test::report("fuzz_test");
}
