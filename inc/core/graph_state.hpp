#pragma once

#include "core/event.hpp"

#include <cstdint>
#include <limits>
#include <vector>

// What a node looks like in the grid and graph views
enum class NodeMark : std::uint8_t {
	Unseen,
	Frontier,  // in the queue / open set (or on the current IDA* path)
	Visited,   // expanded / closed
	Path,      // on the found path
	FrontierB, // bidirectional search: frontier of the search from the goal
	VisitedB,  // bidirectional search: expanded from the goal
	Scanned,   // jump point search: passed over while jumping
};

inline constexpr long long INF_DISTANCE = std::numeric_limits<long long>::max() / 4;

// Visual state of a graph search: one mark, distance and parent per node
struct GraphState {
	std::vector<NodeMark> marks;
	std::vector<long long> distance;
	std::vector<int> parent;

	long long visited = 0; // Mark events to Visited / VisitedB
	long long reached = 0; // Reach events (discoveries and distance improvements)

	static GraphState initial(int nodes);

	bool operator==(const GraphState&) const = default;
};

void apply(GraphState& state, const Event& event);
void undo(GraphState& state, const Event& event);
