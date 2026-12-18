#pragma once

#include "core/graph.hpp"

#include <string>
#include <string_view>
#include <vector>

// Graphs as text, one edge per line: "A B 4" or "1 2 4" (from, to, an optional weight, default 1).
// Nodes are names (A..Z, AA, ...; any letter case) or numbers counted from 1 (1 = A). Other lines:
// "directed" or "undirected", "start A", "goal J", a lone node "K" (a node without edges). '#' starts
// a comment; values may also be separated by commas. The same format as the web version
// (web/src/app/core/edge-list.ts).

inline constexpr long long MAX_LIST_WEIGHT = 999'999;

struct EdgeListError {
	int line; // counted from 1; 0 = the whole text
	std::string message;
};

struct EdgeList {
	Graph graph; // the lines that could be read, with positions from the force-directed layout
	std::vector<EdgeListError> errors;
};

// directed: unless a "directed" or "undirected" line says otherwise. Start and goal default to the
// first and the last node.
EdgeList parseEdgeList(std::string_view text, bool directed);

// The graph in the format above (direction, start, goal, the edges in order, then nodes without edges);
// parsing it gives the same graph except for the positions
std::string formatEdgeList(const Graph& graph);
