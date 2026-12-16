#pragma once

#include "core/call_stack.hpp"
#include "core/event.hpp"

#include <cstdint>
#include <limits>
#include <vector>

// What a node looks like in the grid and graph views
enum class NodeMark : std::uint8_t {
	Unseen,
	Frontier,  // in the queue / open set (or on the current IDA* path, or on Tarjan's stack)
	Visited,   // expanded / closed
	Path,      // on the found path
	FrontierB, // bidirectional search: frontier of the search from the goal
	VisitedB,  // bidirectional search: expanded from the goal
	Scanned,   // jump point search: passed over while jumping
};

// What an edge looks like in the graph view
enum class EdgeMark : std::uint8_t {
	None,
	Candidate, // waiting in a queue (Prim) or being looked at
	Tree,      // part of the result (spanning tree, used by the topological order)
	Rejected,  // looked at and dropped (would close a cycle)
	Cut,       // crosses the minimum cut (maximum flow)
};

inline constexpr long long INF_DISTANCE = std::numeric_limits<long long>::max() / 4;
// Labels and matrix entries use INF_DISTANCE for "nothing" / "unreachable"
inline constexpr long long NO_LABEL = INF_DISTANCE;

// Visual state of a graph algorithm: per node a mark, distance, parent, label and group; per edge
// a mark and a label (the flow); and for all-pairs algorithms a distance matrix
struct GraphState {
	std::vector<NodeMark> marks;
	std::vector<long long> distance;
	std::vector<int> parent;
	std::vector<long long> label;
	std::vector<int> group; // -1 = none
	std::vector<EdgeMark> edgeMarks;
	std::vector<long long> edgeLabel; // NO_LABEL = none
	int matrixSize = 0;
	std::vector<long long> matrix; // row-major, matrixSize x matrixSize
	// The first step of the best known path from row to column (-1 = none yet), for path queries
	std::vector<int> next;
	std::vector<Frame> frames; // the call stack of recursive algorithms (IDA*, Tarjan), outermost first
	// Maze generation runs: every grid cell's weight (0 = wall), changed by CellWeight; empty otherwise
	std::vector<std::uint8_t> cells;

	long long visited = 0;  // Mark events to Visited / VisitedB
	long long reached = 0;  // Reach events (discoveries and distance improvements)
	long long accepted = 0; // edges marked Tree
	long long matrixWrites = 0;
	long long calls = 0; // Call events

	static GraphState initial(int nodes, int edges = 0, bool matrix = false);

	long long matrixAt(int row, int column) const {
		return matrix[static_cast<size_t>(row) * static_cast<size_t>(matrixSize) +
		              static_cast<size_t>(column)];
	}

	int nextAt(int row, int column) const {
		return next[static_cast<size_t>(row) * static_cast<size_t>(matrixSize) + static_cast<size_t>(column)];
	}

	bool operator==(const GraphState&) const = default;
};

// The best known path from `from` to `to` in an all-pairs state, by following the next-hop matrix:
// from, ..., to. Empty when there is none (yet), or when the hops loop (a negative cycle).
std::vector<int> matrixPath(const GraphState& state, int from, int to);

void apply(GraphState& state, const Event& event);
void undo(GraphState& state, const Event& event);
