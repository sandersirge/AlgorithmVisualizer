// Path searches on random grids: they find a path exactly when one exists, the path is valid,
// the optimal ones match a reference Dijkstra / BFS, and the recorded steps replay and undo.
// Also: the maze generators give connected mazes, and the dynamic searches (LPA*, D* Lite) repair
// their path when costs change during the run.
#include "call_check.hpp"
#include "check.hpp"
#include "core/grid.hpp"
#include "core/paths.hpp"
#include "core/random.hpp"

#include <algorithm>
#include <cstdint>
#include <deque>
#include <format>
#include <functional>
#include <queue>
#include <string>
#include <tuple>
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

void testSearch(const PathAlgorithm& algorithm, const Grid& grid, const std::string& name,
                Heuristic heuristic = Heuristic::Default, int weightTenths = 20) {
	SearchProblem problem{grid, &grid, grid.start(), grid.goal()};
	problem.heuristic = heuristic;
	problem.weightTenths = weightTenths;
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
	// The grid tab's extras (beam search, wall followers) may fail although there is a path
	bool complete = findPath(algorithm.id) != nullptr;
	if (complete) {
		check(path.empty() != reachable, name + ": finds a path exactly when the goal is reachable");
	} else {
		check(reachable || path.empty(), name + ": no path when the goal is unreachable");
		check(!path.empty() || tracer.messages().size() > 0, name + ": a failure says why");
	}
	if (reachable && !path.empty()) {
		check(path.front() == grid.start() && path.back() == grid.goal(), name + ": path from start to goal");
		long long cost = algorithm.anyAngle ? anyAnglePathCost(grid, path) : pathCost(grid, path);
		check(cost >= 0, name + (algorithm.anyAngle ? ": every segment has a line of sight"
		                                            : ": every step of the path is a legal move"));
		bool uniformCost = !algorithm.ignoresWeights || grid.uniform();
		long long cheapest = costs[static_cast<size_t>(grid.goal())];
		if (algorithm.optimality == Optimality::Cost && uniformCost) {
			check(cost == cheapest,
			      std::format("{}: cheapest path ({} vs reference {})", name, cost, cheapest));
		}
		if (algorithm.anyAngle) {
			// Every g is at most a grid path's cost, and the estimate never overestimates those
			check(cost <= cheapest, std::format("{}: no costlier than A* ({} vs {})", name, cost, cheapest));
		}
		if (algorithm.id == "weighted_astar") {
			// The heuristic counts w times, so the path costs at most w times the cheapest
			check(10 * cost <= weightTenths * cheapest,
			      std::format("{}: at most w = {} times the cheapest", name, weightTenths / 10.0));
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
	for (const PathAlgorithm& algorithm : gridAlgorithms()) {
		if (algorithm.cellGraph) {
			continue; // grid_graph_test
		}
		check(findGridAlgorithm(algorithm.id) == &algorithm,
		      std::string(algorithm.id) + ": findGridAlgorithm");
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

// Runs a dynamic search on its own copy of the grid with cost changes during the run. Whenever it
// shows a path (or finds none) the distances must equal a fresh Dijkstra on the grid as changed so
// far: from the start (LPA*) or from the agent (D* Lite). Returns the events.
std::vector<Event> runWithChanges(const PathAlgorithm& algorithm, const Grid& base,
                                  const std::vector<CostChange>& changes, GraphTracer& tracer, Grid& grid,
                                  const std::string& name) {
	grid = base;
	SearchProblem problem{grid, &grid, grid.start(), grid.goal(), &changes, &grid};
	std::vector<Event> events;
	bool distancesOk = true;
	for (const Event& event : algorithm.run(tracer, problem)) {
		events.push_back(event);
		if (events.size() > 3'000'000) {
			check(false, name + ": too many steps");
			break;
		}
		if (event.type != EventType::Message) {
			continue;
		}
		const std::string& text = tracer.messages()[static_cast<size_t>(event.a)];
		bool shown = text.starts_with("Path") || text.starts_with("Plan") || text.starts_with("New plan");
		bool none = text.starts_with("No path");
		if (!shown && !none) {
			continue;
		}
		int from = grid.start();
		if (algorithm.walks) {
			for (int cell = 0; cell < grid.nodeCount(); cell++) {
				from = tracer.groupOf(cell) == 1 ? cell : from;
			}
		}
		long long reference = referenceDistances(grid, from, false)[static_cast<size_t>(grid.goal())];
		long long found = none ? INF_DISTANCE : tracer.distanceOf(algorithm.walks ? from : grid.goal());
		if (found != reference) {
			distancesOk = false;
			check(false, std::format("{}: \"{}\" at step {}: {} vs Dijkstra {}", name, text, events.size(),
			                         found, reference));
		}
	}
	check(distancesOk, name + ": every repaired path is the cheapest on the changed grid");
	return events;
}

std::vector<CostChange> randomChanges(const Grid& grid, std::size_t steps, Rng& rng) {
	std::vector<CostChange> changes(static_cast<size_t>(rng.uniform(1, 4)));
	for (CostChange& change : changes) {
		change.at = static_cast<std::size_t>(rng.uniform(0, static_cast<int>(steps)));
		int cells = rng.uniform(1, 6);
		for (int k = 0; k < cells; k++) {
			int cell = rng.uniform(0, grid.nodeCount() - 1);
			int weight = rng.chance(0.5) ? Grid::WALL : rng.uniform(1, Grid::MAX_WEIGHT);
			change.cells.push_back({cell, weight});
		}
	}
	std::ranges::sort(changes, {}, &CostChange::at);
	return changes;
}

// Walls added and removed and weights changed at random steps of the run
void testDynamicSearches() {
	Rng rng(4242);
	for (std::string_view id : {"lpastar", "dstar_lite"}) {
		const PathAlgorithm& algorithm = *findPath(id);
		int changed = 0;
		for (int round = 0; round < 120; round++) {
			int width = rng.uniform(4, 18);
			int height = rng.uniform(3, 14);
			Grid base =
			    randomGrid(width, height, 0.05 * rng.uniform(0, 6), round % 3 == 1, round % 2 == 0, rng);
			std::string name = std::format("{} dynamic round {} ({}x{})", id, round, width, height);
			// How long the run is without changes, to put the changes inside it
			GraphTracer plain(base.nodeCount());
			SearchProblem problem{base, &base, base.start(), base.goal()};
			std::size_t steps = 0;
			for ([[maybe_unused]] const Event& event : algorithm.run(plain, problem)) {
				steps++;
			}
			std::vector<CostChange> changes = randomChanges(base, steps, rng);
			GraphTracer tracer(base.nodeCount());
			Grid grid = base;
			std::vector<Event> events = runWithChanges(algorithm, base, changes, tracer, grid, name);
			changed += std::ranges::count_if(tracer.messages(), [](const std::string& text) {
				           return text.starts_with("Costs changed");
			           }) > 0;
			// LPA* applies every change: its last path is the cheapest on the final grid
			const std::vector<int>& path = tracer.path();
			if (!algorithm.walks) {
				long long reference =
				    referenceDistances(grid, grid.start(), false)[static_cast<size_t>(grid.goal())];
				check(path.empty() == (reference == INF_DISTANCE), name + ": a path exactly when one exists");
				check(path.empty() || pathCost(grid, path) == reference,
				      std::format("{}: final path cost {} vs Dijkstra {}", name, pathCost(grid, path),
				                  reference));
			} else if (!path.empty()) {
				check(path.front() == base.start() && path.back() == base.goal(),
				      name + ": the agent arrives");
			}
			// The events replay to the tracer's state and undo to the start
			GraphState start = GraphState::initial(base.nodeCount());
			GraphState state = start;
			for (const Event& event : events) {
				apply(state, event);
			}
			check(state == tracer.state(), name + ": replay gives the tracer's state");
			for (auto it = events.rbegin(); it != events.rend(); ++it) {
				undo(state, *it);
			}
			check(state == start, name + ": undoing all steps restores the start");
			// The same changes give the same run
			GraphTracer again(base.nodeCount());
			Grid gridAgain = base;
			std::vector<Event> eventsAgain = runWithChanges(algorithm, base, changes, again, gridAgain, name);
			check(eventsAgain.size() == events.size() && again.state() == tracer.state(),
			      name + ": the same changes give the same run");
		}
		check(changed > 60, std::format("{}: most rounds apply a change ({})", id, changed));
	}
}

// Expansions: Mark events to Visited on the pseudocode line that pops the queue
int expansions(const std::vector<Event>& events, std::size_t from = 0) {
	int count = 0;
	for (std::size_t i = from; i < events.size(); i++) {
		count += events[i].type == EventType::Mark &&
		         events[i].value == static_cast<long long>(NodeMark::Visited) && events[i].line == 2;
	}
	return count;
}

// LPA* reuses its work: after a small change at the end it re-expands fewer cells than a fresh
// search of the changed grid
void testRepairReusesWork() {
	const PathAlgorithm& lpa = *findPath("lpastar");
	Grid base(30, 20);
	base.setStartAndGoal(base.index(2, 10), base.index(27, 10));
	for (int y = 4; y < 17; y++) {
		base.setWeight(base.index(12, y), Grid::WALL);
	}
	GraphTracer first(base.nodeCount());
	Grid grid = base;
	std::vector<Event> plain = runWithChanges(lpa, base, {}, first, grid, "lpa plain");
	// Block the path near the goal
	std::vector<CostChange> changes{{plain.size(), {}}};
	for (int y = 8; y <= 12; y++) {
		changes[0].cells.push_back({base.index(22, y), Grid::WALL});
	}
	GraphTracer repaired(base.nodeCount());
	std::vector<Event> events = runWithChanges(lpa, base, changes, repaired, grid, "lpa repair");
	check(events.size() > plain.size(), "the change is applied after the first path");
	int repairWork = expansions(events, plain.size());
	GraphTracer fresh(base.nodeCount());
	Grid changedGrid = grid;
	std::vector<Event> freshEvents = runWithChanges(lpa, changedGrid, {}, fresh, grid, "lpa fresh");
	int freshWork = expansions(freshEvents);
	check(repairWork > 0 && repairWork < freshWork,
	      std::format("LPA* repair re-expands fewer cells ({}) than a fresh search ({})", repairWork,
	                  freshWork));
	check(pathCost(grid, repaired.path()) == pathCost(grid, fresh.path()), "repaired path = fresh path cost");
}

// Parity of dynamic runs with the web version (the parity test only runs static ones): a fixed grid
// and fixed changes give the same number of events and the same hash as in paths.spec.ts
void testDynamicParity() {
	for (auto [id, count, hash] :
	     {std::tuple{"lpastar", 952, 0x367bd1dcu}, std::tuple{"dstar_lite", 1757, 0x5347dc2eu}}) {
		Grid base(20, 14);
		generateMaze(base, MazeKind::RandomWeights, 7);
		std::vector<CostChange> changes{{40, {}}, {300, {{base.index(10, 6), 1}, {base.index(14, 7), 9}}}};
		for (int y = 2; y <= 11; y++) {
			changes[0].cells.push_back({base.index(10, y), Grid::WALL});
		}
		GraphTracer tracer(base.nodeCount());
		Grid grid = base;
		std::vector<Event> events = runWithChanges(*findPath(id), base, changes, tracer, grid, id);
		// FNV-1a over the type, line and nodes of each event
		std::uint32_t h = 2166136261u;
		for (const Event& event : events) {
			for (int x : {static_cast<int>(event.type), static_cast<int>(event.line), event.a, event.b}) {
				h = (h ^ static_cast<std::uint32_t>(x)) * 16777619u;
			}
		}
		check(std::ranges::count_if(
		          tracer.messages(),
		          [](const std::string& text) { return text.starts_with("Costs changed"); }) == 2,
		      std::format("{}: both changes are applied", id));
		check(static_cast<int>(events.size()) == count && h == hash,
		      std::format("{}: {} events, hash {:08x} (as in paths.spec.ts)", id, events.size(), h));
	}
}

// Distances from every cell to the goal: Dijkstra from the goal along the moves backwards
std::vector<long long> distancesToGoal(const Grid& grid) {
	std::vector<long long> dist(static_cast<size_t>(grid.nodeCount()), INF_DISTANCE);
	using Entry = std::pair<long long, int>;
	std::priority_queue<Entry, std::vector<Entry>, std::greater<>> queue;
	dist[static_cast<size_t>(grid.goal())] = 0;
	queue.emplace(0, grid.goal());
	std::vector<Arc> arcs;
	while (!queue.empty()) {
		auto [d, u] = queue.top();
		queue.pop();
		if (d != dist[static_cast<size_t>(u)]) {
			continue;
		}
		grid.predecessors(u, arcs);
		for (const Arc& arc : arcs) {
			if (d + arc.cost < dist[static_cast<size_t>(arc.to)]) {
				dist[static_cast<size_t>(arc.to)] = d + arc.cost;
				queue.emplace(d + arc.cost, arc.to);
			}
		}
	}
	return dist;
}

// Which heuristic is admissible (and consistent) where: Manhattan overestimates a diagonal step
bool admissible(Heuristic heuristic, bool diagonal) {
	return heuristic != Heuristic::Manhattan || !diagonal;
}

// The heuristics never overestimate where claimed and are consistent there; A* and bidirectional A*
// with them find the cheapest path, and weighted A* stays within w times it
void testHeuristics() {
	check(std::size(ALL_HEURISTICS) == 6, "6 heuristics");
	for (Heuristic heuristic : ALL_HEURISTICS) {
		Heuristic back = Heuristic::Zero;
		check(heuristicFromId(heuristicId(heuristic), back) && back == heuristic &&
		          !heuristicName(heuristic).empty(),
		      std::format("{}: id round trip", heuristicId(heuristic)));
	}
	Heuristic unknown = Heuristic::Octile;
	check(!heuristicFromId("nope", unknown) && unknown == Heuristic::Octile,
	      "unknown heuristic ids are refused");
	// Exact values on a 9x7 grid from (1, 1) to (7, 4): dx = 6, dy = 3
	Grid open(9, 7);
	open.setStartAndGoal(open.index(1, 1), open.index(7, 4));
	SearchProblem problem{open, &open, open.start(), open.goal()};
	auto valueOf = [&](Heuristic heuristic) {
		problem.heuristic = heuristic;
		return estimate(problem, open.start(), open.goal());
	};
	check(valueOf(Heuristic::Default) == 72 && valueOf(Heuristic::Octile) == 72 &&
	          valueOf(Heuristic::Manhattan) == 90 && valueOf(Heuristic::Chebyshev) == 60 &&
	          valueOf(Heuristic::Euclidean) == 66 && valueOf(Heuristic::Zero) == 0,
	      "heuristic values for dx = 6, dy = 3");
	open.setDiagonal(false);
	check(valueOf(Heuristic::Default) == 90, "default = Manhattan without diagonal moves");

	Rng rng(606);
	const PathAlgorithm& astar = *findPath("astar");
	const PathAlgorithm& bidirectional = *findPath("bidirectional_astar");
	const PathAlgorithm& weighted = *findPath("weighted_astar");
	bool estimatesOk = true;
	bool consistentOk = true;
	for (int round = 0; round < 60; round++) {
		bool diagonal = round % 2 == 0;
		Grid grid = randomGrid(rng.uniform(3, 16), rng.uniform(3, 12), 0.1 * rng.uniform(0, 4),
		                       round % 3 == 1, diagonal, rng);
		std::vector<long long> toGoal = distancesToGoal(grid);
		std::vector<Arc> arcs;
		for (Heuristic heuristic : ALL_HEURISTICS) {
			std::string name = std::format("{} round {} ({})", heuristicId(heuristic), round,
			                               diagonal ? "diagonal" : "4-way");
			SearchProblem p{grid, &grid, grid.start(), grid.goal()};
			p.heuristic = heuristic;
			if (admissible(heuristic, diagonal)) {
				for (int cell = 0; cell < grid.nodeCount(); cell++) {
					estimatesOk =
					    estimatesOk && estimate(p, cell, grid.goal()) <= toGoal[static_cast<size_t>(cell)];
					grid.neighbors(cell, arcs);
					for (const Arc& arc : arcs) {
						consistentOk = consistentOk && estimate(p, cell, grid.goal()) <=
						                                   arc.cost + estimate(p, arc.to, grid.goal());
					}
				}
				testSearch(astar, grid, "astar " + name, heuristic);
				testSearch(bidirectional, grid, "bidirectional_astar " + name, heuristic);
			}
			for (int tenths = 10; tenths <= 50; tenths += 5) {
				if (admissible(heuristic, diagonal) && heuristic != Heuristic::Zero) {
					testSearch(weighted, grid, std::format("weighted_astar w={} {}", tenths / 10.0, name),
					           heuristic, tenths);
				}
			}
		}
	}
	check(estimatesOk, "admissible heuristics never overestimate the cost to the goal");
	check(consistentOk, "admissible heuristics are consistent: h(u) <= w(u, v) + h(v)");

	// A* with Manhattan on a 4-connected grid = Dijkstra; with Zero it expands like Dijkstra
	Grid grid(20, 14);
	grid.setDiagonal(false);
	generateMaze(grid, MazeKind::RandomWeights, 9);
	SearchProblem p{grid, &grid, grid.start(), grid.goal()};
	p.heuristic = Heuristic::Manhattan;
	GraphTracer a(grid.nodeCount());
	for ([[maybe_unused]] const Event& event : astar.run(a, p)) {
	}
	GraphTracer d(grid.nodeCount());
	for ([[maybe_unused]] const Event& event : findPath("dijkstra")->run(d, p)) {
	}
	check(pathCost(grid, a.path()) == pathCost(grid, d.path()) && !a.path().empty(),
	      "A* with Manhattan on a 4-connected grid: Dijkstra's cost");
	check(a.state().visited <= d.state().visited, "A* with Manhattan visits no more cells than Dijkstra");
}

// Theta*'s lines of sight: symmetric, never through walls or cut corners; a neighbour's segment costs
// the move
void testLineOfSight() {
	Grid grid(5, 5);
	grid.setWeight(grid.index(2, 2), Grid::WALL);
	check(!lineOfSight(grid, grid.index(0, 2), grid.index(4, 2)), "a wall blocks the line");
	check(lineOfSight(grid, grid.index(0, 0), grid.index(4, 1)), "a shallow line passes above the wall");
	check(!lineOfSight(grid, grid.index(0, 0), grid.index(4, 4)), "the diagonal through the wall is blocked");
	grid.setWeight(grid.index(2, 2), 1);
	grid.setWeight(grid.index(1, 0), Grid::WALL);
	check(!lineOfSight(grid, grid.index(0, 0), grid.index(1, 1)), "no line through a cut corner");
	check(segmentCost(grid, grid.index(0, 1), grid.index(4, 3)) == 45, "length ceil(10 sqrt 20) = 45");
	check(segmentCost(grid, grid.index(0, 1), grid.index(3, 4)) == 42, "a diagonal line costs 14 a cell");

	Rng rng(88);
	bool symmetric = true;
	bool neighbours = true;
	std::vector<Arc> arcs;
	for (int round = 0; round < 40; round++) {
		Grid g = randomGrid(rng.uniform(2, 12), rng.uniform(2, 10), 0.3, true, round % 2 == 0, rng);
		for (int a = 0; a < g.nodeCount(); a++) {
			if (g.isWall(a)) {
				continue;
			}
			for (int b = 0; b < g.nodeCount(); b++) {
				symmetric = symmetric && (g.isWall(b) || lineOfSight(g, a, b) == lineOfSight(g, b, a));
			}
			g.neighbors(a, arcs);
			for (const Arc& arc : arcs) {
				neighbours = neighbours && lineOfSight(g, a, arc.to) && segmentCost(g, a, arc.to) == arc.cost;
			}
		}
	}
	check(symmetric, "a sees b exactly when b sees a");
	check(neighbours, "every move has a line of sight and its segment costs the move");
}

// The path along the only way from the start to the goal of a perfect maze
std::vector<int> bfsPath(const Grid& grid) {
	std::vector<int> parent(static_cast<size_t>(grid.nodeCount()), -2);
	std::deque<int> queue{grid.start()};
	parent[static_cast<size_t>(grid.start())] = -1;
	std::vector<Arc> arcs;
	while (!queue.empty()) {
		int u = queue.front();
		queue.pop_front();
		grid.neighbors(u, arcs);
		for (const Arc& arc : arcs) {
			if (parent[static_cast<size_t>(arc.to)] == -2) {
				parent[static_cast<size_t>(arc.to)] = u;
				queue.push_back(arc.to);
			}
		}
	}
	std::vector<int> path;
	if (parent[static_cast<size_t>(grid.goal())] == -2) {
		return path;
	}
	for (int v = grid.goal(); v != -1; v = parent[static_cast<size_t>(v)]) {
		path.push_back(v);
	}
	std::ranges::reverse(path);
	return path;
}

std::vector<int> runPath(const PathAlgorithm& algorithm, const Grid& grid,
                         std::vector<std::string>* messages) {
	SearchProblem problem{grid, &grid, grid.start(), grid.goal()};
	GraphTracer tracer(grid.nodeCount());
	for ([[maybe_unused]] const Event& event : algorithm.run(tracer, problem)) {
	}
	if (messages) {
		*messages = tracer.messages();
	}
	return tracer.path();
}

// Wall followers and dead-end filling solve every perfect maze with the only path there is; on
// mazes with loops the wall followers may go in circles and say so
void testMazeSolvers() {
	int perfect = 0;
	int circles = 0;
	for (MazeKind kind : ALL_MAZES) {
		for (std::uint64_t seed : {1u, 2u, 3u, 4u}) {
			for (bool diagonal : {false, true}) {
				Grid grid(23 + static_cast<int>(seed), 15);
				generateMaze(grid, kind, seed);
				grid.setDiagonal(diagonal);
				std::string name =
				    std::format("{} seed {}{}", mazeName(kind), seed, diagonal ? " diagonal" : "");
				std::vector<int> expected = bfsPath(grid);
				for (std::string_view id :
				     {"wall_follower_left", "wall_follower_right", "dead_end_filling"}) {
					std::vector<std::string> messages;
					std::vector<int> path = runPath(*findGridAlgorithm(id), grid, &messages);
					if (mazeIsPerfect(kind)) {
						check(path == expected, std::format("{} on {}: the maze's only path", id, name));
						perfect++;
					} else if (path.empty() && id != "dead_end_filling" && !expected.empty()) {
						check(!messages.empty() && (messages.back().starts_with("Going in circles") ||
						                            messages.back().starts_with("Walled in")),
						      std::format("{} on {}: says why it stopped", id, name));
						circles++;
					}
				}
			}
		}
	}
	check(perfect > 100, std::format("many perfect mazes solved ({})", perfect));
	check(circles > 0, std::format("a wall follower goes in circles on some imperfect grids ({})", circles));

	// An open grid: no wall near the start to follow, so it circles at once
	Grid open(12, 9);
	std::vector<std::string> messages;
	check(runPath(*findGridAlgorithm("wall_follower_left"), open, &messages).empty() && !messages.empty() &&
	          messages.back().starts_with("Going in circles"),
	      "wall follower on an open grid: going in circles");
	// Beam search: an open grid works; on grids with walls it sometimes loses every way to the goal
	check(!runPath(*findGridAlgorithm("beam"), open, nullptr).empty(), "beam search crosses an open grid");
	Rng rng(515);
	int failed = 0;
	for (int round = 0; round < 200; round++) {
		Grid grid = randomGrid(rng.uniform(8, 20), rng.uniform(6, 14), 0.35, false, round % 2 == 0, rng);
		bool reachable = !bfsPath(grid).empty();
		std::vector<int> path = runPath(*findGridAlgorithm("beam"), grid, &messages);
		if (reachable && path.empty()) {
			failed++;
			check(messages.back().starts_with("Beam search failed"), "beam search says that it failed");
		}
	}
	check(failed > 0,
	      std::format("beam search is not complete: it failed {} times with a path there", failed));
}

// The grid tab's registry: the path searches plus the extras, each family in one block
void testGridRegistry() {
	auto all = gridAlgorithms();
	check(all.size() == pathAlgorithms().size() + 7,
	      std::format("the grid tab lists {} algorithms", all.size()));
	bool grouped = true;
	for (std::size_t i = 0; i < all.size(); i++) {
		for (std::size_t j = i + 2; j < all.size(); j++) {
			// A family that comes back after another one would be split in the list
			grouped = grouped && !(all[i].family == all[j].family && all[j - 1].family != all[i].family);
		}
		check(findGridAlgorithm(all[i].id) == &all[i], std::string(all[i].id) + ": findGridAlgorithm");
		check(!findPath(all[i].id) || findPath(all[i].id)->id == all[i].id,
		      std::string(all[i].id) + ": same id");
	}
	check(grouped, "every family is one block in the grid tab's list");
	for (std::string_view id : {"beam", "wall_follower_left", "wall_follower_right", "grid_prim",
	                            "grid_kruskal", "grid_boruvka", "grid_components"}) {
		check(findGridAlgorithm(id) && !findPath(id),
		      std::format("{}: in the grid tab only (not raced)", id));
	}
	check(findPath("theta_star") && findPath("bidirectional_astar") && findPath("dead_end_filling"),
	      "Theta*, bidirectional A* and dead-end filling are path searches");
}

} // namespace

int main() {
	check(pathAlgorithms().size() == 16, "registry lists the 16 path searches");
	testGridRegistry();
	testSearches();
	testHeuristics();
	testLineOfSight();
	testMazeSolvers();
	testDynamicSearches();
	testRepairReusesWork();
	testDynamicParity();
	testJumpPointSearchMore();
	testMazes();
	return test::report("path_test");
}
