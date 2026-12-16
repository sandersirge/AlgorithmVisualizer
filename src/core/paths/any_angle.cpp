// Theta*: A* whose paths may leave the grid's eight directions
#include "common.hpp"

#include "core/grid.hpp"

#include <functional>
#include <queue>
#include <tuple>
#include <vector>

namespace paths {
namespace {

// A* that, when it reaches v from u, also tries v's straight line to u's parent: with line of sight
// that segment usually costs less than the two moves, and v takes u's parent as its own. Parents are
// always closed cells, so the path is a chain of straight segments between them. Of the two ways the
// cheaper one is kept, so every g stays at most the cost of a grid path: with an admissible heuristic
// the path is never more expensive than A*'s (it is not always the shortest any-angle path).
Generator<Event> thetaStar(GraphTracer& t, const SearchProblem& p) {
	if (p.grid == nullptr) {
		co_yield t.message("Theta* works on grids only", -1);
		YIELD_FROM(noPath(t, 8));
		co_return;
	}
	const Grid& grid = *p.grid;
	using Entry = std::tuple<long long, long long, long long, int>; // (f, h, order, cell)
	std::priority_queue<Entry, std::vector<Entry>, std::greater<>> open;
	long long order = 0;
	co_yield t.reach(p.start, -1, 0, 0);
	long long h0 = estimate(p, p.start, p.goal);
	open.emplace(h0, h0, order++, p.start);
	std::vector<Arc> arcs;
	while (!open.empty()) {
		int u = std::get<3>(open.top());
		open.pop();
		if (t.markOf(u) == NodeMark::Visited) {
			continue; // outdated entry
		}
		t.beginStep();
		co_yield t.mark(u, NodeMark::Visited, 3);
		if (u == p.goal) {
			YIELD_FROM(markPath(t, chainTo(t, u), 3));
			co_return;
		}
		grid.neighbors(u, arcs);
		int parent = t.parentOf(u);
		for (const Arc& arc : arcs) {
			int v = arc.to;
			if (t.markOf(v) == NodeMark::Visited) {
				continue;
			}
			long long viaU = t.distanceOf(u) + arc.cost;
			long long viaParent = INF_DISTANCE;
			if (parent != -1 && lineOfSight(grid, parent, v)) {
				viaParent = t.distanceOf(parent) + segmentCost(grid, parent, v);
			}
			bool shortcut = viaParent <= viaU;
			long long g = shortcut ? viaParent : viaU;
			if (g < t.distanceOf(v)) {
				co_yield t.reach(v, shortcut ? parent : u, g, shortcut ? 5 : 6);
				long long h = estimate(p, v, p.goal);
				open.emplace(g + h, h, order++, v);
			}
		}
	}
	YIELD_FROM(noPath(t, 8));
}

} // namespace

std::vector<PathAlgorithm> anyAngleSearches() {
	return {
	    {
	        .id = "theta_star",
	        .name = "Theta*",
	        .family = "Grid only",
	        .description =
	            "Any-angle A*: when it reaches a cell, it checks whether the cell can see the parent of "
	            "the cell it came from (a straight line over open cells). If so, it links straight to "
	            "that parent, so the path is a few straight segments in any direction instead of "
	            "steps in eight. Never costlier than A*'s path; segments cost their length times the "
	            "heaviest cell they cross.",
	        .pseudocode = {"g[start] = 0; open = [start]",
	                       "while open is not empty:", "  u = pop lowest f = g + h (skip outdated entries)",
	                       "  close u; if u == goal: follow the parents back",
	                       "  for each neighbour v of u that is not closed:",
	                       "    if parent[u] sees v: g' = g[parent[u]] + line(parent[u], v); parent' = "
	                       "parent[u]",
	                       "    else: g' = g[u] + w(u, v); parent' = u",
	                       "    if g' < g[v]: g[v] = g'; parent[v] = parent'; push v", "no path"},
	        .time = "O(E log V + E L)",
	        .space = "O(V)",
	        .optimality = Optimality::None, // at most A*'s cost, not the shortest any-angle path
	        .usesHeuristic = true,
	        .gridOnly = true,
	        .anyAngle = true,
	        .stepUnit = "expansion",
	        .run = thetaStar,
	    },
	};
}

} // namespace paths
