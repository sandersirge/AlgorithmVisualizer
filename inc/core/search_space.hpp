#pragma once

#include <vector>

// A move from one node to another and what it costs
struct Arc {
	int to;
	long long cost;
	int edge = -1; // the graph's edge id (graphs only), so the view can highlight it
};

// What a path search needs to know about a grid or a graph. Path algorithms are written against
// this interface, so the grid view and the graph view share them.
class SearchSpace {
public:
	virtual ~SearchSpace() = default;

	virtual int nodeCount() const = 0;
	// Replaces out with the moves leaving node u
	virtual void neighbors(int u, std::vector<Arc>& out) const = 0;
	// The moves arriving at node u (bidirectional search walks them backwards). Same as
	// neighbors() for undirected graphs and grids.
	virtual void predecessors(int u, std::vector<Arc>& out) const { neighbors(u, out); }
	// A lower bound for the cost from u to goal (admissible and consistent); 0 if unknown
	virtual long long heuristic(int u, int goal) const = 0;
};

class Grid;

// One search: where from, where to, and on what
struct SearchProblem {
	const SearchSpace& space;
	const Grid* grid = nullptr; // set for grid searches (jump point search needs the grid itself)
	int start = 0;
	int goal = 0;
};
