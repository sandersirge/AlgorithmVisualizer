#include "core/grid_graph.hpp"

GridGraph::GridGraph(const Grid& grid) : incident_(static_cast<size_t>(grid.nodeCount())) {
	static constexpr int STEPS[4][2] = {{1, 0}, {0, 1}, {1, 1}, {-1, 1}};
	for (int cell = 0; cell < grid.nodeCount(); cell++) {
		if (grid.isWall(cell)) {
			continue;
		}
		openCells_++;
		int x = grid.xOf(cell);
		int y = grid.yOf(cell);
		for (const auto& step : STEPS) {
			int nx = x + step[0];
			int ny = y + step[1];
			bool diagonal = step[0] != 0 && step[1] != 0;
			if (!grid.open(nx, ny) ||
			    (diagonal && !(grid.diagonal() && grid.open(nx, y) && grid.open(x, ny)))) {
				continue;
			}
			int to = grid.index(nx, ny);
			long long base = diagonal ? DIAGONAL_COST : STRAIGHT_COST;
			auto id = static_cast<int>(edges_.size());
			edges_.push_back({cell, to, base * (grid.weight(cell) + grid.weight(to)) / 2});
			incident_[static_cast<size_t>(cell)].push_back(id);
			incident_[static_cast<size_t>(to)].push_back(id);
		}
	}
}
