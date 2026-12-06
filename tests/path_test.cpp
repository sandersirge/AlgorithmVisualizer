// Path searches on random grids: they find a path exactly when one exists, the path is valid,
// the optimal ones match a reference Dijkstra / BFS, and the recorded steps replay and undo.
// Also: the maze generators give connected mazes.
#include "call_check.hpp"
#include "check.hpp"
#include "core/grid.hpp"
#include "core/paths.hpp"
#include "core/random.hpp"

#include <algorithm>
#include <deque>
#include <format>
#include <functional>
#include <queue>
#include <string>
#include <vector>

using test::check;

namespace {

// Reference shortest distances from start: by cost (Dijkstra) or by number of steps (BFS)
std::vector<long long> referenceDistances(const SearchSpace& space, int start, bool hops) {
	std::vector<long long> dist(static_cast<size_t>(space.nodeCount()), INF_DISTANCE);
	using Entry = std::pair<long long, int>;
	std::priority_queue<Entry, std::vector<Entry>, std::greater<>> queue;
	dist[static_cast<size_t>(start)] = 0;
	queue.emplace(0, start);
	std::vector<Arc> arcs;
	while (!queue.empty()) {
		auto [d, u] = queue.top();
		queue.pop();
		if (d != dist[static_cast<size_t>(u)]) {
			continue;
		}
		space.neighbors(u, arcs);
		for (const Arc& arc : arcs) {
			long long next = d + (hops ? 1 : arc.cost);
			if (next < dist[static_cast<size_t>(arc.to)]) {
				dist[static_cast<size_t>(arc.to)] = next;
				queue.emplace(next, arc.to);
			}
		}
	}
	return dist;
}

// Cost of a path along the space's moves, or -1 if two consecutive nodes are not connected
long long pathCost(const SearchSpace& space, const std::vector<int>& path) {
	long long cost = 0;
	std::vector<Arc> arcs;
	for (size_t i = 1; i < path.size(); i++) {
		space.neighbors(path[i - 1], arcs);
		auto it = std::ranges::find(arcs, path[i], &Arc::to);
		if (it == arcs.end()) {
			return -1;
		}
		cost += it->cost;
	}
	return cost;
}

Grid randomGrid(int width, int height, double walls, bool weights, bool diagonal, Rng& rng) {
	Grid grid(width, height);
	grid.setDiagonal(diagonal);
	int start = rng.uniform(0, grid.nodeCount() - 1);
	int goal = rng.uniform(0, grid.nodeCount() - 1);
	if (start == goal) {
		goal = (goal + 1) % grid.nodeCount();
	}
	grid.setStartAndGoal(start, goal);
	for (int cell = 0; cell < grid.nodeCount(); cell++) {
		if (rng.chance(walls)) {
			grid.setWeight(cell, Grid::WALL);
		} else if (weights) {
			grid.setWeight(cell, rng.uniform(1, Grid::MAX_WEIGHT));
		}
	}
	return grid;
}

void testSearch(const PathAlgorithm& algorithm, const Grid& grid, const std::string& name) {
	SearchProblem problem{grid, &grid, grid.start(), grid.goal()};
	GraphTracer tracer(grid.nodeCount());
	std::vector<Event> events;
	for (const Event& event : algorithm.run(tracer, problem)) {
		events.push_back(event);
		// IDA* on weighted grids re-expands a lot, and each expansion is a call and a return as well
		if (events.size() > 6'000'000) {
			check(false, name + ": too many steps");
			return;
		}
	}

	auto costs = referenceDistances(grid, grid.start(), false);
	auto hops = referenceDistances(grid, grid.start(), true);
	bool reachable = costs[static_cast<size_t>(grid.goal())] != INF_DISTANCE;
	const std::vector<int>& path = tracer.path();
	check(path.empty() != reachable, name + ": finds a path exactly when the goal is reachable");
	if (reachable && !path.empty()) {
		check(path.front() == grid.start() && path.back() == grid.goal(), name + ": path from start to goal");
		long long cost = pathCost(grid, path);
		check(cost >= 0, name + ": every step of the path is a legal move");
		bool uniformCost = !algorithm.ignoresWeights || grid.uniform();
		if (algorithm.optimality == Optimality::Cost && uniformCost) {
			check(cost == costs[static_cast<size_t>(grid.goal())],
			      std::format("{}: cheapest path ({} vs reference {})", name, cost,
			                  costs[static_cast<size_t>(grid.goal())]));
		}
		if (algorithm.id == "weighted_astar") {
			// The heuristic counts twice, so the path costs at most twice the cheapest
			check(cost <= 2 * costs[static_cast<size_t>(grid.goal())], name + ": at most twice the cheapest");
		}
		if (algorithm.optimality == Optimality::Hops) {
			check(static_cast<long long>(path.size()) - 1 == hops[static_cast<size_t>(grid.goal())],
			      name + ": fewest steps");
		}
	}

	// Replaying gives the tracer's final state; undoing everything gives the start state
	GraphState start = GraphState::initial(grid.nodeCount());
	GraphState state = start;
	bool linesOk = true;
	for (const Event& event : events) {
		apply(state, event);
		linesOk = linesOk && event.line < static_cast<int>(algorithm.pseudocode.size());
	}
	check(linesOk, name + ": every line is in the pseudocode");
	bool same = true;
	for (int node = 0; node < grid.nodeCount(); node++) {
		same = same && state.marks[static_cast<size_t>(node)] == tracer.markOf(node) &&
		       state.distance[static_cast<size_t>(node)] == tracer.distanceOf(node) &&
		       state.parent[static_cast<size_t>(node)] == tracer.parentOf(node);
	}
	check(same, name + ": replay gives the tracer's state");
	for (int node : path) {
		same = same && state.marks[static_cast<size_t>(node)] == NodeMark::Path;
	}
	check(same, name + ": the path is marked");
	for (auto it = events.rbegin(); it != events.rend(); ++it) {
		undo(state, *it);
	}
	check(state == start, name + ": undoing all steps restores the start");

	// Call stack (IDA*): balanced; when the goal is found the open frames are the path
	test::CallStats calls = test::checkCalls(events, algorithm.calls, name);
	check(calls.openAtEnd == static_cast<int>(algorithm.calls.empty() ? 0 : path.size()),
	      name + ": open calls at the end = the path");
}

void testSearches() {
	Rng rng(2024);
	for (const PathAlgorithm& algorithm : pathAlgorithms()) {
		check(findPath(algorithm.id) == &algorithm, std::string(algorithm.id) + ": findPath");
		for (int round = 0; round < 160; round++) {
			int width = rng.uniform(2, 14);
			int height = rng.uniform(2, 12);
			double walls = round % 4 == 0 ? 0.0 : 0.1 * rng.uniform(1, 4);
			bool weights = round % 3 == 1;
			bool diagonal = round % 2 == 0;
			Grid grid = randomGrid(width, height, walls, weights, diagonal, rng);
			std::string name =
			    std::format("{} round {} ({}x{}, walls {:.1f}, {}, {})", algorithm.id, round, width, height,
			                walls, weights ? "weights" : "uniform", diagonal ? "diagonal" : "4-way");
			testSearch(algorithm, grid, name);
		}
	}
}

// Jump point search has the most special cases: many larger uniform grids, with and without
// diagonal moves, plus mazes
void testJumpPointSearchMore() {
	const PathAlgorithm& jps = *findPath("jps");
	Rng rng(77);
	int compared = 0;
	for (int round = 0; round < 600; round++) {
		bool diagonal = round % 2 == 0;
		int width = rng.uniform(10, 40);
		int height = rng.uniform(10, 30);
		double walls = 0.05 * rng.uniform(0, 8);
		Grid grid = randomGrid(width, height, walls, false, diagonal, rng);
		if (round % 10 == 9) {
			generateMaze(grid, ALL_MAZES[static_cast<size_t>(round / 10 % 4)],
			             static_cast<std::uint64_t>(round));
			grid.setDiagonal(diagonal);
		}
		compared +=
		    referenceDistances(grid, grid.start(), false)[static_cast<size_t>(grid.goal())] != INF_DISTANCE;
		testSearch(jps, grid, std::format("jps large round {}", round));
	}
	check(compared > 300, "most large JPS rounds have a reachable goal");
}

void testMazes() {
	for (MazeKind kind : ALL_MAZES) {
		for (int size : {3, 4, 9, 20, 31}) {
			for (std::uint64_t seed : {1u, 2u, 3u}) {
				Grid grid(size + 4, size);
				generateMaze(grid, kind, seed);
				std::string name = std::format("{} {}x{} seed {}", mazeName(kind), size + 4, size, seed);
				check(!grid.isWall(grid.start()) && !grid.isWall(grid.goal()) && grid.start() != grid.goal(),
				      name + ": start and goal are open");
				auto dist = referenceDistances(grid, grid.start(), true);
				if (mazeIsPerfect(kind)) {
					check(dist[static_cast<size_t>(grid.goal())] != INF_DISTANCE, name + ": goal reachable");
					// A perfect maze has no cycles: open cells - 1 = straight passages between them
					int open = 0;
					int edges = 0;
					std::vector<Arc> arcs;
					grid.setDiagonal(false);
					for (int cell = 0; cell < grid.nodeCount(); cell++) {
						if (!grid.isWall(cell)) {
							open++;
							grid.neighbors(cell, arcs);
							edges += static_cast<int>(arcs.size());
						}
					}
					bool reachesAll = true;
					auto all = referenceDistances(grid, grid.start(), true);
					for (int cell = 0; cell < grid.nodeCount(); cell++) {
						reachesAll = reachesAll &&
						             (grid.isWall(cell) || all[static_cast<size_t>(cell)] != INF_DISTANCE);
					}
					check(reachesAll && edges / 2 == open - 1, name + ": a perfect maze (a tree)");
				}
				if (kind == MazeKind::RandomWeights) {
					check(!grid.uniform(), name + ": has weights");
				}
			}
		}
	}
}

} // namespace

int main() {
	check(pathAlgorithms().size() == 11, "registry lists the 11 path searches");
	testSearches();
	testJumpPointSearchMore();
	testMazes();
	return test::report("path_test");
}
