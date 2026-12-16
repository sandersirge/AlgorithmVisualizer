#pragma once

#include "core/call_stack.hpp"
#include "core/event.hpp"
#include "core/generator.hpp"
#include "core/graph_tracer.hpp"
#include "core/search_space.hpp"

#include <span>
#include <string_view>
#include <vector>

// What kind of path an algorithm guarantees
enum class Optimality {
	Cost, // the cheapest path (weights count)
	Hops, // the path with the fewest steps (weights are ignored)
	None, // some path, not necessarily a short one
};

// Everything the app shows about a path search algorithm, and the algorithm itself
struct PathAlgorithm {
	std::string_view id;
	std::string_view name;
	std::string_view family;
	std::string_view description;
	std::vector<std::string_view> pseudocode;
	std::string_view time; // complexity, V = nodes, E = edges
	std::string_view space;
	Optimality optimality = Optimality::None;
	bool usesHeuristic = false;
	bool gridOnly = false;        // needs SearchProblem::grid (jump point search)
	bool ignoresWeights = false;  // treats every move as cost 1 step (BFS, JPS)
	bool negativeWeights = false; // correct with negative edge weights (Bellman-Ford)
	// Repairs its result when cell costs change during the run (SearchProblem::changes): LPA*, D* Lite
	bool dynamic = false;
	// Walks an agent along the path, replanning when its way gets blocked (D* Lite). The agent's cell
	// is node group 1, the cells it walked group 0.
	bool walks = false;
	// What one coarse step is ("expansion", "round", ...): the run marks where each starts
	// (Event::begins). Empty = no coarse steps.
	std::string_view stepUnit = {};
	// The recursive functions whose calls the run pushes and pops (Frame::kind indexes this list);
	// empty = no call stack panel
	std::vector<CallSignature> calls = {};
	Generator<Event> (*run)(GraphTracer&, const SearchProblem&) = nullptr;
};

// The single-pair path searches (grid and graph views)
std::span<const PathAlgorithm> pathAlgorithms();
const PathAlgorithm* findPath(std::string_view id);
