#pragma once

#include "core/grid.hpp"

#include <vector>

// An edge between two cells: a < b
struct GridEdge {
	int a;
	int b;
	long long weight;
};

// The grid's open cells as an undirected graph, for graph algorithms on the grid (spanning trees,
// components): an edge joins every two cells one move connects (straight, and diagonal when the grid
// allows diagonal moves, never cutting a corner, as Grid::neighbors). Edge ids follow the cells in
// index order, each with its edges to the right, down, down-right and down-left. An edge weighs the
// move's cost averaged over both directions: 10 or 14 times the mean weight of its two cells (an
// integer, as 10 and 14 are even).
class GridGraph {
public:
	explicit GridGraph(const Grid& grid);

	int nodeCount() const { return static_cast<int>(incident_.size()); }
	int edgeCount() const { return static_cast<int>(edges_.size()); }
	int openCells() const { return openCells_; }
	const std::vector<GridEdge>& edges() const { return edges_; }
	const GridEdge& edge(int id) const { return edges_[static_cast<size_t>(id)]; }
	// The edges at a cell, by id
	const std::vector<int>& incident(int cell) const { return incident_[static_cast<size_t>(cell)]; }
	// The other end of an edge
	int other(int id, int cell) const {
		const GridEdge& e = edge(id);
		return e.a == cell ? e.b : e.a;
	}

private:
	std::vector<GridEdge> edges_;
	std::vector<std::vector<int>> incident_;
	int openCells_ = 0;
};
