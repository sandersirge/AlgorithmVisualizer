// Jump point search: A* on a uniform-cost grid that skips over cells in straight lines
#include "common.hpp"

#include "core/grid.hpp"

#include <functional>
#include <queue>
#include <tuple>
#include <vector>

namespace paths {
namespace {

int sign(int v) {
	return (v > 0) - (v < 0);
}

// Scans from (x, y), arriving from (px, py), in that direction until it finds a jump point (a cell
// with a forced neighbour, or the goal) or hits a wall. Records every scanned cell. Diagonal moves
// follow the grid's rule: only when both straight cells beside the move are open.
class Jumper {
public:
	Jumper(const Grid& grid, int goal, std::vector<int>& scanned)
	    : g_(grid), goal_(goal), scanned_(scanned) {}

	int jump(int x, int y, int px, int py) {
		while (true) {
			int dx = x - px;
			int dy = y - py;
			if (!g_.open(x, y)) {
				return -1;
			}
			int cell = g_.index(x, y);
			scanned_.push_back(cell);
			if (cell == goal_) {
				return cell;
			}
			if (g_.diagonal()) {
				if (dx != 0 && dy != 0) {
					// Moving diagonally: a jump point if a straight scan from here finds one
					if (jump(x + dx, y, x, y) != -1 || jump(x, y + dy, x, y) != -1) {
						return cell;
					}
				} else if (dx != 0) {
					if ((g_.open(x, y - 1) && !g_.open(x - dx, y - 1)) ||
					    (g_.open(x, y + 1) && !g_.open(x - dx, y + 1))) {
						return cell;
					}
				} else if ((g_.open(x - 1, y) && !g_.open(x - 1, y - dy)) ||
				           (g_.open(x + 1, y) && !g_.open(x + 1, y - dy))) {
					return cell;
				}
				// Continue only if the next move is allowed (a straight move needs just the next cell)
				if (!(g_.open(x + dx, y) && g_.open(x, y + dy))) {
					return -1;
				}
			} else {
				if (dx != 0) {
					if ((g_.open(x, y - 1) && !g_.open(x - dx, y - 1)) ||
					    (g_.open(x, y + 1) && !g_.open(x - dx, y + 1))) {
						return cell;
					}
				} else {
					if ((g_.open(x - 1, y) && !g_.open(x - 1, y - dy)) ||
					    (g_.open(x + 1, y) && !g_.open(x + 1, y - dy))) {
						return cell;
					}
					// Moving vertically: a jump point if a horizontal scan finds one
					if (jump(x + 1, y, x, y) != -1 || jump(x - 1, y, x, y) != -1) {
						return cell;
					}
				}
			}
			px = x;
			py = y;
			x += dx;
			y += dy;
		}
	}

private:
	const Grid& g_;
	int goal_;
	std::vector<int>& scanned_;
};

// The directions worth scanning from a cell reached from its parent (pruned neighbours);
// all directions at the start
std::vector<std::pair<int, int>> prunedNeighbors(const Grid& g, int cell, int parent) {
	int x = g.xOf(cell);
	int y = g.yOf(cell);
	std::vector<std::pair<int, int>> out;
	auto add = [&](int nx, int ny) {
		if (g.open(nx, ny)) {
			out.emplace_back(nx, ny);
		}
	};
	if (parent == -1) {
		std::vector<Arc> arcs;
		g.neighbors(cell, arcs);
		for (const Arc& arc : arcs) {
			out.emplace_back(g.xOf(arc.to), g.yOf(arc.to));
		}
		return out;
	}
	int dx = sign(x - g.xOf(parent));
	int dy = sign(y - g.yOf(parent));
	if (g.diagonal()) {
		if (dx != 0 && dy != 0) {
			bool openY = g.open(x, y + dy);
			bool openX = g.open(x + dx, y);
			add(x, y + dy);
			add(x + dx, y);
			if (openX && openY) {
				add(x + dx, y + dy);
			}
		} else if (dx != 0) {
			bool next = g.open(x + dx, y);
			bool up = g.open(x, y - 1);
			bool down = g.open(x, y + 1);
			if (next) {
				add(x + dx, y);
				if (up) {
					add(x + dx, y - 1);
				}
				if (down) {
					add(x + dx, y + 1);
				}
			}
			add(x, y - 1);
			add(x, y + 1);
		} else {
			bool next = g.open(x, y + dy);
			bool left = g.open(x - 1, y);
			bool right = g.open(x + 1, y);
			if (next) {
				add(x, y + dy);
				if (left) {
					add(x - 1, y + dy);
				}
				if (right) {
					add(x + 1, y + dy);
				}
			}
			add(x - 1, y);
			add(x + 1, y);
		}
	} else if (dx != 0) {
		add(x, y - 1);
		add(x, y + 1);
		add(x + dx, y);
	} else {
		add(x - 1, y);
		add(x + 1, y);
		add(x, y + dy);
	}
	return out;
}

// The cells on the straight or diagonal lines between consecutive jump points
std::vector<int> fillIn(const Grid& g, const std::vector<int>& jumpPoints) {
	std::vector<int> cells;
	for (size_t i = 0; i < jumpPoints.size(); i++) {
		if (i == 0) {
			cells.push_back(jumpPoints[0]);
			continue;
		}
		int x = g.xOf(jumpPoints[i - 1]);
		int y = g.yOf(jumpPoints[i - 1]);
		int tx = g.xOf(jumpPoints[i]);
		int ty = g.yOf(jumpPoints[i]);
		while (x != tx || y != ty) {
			x += sign(tx - x);
			y += sign(ty - y);
			cells.push_back(g.index(x, y));
		}
	}
	return cells;
}

Generator<Event> jumpPointSearch(GraphTracer& t, const SearchProblem& p) {
	if (p.grid == nullptr) {
		co_yield t.message("Jump point search works on grids only", -1);
		YIELD_FROM(noPath(t, 7));
		co_return;
	}
	const Grid& g = *p.grid;
	using Entry = std::tuple<long long, long long, long long, int>;
	std::priority_queue<Entry, std::vector<Entry>, std::greater<>> open;
	long long order = 0;
	co_yield t.reach(p.start, -1, 0, 0);
	open.emplace(g.heuristic(p.start, p.goal), 0, order++, p.start);
	std::vector<int> scanned;
	Jumper jumper(g, p.goal, scanned);
	while (!open.empty()) {
		int u = std::get<3>(open.top());
		open.pop();
		if (t.markOf(u) == NodeMark::Visited) {
			continue;
		}
		t.beginStep();
		co_yield t.mark(u, NodeMark::Visited, 2);
		if (u == p.goal) {
			YIELD_FROM(markPath(t, fillIn(g, chainTo(t, u)), 3));
			co_return;
		}
		// A named vector, not a temporary range: temporaries in a coroutine frame are what GCC
		// sometimes fails to destroy (see Components::merge)
		std::vector<std::pair<int, int>> directions = prunedNeighbors(g, u, t.parentOf(u));
		for (auto [nx, ny] : directions) {
			scanned.clear();
			int jumpPoint = jumper.jump(nx, ny, g.xOf(u), g.yOf(u));
			for (int cell : scanned) {
				if (t.markOf(cell) == NodeMark::Unseen && cell != jumpPoint) {
					co_yield t.mark(cell, NodeMark::Scanned, 5);
				}
			}
			if (jumpPoint == -1 || t.markOf(jumpPoint) == NodeMark::Visited) {
				continue;
			}
			long long gCost = t.distanceOf(u) + g.lineCost(u, jumpPoint);
			if (gCost < t.distanceOf(jumpPoint)) {
				co_yield t.reach(jumpPoint, u, gCost, 6);
				long long h = g.heuristic(jumpPoint, p.goal);
				open.emplace(gCost + h, h, order++, jumpPoint);
			}
		}
	}
	YIELD_FROM(noPath(t, 7));
}

} // namespace

std::vector<PathAlgorithm> gridSearches() {
	return {
	    {
	        .id = "jps",
	        .name = "Jump point search",
	        .family = "Grid only",
	        .description =
	            "A* for uniform-cost grids that does not add every neighbour: it scans in straight "
	            "and diagonal lines (light cells) and only stops at jump points, cells where a wall "
	            "forces a turn. Same shortest path as A*, far fewer queue operations. Ignores "
	            "weights.",
	        .pseudocode = {"open = [start]", "while open is not empty:", "  u = pop lowest f = g + h",
	                       "  if u == goal: fill in the cells between the jump points",
	                       "  for each pruned neighbour direction d of u:",
	                       "    jp = jump(u, d): scan to a forced neighbour, goal or wall",
	                       "    if g[u] + dist(u, jp) < g[jp]: parent[jp] = u; push jp", "no path"},
	        .time = "O(E log V)",
	        .space = "O(V)",
	        .optimality = Optimality::Cost, // when every weight is 1
	        .usesHeuristic = true,
	        .gridOnly = true,
	        .ignoresWeights = true,
	        .stepUnit = "expansion",
	        .run = jumpPointSearch,
	    },
	};
}

} // namespace paths
