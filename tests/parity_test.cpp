// Parity between the desktop app and the web version (web/): every algorithm runs on fixed inputs,
// and the events of each run are hashed. The hashes are kept in web/src/app/core/parity-fixture.ts;
// this test checks the C++ runs against that file, and web/src/app/core/parity.spec.ts checks the
// TypeScript runs against the same file. So a change on either side that alters what an algorithm
// does fails one of the two until both agree again.
//
//   parity_test FIXTURE           compare with the fixture (the ctest run)
//   parity_test FIXTURE --write   write the fixture from the C++ runs
#include "check.hpp"
#include "core/edge_list.hpp"
#include "core/graph.hpp"
#include "core/graph_algorithms.hpp"
#include "core/graph_state.hpp"
#include "core/graph_tracer.hpp"
#include "core/grid.hpp"
#include "core/grid_graph.hpp"
#include "core/mazes.hpp"
#include "core/paths.hpp"
#include "core/random.hpp"
#include "core/sort_tracer.hpp"
#include "core/sorts.hpp"
#include "core/structures.hpp"

#include <cstdint>
#include <format>
#include <fstream>
#include <iostream>
#include <map>
#include <sstream>
#include <string>
#include <utility>
#include <vector>

using test::check;

namespace {

// Runs longer than this are hashed up to here (bogo sort)
constexpr long long MAX_EVENTS = 200'000;
// Distances at or above this are "infinite" (the web version uses Infinity)
constexpr long long INFINITE = INF_DISTANCE / 2;
constexpr std::int64_t INFINITE_MARK = 1'000'000'007;

// FNV-1a over 32-bit words, the same in parity.spec.ts
struct Hash {
	std::uint32_t value = 2166136261u;
	void add(std::int64_t x) {
		if (x >= INFINITE) {
			x = INFINITE_MARK;
		} else if (x <= -INFINITE) {
			x = -INFINITE_MARK;
		}
		auto low = static_cast<std::uint32_t>(static_cast<std::uint64_t>(x) & 0xffffffffu);
		auto high = static_cast<std::uint32_t>(static_cast<std::uint64_t>(x >> 32) & 0xffffffffu);
		for (std::uint32_t word : {low, high}) {
			for (int k = 0; k < 4; k++) {
				value ^= (word >> (8 * k)) & 0xffu;
				value *= 16777619u;
			}
		}
	}
	void add(const Event& e) {
		add(static_cast<int>(e.type));
		add(e.flags);
		add(e.begins ? 1 : 0);
		add(e.line);
		add(e.a);
		add(e.b);
		add(e.c);
		add(e.value);
		// Range packs both previous bounds into old; the web version keeps them apart
		add(e.type == EventType::Range ? 0 : e.old);
	}
};

std::string summary(Generator<Event> run) {
	Hash hash;
	long long count = 0;
	for (const Event& e : run) {
		hash.add(e);
		if (++count >= MAX_EVENTS) {
			break;
		}
	}
	return std::format("{} {:08x}", count, hash.value);
}

// Every run: "name" -> "events hash"
std::map<std::string, std::string> runAll() {
	std::map<std::string, std::string> result;
	const char* orders[] = {"random", "nearly", "reversed", "few", "sorted"};
	for (const SortAlgorithm& algorithm : sortAlgorithms()) {
		for (std::size_t d = 0; d < std::size(ALL_DISTRIBUTIONS); d++) {
			int size = std::min(16, algorithm.maxSize);
			SortTracer tracer(makeData(size, ALL_DISTRIBUTIONS[d], 3));
			result[std::format("sort {} {}", algorithm.id, orders[d])] = summary(algorithm.run(tracer));
		}
	}
	for (std::size_t m = 0; m < std::size(ALL_MAZES); m++) {
		for (bool diagonal : {true, false}) {
			Grid grid(15, 11);
			grid.setDiagonal(diagonal);
			generateMaze(grid, ALL_MAZES[m], 5);
			for (const PathAlgorithm& algorithm : pathAlgorithms()) {
				GraphTracer tracer(grid.nodeCount());
				SearchProblem problem{grid, &grid, grid.start(), grid.goal()};
				result[std::format("grid {} maze{} {}", algorithm.id, m,
				                   diagonal ? "diagonal" : "straight")] =
				    summary(algorithm.run(tracer, problem));
			}
		}
	}
	for (std::size_t p = 0; p < std::size(ALL_PRESETS); p++) {
		for (bool directed : {false, true}) {
			Graph graph = makeGraph(ALL_PRESETS[p], 8, directed, 2);
			std::string where = std::format("preset{} {}", p, graph.directed() ? "directed" : "undirected");
			for (const PathAlgorithm& algorithm : pathAlgorithms()) {
				if (algorithm.gridOnly) {
					continue;
				}
				GraphTracer tracer(graph.nodeCount(), graph.edgeCount(), false);
				SearchProblem problem{graph, nullptr, graph.start(), graph.goal()};
				result[std::format("graph {} {}", algorithm.id, where)] =
				    summary(algorithm.run(tracer, problem));
			}
			for (const GraphAlgorithm& algorithm : graphAlgorithms()) {
				GraphTracer tracer(graph.nodeCount(), graph.edgeCount(), algorithm.usesMatrix);
				result[std::format("graph {} {}", algorithm.id, where)] =
				    summary(algorithm.run(tracer, graph));
			}
		}
	}
	// Maze generation runs (watched in the grid tab)
	for (MazeKind kind : ALL_MAZES) {
		for (auto [width, height] : {std::pair{15, 11}, std::pair{20, 13}}) {
			Grid grid(width, height);
			prepareMaze(grid, kind);
			MazeTracer tracer(grid);
			result[std::format("maze {} {}x{}", mazeInfo(kind).id, width, height)] =
			    summary(mazeRun(tracer, grid, kind, 5));
		}
	}
	// The grid tab's options and extras: every heuristic for A* and bidirectional A*, more weights for
	// weighted A*, and what only the grid tab offers (beam search, wall followers, graph algorithms on
	// the cells)
	for (auto [kind, label] :
	     {std::pair{MazeKind::RecursiveBacktracker, "backtracker"}, std::pair{MazeKind::RandomWalls, "walls"},
	      std::pair{MazeKind::RandomWeights, "weights"}}) {
		for (bool diagonal : {true, false}) {
			Grid grid(15, 11);
			grid.setDiagonal(diagonal);
			generateMaze(grid, kind, 5);
			std::string where = std::format("{} {}", label, diagonal ? "diagonal" : "straight");
			auto run = [&](const PathAlgorithm& algorithm, Heuristic heuristic, int tenths) {
				GridGraph cells(grid);
				GraphTracer tracer(grid.nodeCount(), algorithm.cellGraph ? cells.edgeCount() : 0);
				SearchProblem problem{grid, &grid, grid.start(), grid.goal()};
				problem.heuristic = heuristic;
				problem.weightTenths = tenths;
				return summary(algorithm.run(tracer, problem));
			};
			for (Heuristic heuristic : ALL_HEURISTICS) {
				for (const char* id : {"astar", "bidirectional_astar"}) {
					result[std::format("grid {} h={} {}", id, heuristicId(heuristic), where)] =
					    run(*findPath(id), heuristic, 20);
				}
			}
			for (int tenths : {10, 15, 35, 50}) {
				result[std::format("grid weighted_astar w={} {}", tenths, where)] =
				    run(*findPath("weighted_astar"), Heuristic::Default, tenths);
			}
			for (const PathAlgorithm& algorithm : gridAlgorithms()) {
				if (!findPath(algorithm.id)) {
					result[std::format("grid {} {}", algorithm.id, where)] =
					    run(algorithm, Heuristic::Default, 20);
				}
			}
		}
	}
	// Data structures: random operation lists of three sizes
	for (const DataStructure& structure : dataStructures()) {
		for (int size : {6, 16, 24}) {
			StructureTracer tracer;
			std::vector<Operation> ops = randomOperations(structure.kind, size, 3);
			result[std::format("structure {} size{}", structure.id, size)] =
			    summary(structure.run(tracer, ops));
		}
	}
	// Bigger graphs: 60 and 49 nodes, and an imported edge list with its force-directed layout (A*
	// reads the positions, so the layouts must agree too)
	std::string list = "start A\ngoal M\n";
	for (int i = 0; i < 24; i++) {
		list += std::format("{} {} {}\n", Graph::nodeName(i), Graph::nodeName((i + 1) % 24), 1 + i * 7 % 5);
		if (i % 3 == 0) {
			list += std::format("{} {} {}\n", i + 1, (i + 9) % 24 + 1, 3 + i % 4);
		}
	}
	Graph large = makeGraph(GraphPreset::LargeRandom, 60, false, 3);
	Graph mesh = makeGraph(GraphPreset::GridMesh, 49, true, 3);
	Graph imported = parseEdgeList(list, false).graph;
	for (auto [label, graph] :
	     {std::pair{"large60", &large}, std::pair{"mesh49", &mesh}, std::pair{"imported", &imported}}) {
		for (const char* id : {"dijkstra", "astar", "bfs"}) {
			GraphTracer tracer(graph->nodeCount(), graph->edgeCount(), false);
			SearchProblem problem{*graph, nullptr, graph->start(), graph->goal()};
			result[std::format("big {} {}", label, id)] = summary(findPath(id)->run(tracer, problem));
		}
		for (const char* id : {"kruskal", "prim", "tarjan", "floyd_warshall"}) {
			const GraphAlgorithm& algorithm = *findGraphAlgorithm(id);
			GraphTracer tracer(graph->nodeCount(), graph->edgeCount(), algorithm.usesMatrix);
			result[std::format("big {} {}", label, id)] = summary(algorithm.run(tracer, *graph));
		}
	}
	return result;
}

// The fixture is a TypeScript file with one "name: events hash" line per run between backticks
std::map<std::string, std::string> readFixture(const std::string& file) {
	std::ifstream in(file);
	std::map<std::string, std::string> result;
	std::string line;
	bool inside = false;
	while (std::getline(in, line)) {
		if (!line.empty() && line.back() == '\r') {
			line.pop_back();
		}
		if (line.find('`') != std::string::npos) {
			inside = !inside;
			continue;
		}
		std::size_t colon = line.find(": ");
		if (inside && colon != std::string::npos) {
			result[line.substr(0, colon)] = line.substr(colon + 2);
		}
	}
	return result;
}

bool writeFixture(const std::string& file, const std::map<std::string, std::string>& runs) {
	std::ofstream out(file, std::ios::binary);
	out << "// Generated by tests/parity_test.cpp (parity_test <this file> --write): the number of events\n"
	       "// and an FNV-1a hash of them for every algorithm on fixed inputs, from the desktop app.\n"
	       "// parity.spec.ts checks that the web version produces the same events.\n"
	       "export const PARITY_FIXTURE = `\n";
	for (const auto& [name, value] : runs) {
		out << name << ": " << value << '\n';
	}
	out << "`;\n";
	return out.good();
}

} // namespace

int main(int argc, char* argv[]) {
	if (argc < 2) {
		std::cerr << "usage: parity_test FIXTURE [--write]\n";
		return 2;
	}
	std::string file = argv[1];
	std::map<std::string, std::string> runs = runAll();
	if (argc > 2 && std::string(argv[2]) == "--write") {
		bool ok = writeFixture(file, runs);
		std::cout << "wrote " << runs.size() << " runs to " << file << '\n';
		return ok ? 0 : 1;
	}
	std::map<std::string, std::string> fixture = readFixture(file);
	check(fixture.size() == runs.size(),
	      std::format("the fixture has {} runs, the app {} (regenerate it with --write)", fixture.size(),
	                  runs.size()));
	for (const auto& [name, value] : runs) {
		auto it = fixture.find(name);
		check(
		    it != fixture.end() && it->second == value,
		    std::format("{}: app {}, fixture {}", name, value, it == fixture.end() ? "missing" : it->second));
	}
	return test::report("parity_test");
}
