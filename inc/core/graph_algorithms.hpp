#pragma once

#include "core/call_stack.hpp"
#include "core/event.hpp"
#include "core/generator.hpp"
#include "core/graph.hpp"
#include "core/graph_tracer.hpp"

#include <span>
#include <string_view>
#include <vector>

// What kind of graph an algorithm is meant for
enum class GraphKind {
	Any,
	Undirected, // spanning trees: a directed graph's edges are treated as undirected
	Directed,   // topological sort: refuses undirected graphs
};

// Graph algorithms that are not single-pair path searches: all-pairs shortest paths, minimum
// spanning trees, topological sort, strongly connected components
struct GraphAlgorithm {
	std::string_view id;
	std::string_view name;
	std::string_view family;
	std::string_view description;
	std::vector<std::string_view> pseudocode;
	std::string_view time;
	std::string_view space;
	GraphKind kind = GraphKind::Any;
	bool negativeWeights = true; // gives correct results with negative weights
	bool usesMatrix = false;     // fills the all-pairs distance matrix
	std::string_view distanceName =
	    {};                          // what a node's distance shows (e.g. "order", "index"), empty = nothing
	std::string_view labelName = {}; // what a node's label shows (e.g. "in", "low", "h"), empty = nothing
	// What one coarse step is ("edge", "round", ...): the run marks where each starts (Event::begins).
	// Empty = no coarse steps.
	std::string_view stepUnit = {};
	// The recursive functions whose calls the run pushes and pops (Frame::kind indexes this list);
	// empty = no call stack panel
	std::vector<CallSignature> calls = {};
	Generator<Event> (*run)(GraphTracer&, const Graph&) = nullptr;
};

std::span<const GraphAlgorithm> graphAlgorithms();
const GraphAlgorithm* findGraphAlgorithm(std::string_view id);
