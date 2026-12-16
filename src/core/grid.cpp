#include "core/grid.hpp"

#include <algorithm>
#include <cstddef>
#include <cstdlib>
#include <utility>
#include <vector>

Grid::Grid(int width, int height)
    : width_(std::max(2, width)), height_(std::max(2, height)),
      weights_(static_cast<size_t>(width_) * static_cast<size_t>(height_), 1),
      start_(index(width_ / 4, height_ / 2)), goal_(index(width_ - 1 - width_ / 4, height_ / 2)) {
}

void Grid::setWeight(int cell, int weight) {
	if (weight == WALL && (cell == start_ || cell == goal_)) {
		return;
	}
	weights_[static_cast<size_t>(cell)] = static_cast<std::uint8_t>(std::clamp(weight, 0, int{MAX_WEIGHT}));
}

bool Grid::uniform() const {
	return std::ranges::all_of(weights_, [](std::uint8_t w) { return w == WALL || w == 1; });
}

void Grid::setStart(int cell) {
	if (cell == goal_) {
		return;
	}
	start_ = cell;
	if (isWall(cell)) {
		weights_[static_cast<size_t>(cell)] = 1;
	}
}

void Grid::setGoal(int cell) {
	if (cell == start_) {
		return;
	}
	goal_ = cell;
	if (isWall(cell)) {
		weights_[static_cast<size_t>(cell)] = 1;
	}
}

void Grid::setStartAndGoal(int start, int goal) {
	if (start == goal) {
		return;
	}
	start_ = start;
	goal_ = goal;
	for (int cell : {start, goal}) {
		if (isWall(cell)) {
			weights_[static_cast<size_t>(cell)] = 1;
		}
	}
}

void Grid::clearWalls() {
	for (auto& w : weights_) {
		if (w == WALL) {
			w = 1;
		}
	}
}

void Grid::clearWeights() {
	for (auto& w : weights_) {
		if (w != WALL) {
			w = 1;
		}
	}
}

bool Grid::operator==(const Grid& other) const {
	return width_ == other.width_ && height_ == other.height_ && weights_ == other.weights_ &&
	       start_ == other.start_ && goal_ == other.goal_ && diagonal_ == other.diagonal_;
}

void Grid::neighbors(int u, std::vector<Arc>& out) const {
	out.clear();
	if (isWall(u)) {
		return;
	}
	int x = xOf(u);
	int y = yOf(u);
	static constexpr int STRAIGHT[4][2] = {{0, -1}, {1, 0}, {0, 1}, {-1, 0}};
	static constexpr int DIAGONAL[4][2] = {{1, -1}, {1, 1}, {-1, 1}, {-1, -1}};
	for (const auto& d : STRAIGHT) {
		if (open(x + d[0], y + d[1])) {
			int v = index(x + d[0], y + d[1]);
			out.push_back({v, STRAIGHT_COST * weight(v)});
		}
	}
	if (!diagonal_) {
		return;
	}
	for (const auto& d : DIAGONAL) {
		if (open(x + d[0], y + d[1]) && open(x + d[0], y) && open(x, y + d[1])) {
			int v = index(x + d[0], y + d[1]);
			out.push_back({v, DIAGONAL_COST * weight(v)});
		}
	}
}

void Grid::predecessors(int u, std::vector<Arc>& out) const {
	// Moves are allowed both ways, so the predecessors are the neighbours; only the cost differs
	neighbors(u, out);
	for (Arc& arc : out) {
		arc.cost = arc.cost / weight(arc.to) * weight(u);
	}
}

long long Grid::lineCost(int a, int b) const {
	long long dx = std::abs(xOf(a) - xOf(b));
	long long dy = std::abs(yOf(a) - yOf(b));
	return STRAIGHT_COST * std::max(dx, dy) + (DIAGONAL_COST - STRAIGHT_COST) * std::min(dx, dy);
}

long long Grid::heuristic(int u, int goal) const {
	if (diagonal_) {
		return lineCost(u, goal);
	}
	return STRAIGHT_COST * (std::abs(xOf(u) - xOf(goal)) + std::abs(yOf(u) - yOf(goal)));
}
