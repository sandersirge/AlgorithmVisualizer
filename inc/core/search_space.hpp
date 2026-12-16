#pragma once

#include <cstddef>
#include <cstdint>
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

// The estimate the informed searches use (SearchProblem::heuristic). Default is the space's own:
// octile distance on grids with diagonal moves, Manhattan without, straight-line on graphs. The others
// measure on the grid's cells (SearchProblem::grid); graphs keep Default for them (Zero works anywhere).
enum class Heuristic : std::uint8_t { Default, Manhattan, Euclidean, Chebyshev, Octile, Zero };

// Dynamic pathfinding (LPA*, D* Lite): cells whose weight the user changed while the run played.
// The run applies a change at its first check (before an expansion, after a move) once it has
// emitted `at` events, so replaying the same changes gives the same events: the player can record,
// undo and seek a run with changes like any other.
struct CellChange {
	int cell;
	int weight; // Grid::WALL = 0, or 1..9
};
struct CostChange {
	std::size_t at; // the step (events emitted) at which the user made the change
	std::vector<CellChange> cells;
};

// One search: where from, where to, and on what
struct SearchProblem {
	const SearchSpace& space;
	const Grid* grid = nullptr; // set for grid searches (jump point search needs the grid itself)
	int start = 0;
	int goal = 0;
	// Dynamic runs only (PathAlgorithm::dynamic): the changes, ordered by `at`, and the grid they are
	// applied to. That grid is the run's own copy, the same object as space and grid. Null = static.
	const std::vector<CostChange>* changes = nullptr;
	Grid* editable = nullptr;
	Heuristic heuristic = Heuristic::Default;
	// Weighted A*: f = g + w h with w = weightTenths / 10 (10..50; integers keep both apps exact)
	int weightTenths = 20;
};
