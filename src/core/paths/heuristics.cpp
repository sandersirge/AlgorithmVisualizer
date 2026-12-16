// The selectable heuristics, and lines of sight for any-angle paths (Theta*)
#include "common.hpp"

#include "core/grid.hpp"

#include <algorithm>
#include <cmath>
#include <cstdlib>

namespace paths {

long long floorSqrt(long long n) {
	auto r = static_cast<long long>(std::sqrt(static_cast<double>(n)));
	while (r * r > n) {
		r--;
	}
	while ((r + 1) * (r + 1) <= n) {
		r++;
	}
	return r;
}

} // namespace paths

std::string_view heuristicName(Heuristic heuristic) {
	switch (heuristic) {
	case Heuristic::Default:
		return "Default (octile / Manhattan)";
	case Heuristic::Manhattan:
		return "Manhattan";
	case Heuristic::Euclidean:
		return "Euclidean";
	case Heuristic::Chebyshev:
		return "Chebyshev";
	case Heuristic::Octile:
		return "Octile";
	case Heuristic::Zero:
		return "Zero (Dijkstra)";
	}
	return "?";
}

std::string_view heuristicId(Heuristic heuristic) {
	switch (heuristic) {
	case Heuristic::Default:
		return "default";
	case Heuristic::Manhattan:
		return "manhattan";
	case Heuristic::Euclidean:
		return "euclidean";
	case Heuristic::Chebyshev:
		return "chebyshev";
	case Heuristic::Octile:
		return "octile";
	case Heuristic::Zero:
		return "zero";
	}
	return "default";
}

bool heuristicFromId(std::string_view id, Heuristic& out) {
	for (Heuristic heuristic : ALL_HEURISTICS) {
		if (heuristicId(heuristic) == id) {
			out = heuristic;
			return true;
		}
	}
	return false;
}

long long estimate(const SearchProblem& p, int u, int target) {
	if (p.heuristic == Heuristic::Zero) {
		return 0;
	}
	if (p.heuristic == Heuristic::Default || p.grid == nullptr) {
		return p.space.heuristic(u, target);
	}
	const Grid& g = *p.grid;
	long long dx = std::abs(g.xOf(u) - g.xOf(target));
	long long dy = std::abs(g.yOf(u) - g.yOf(target));
	switch (p.heuristic) {
	case Heuristic::Manhattan:
		return STRAIGHT_COST * (dx + dy);
	case Heuristic::Euclidean:
		// sqrt(98) = 14 / sqrt(2): a diagonal step is estimated at 14, never more than it costs
		return paths::floorSqrt(98 * (dx * dx + dy * dy));
	case Heuristic::Chebyshev:
		return STRAIGHT_COST * std::max(dx, dy);
	case Heuristic::Octile:
		return STRAIGHT_COST * std::max(dx, dy) + (DIAGONAL_COST - STRAIGHT_COST) * std::min(dx, dy);
	default:
		return p.space.heuristic(u, target);
	}
}

namespace {

// Walks the cells the segment between the centres of a and b crosses (a itself excluded). Returns
// false when one of them, or a cell beside a corner it passes through, is a wall; else the largest
// weight crossed (1 when a == b).
bool traverse(const Grid& grid, int a, int b, int& heaviest) {
	int x = grid.xOf(a);
	int y = grid.yOf(a);
	long long nx = std::abs(grid.xOf(b) - x);
	long long ny = std::abs(grid.yOf(b) - y);
	int sx = grid.xOf(b) > x ? 1 : -1;
	int sy = grid.yOf(b) > y ? 1 : -1;
	heaviest = 1;
	for (long long ix = 0, iy = 0; ix < nx || iy < ny;) {
		// Which cell border the line crosses next: x = ix + 1/2 at t = (1 + 2 ix) / 2nx, y likewise
		long long toX = (1 + 2 * ix) * ny;
		long long toY = (1 + 2 * iy) * nx;
		if (toX == toY) {
			// Exactly through a corner: both cells beside it must be open
			if (!grid.open(x + sx, y) || !grid.open(x, y + sy)) {
				return false;
			}
			x += sx;
			y += sy;
			ix++;
			iy++;
		} else if (toX < toY) {
			x += sx;
			ix++;
		} else {
			y += sy;
			iy++;
		}
		if (!grid.open(x, y)) {
			return false;
		}
		heaviest = std::max(heaviest, grid.weight(grid.index(x, y)));
	}
	return true;
}

} // namespace

bool lineOfSight(const Grid& grid, int a, int b) {
	int heaviest = 1;
	return traverse(grid, a, b, heaviest);
}

long long segmentCost(const Grid& grid, int a, int b) {
	int heaviest = 1;
	if (!traverse(grid, a, b, heaviest)) {
		heaviest = 1; // no line of sight: the length alone
	}
	long long dx = std::abs(grid.xOf(a) - grid.xOf(b));
	long long dy = std::abs(grid.yOf(a) - grid.yOf(b));
	long long squared = STRAIGHT_COST * STRAIGHT_COST * (dx * dx + dy * dy);
	long long root = paths::floorSqrt(squared);
	long long length = root * root == squared ? root : root + 1;
	return std::min(length, grid.lineCost(a, b)) * heaviest;
}

long long anyAnglePathCost(const Grid& grid, const std::vector<int>& path) {
	long long cost = 0;
	for (std::size_t i = 1; i < path.size(); i++) {
		if (!lineOfSight(grid, path[i - 1], path[i])) {
			return -1;
		}
		cost += segmentCost(grid, path[i - 1], path[i]);
	}
	return cost;
}
