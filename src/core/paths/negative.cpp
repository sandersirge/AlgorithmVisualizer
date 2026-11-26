// Shortest paths that allow negative edge weights
#include "common.hpp"

#include <string>
#include <vector>

namespace paths {
namespace {

Generator<Event> bellmanFord(GraphTracer& t, const SearchProblem& p) {
	int n = p.space.nodeCount();
	co_yield t.reach(p.start, -1, 0, 0);
	std::vector<Arc> arcs;
	for (int pass = 1; pass < n; pass++) {
		t.beginStep();
		co_yield t.message("Pass " + std::to_string(pass) + " of at most " + std::to_string(n - 1), 1);
		bool changed = false;
		for (int u = 0; u < n; u++) {
			long long du = t.distanceOf(u);
			if (du >= INF_DISTANCE) {
				continue; // not reached yet: its edges cannot improve anything
			}
			p.space.neighbors(u, arcs);
			for (const Arc& arc : arcs) {
				if (du + arc.cost < t.distanceOf(arc.to)) {
					co_yield t.reach(arc.to, u, du + arc.cost, 4);
					changed = true;
				}
			}
		}
		if (!changed) {
			co_yield t.message("No distance changed: done early", 5);
			break;
		}
	}
	// One more round: anything that still improves lies on or behind a negative cycle
	for (int u = 0; u < n; u++) {
		long long du = t.distanceOf(u);
		if (du >= INF_DISTANCE) {
			continue;
		}
		p.space.neighbors(u, arcs);
		for (const Arc& arc : arcs) {
			if (du + arc.cost < t.distanceOf(arc.to)) {
				t.setNegativeCycle(true);
				co_yield t.mark(arc.to, NodeMark::Visited, 6);
				co_yield t.message(
				    "Negative cycle: distances can always get cheaper, so there is no shortest path", 6);
				t.setPath({});
				co_return;
			}
		}
	}
	if (t.distanceOf(p.goal) >= INF_DISTANCE) {
		YIELD_FROM(noPath(t, 7));
		co_return;
	}
	YIELD_FROM(markPath(t, chainTo(t, p.goal), 7));
}

} // namespace

std::vector<PathAlgorithm> negativeWeightSearches() {
	return {
	    {
	        .id = "bellman_ford",
	        .name = "Bellman-Ford",
	        .family = "Uninformed",
	        .description = "Relaxes every edge, V-1 times over (stopping early when nothing changes). Slower "
	                       "than Dijkstra, but works with negative weights, and one extra round detects a "
	                       "negative cycle (a loop that makes paths cheaper forever).",
	        .pseudocode = {"dist[start] = 0", "repeat V-1 times:", "  changed = false",
	                       "  for each edge u -> v, cost w:",
	                       "    if dist[u] + w < dist[v]: dist[v] = dist[u] + w; parent[v] = u",
	                       "  if nothing changed: stop early",
	                       "for each edge: if it still improves: negative cycle!",
	                       "follow the parents back from the goal"},
	        .time = "O(V E)",
	        .space = "O(V)",
	        .optimality = Optimality::Cost,
	        .negativeWeights = true,
	        .stepUnit = "round",
	        .run = bellmanFord,
	    },
	};
}

} // namespace paths
