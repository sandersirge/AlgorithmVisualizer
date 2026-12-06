// Shortest distances between every pair of nodes, shown as a matrix
#include "common.hpp"

#include <functional>
#include <queue>
#include <string>
#include <utility>
#include <vector>

namespace graphs {
namespace {

Generator<Event> floydWarshall(GraphTracer& t, const Graph& g) {
	int n = g.nodeCount();
	for (int i = 0; i < n; i++) {
		co_yield t.setMatrix(i, i, 0, i, 0);
	}
	std::vector<Arc> arcs;
	for (int u = 0; u < n; u++) {
		g.neighbors(u, arcs);
		for (const Arc& arc : arcs) {
			if (arc.cost < t.matrixAt(u, arc.to)) {
				co_yield t.setMatrix(u, arc.to, arc.cost, arc.to, 0);
			}
		}
	}
	for (int k = 0; k < n; k++) {
		t.beginStep();
		co_yield t.mark(k, NodeMark::Frontier, 1);
		co_yield t.message("Allow paths through " + Graph::nodeName(k), 1);
		for (int i = 0; i < n; i++) {
			long long ik = t.matrixAt(i, k);
			if (ik >= INF_DISTANCE) {
				continue;
			}
			for (int j = 0; j < n; j++) {
				long long kj = t.matrixAt(k, j);
				if (kj < INF_DISTANCE && ik + kj < t.matrixAt(i, j)) {
					co_yield t.setMatrix(i, j, ik + kj, t.state().nextAt(i, k), 3);
				}
			}
		}
		co_yield t.mark(k, NodeMark::Visited, 1);
	}
	for (int i = 0; i < n; i++) {
		if (t.matrixAt(i, i) < 0) {
			t.setNegativeCycle(true);
			co_yield t.message("Negative cycle through " + Graph::nodeName(i) + ": dist[i][i] < 0", 4);
			co_return;
		}
	}
	co_yield t.message("Done: every entry is a shortest distance", 4);
}

Generator<Event> johnson(GraphTracer& t, const Graph& g) {
	int n = g.nodeCount();
	// Bellman-Ford from an extra node q with a 0-weight edge to every node: h(v) = dist(q, v)
	co_yield t.message("Add a node q with 0-weight edges to every node", 0);
	for (int v = 0; v < n; v++) {
		co_yield t.label(v, 0, 0);
	}
	std::vector<Arc> arcs;
	// With q there are n + 1 nodes: n passes settle everything, so a change in pass n + 1 means a
	// negative cycle
	bool changed = true;
	for (int pass = 0; pass <= n && changed; pass++) {
		changed = false;
		for (int u = 0; u < n; u++) {
			g.neighbors(u, arcs);
			for (const Arc& arc : arcs) {
				if (t.labelOf(u) + arc.cost < t.labelOf(arc.to)) {
					co_yield t.label(arc.to, t.labelOf(u) + arc.cost, 1);
					changed = true;
				}
			}
		}
	}
	if (changed) {
		// Still improving after n passes (n + 1 nodes with q): a negative cycle
		t.setNegativeCycle(true);
		co_yield t.message("Negative cycle: Bellman-Ford never settles, so there are no shortest paths", 1);
		co_return;
	}
	t.beginStep();
	co_yield t.message("Reweight: w'(u, v) = w + h(u) - h(v) is never negative", 2);

	// Dijkstra from every node with the new weights, then undo the reweighting
	for (int s = 0; s < n; s++) {
		t.beginStep();
		co_yield t.mark(s, NodeMark::Frontier, 3);
		std::vector<long long> dist(static_cast<size_t>(n), INF_DISTANCE);
		std::vector<int> parent(static_cast<size_t>(n), -1);
		using Entry = std::pair<long long, int>;
		std::priority_queue<Entry, std::vector<Entry>, std::greater<>> queue;
		dist[static_cast<size_t>(s)] = 0;
		queue.emplace(0, s);
		while (!queue.empty()) {
			auto [d, u] = queue.top();
			queue.pop();
			if (d != dist[static_cast<size_t>(u)]) {
				continue;
			}
			g.neighbors(u, arcs);
			for (const Arc& arc : arcs) {
				long long reweighted = arc.cost + t.labelOf(u) - t.labelOf(arc.to);
				if (d + reweighted < dist[static_cast<size_t>(arc.to)]) {
					dist[static_cast<size_t>(arc.to)] = d + reweighted;
					parent[static_cast<size_t>(arc.to)] = u;
					queue.emplace(d + reweighted, arc.to);
				}
			}
		}
		for (int v = 0; v < n; v++) {
			if (dist[static_cast<size_t>(v)] < INF_DISTANCE) {
				// The next hop: walk the Dijkstra tree back from v to the node right after s
				int hop = v;
				while (hop != s && parent[static_cast<size_t>(hop)] != s) {
					hop = parent[static_cast<size_t>(hop)];
				}
				co_yield t.setMatrix(s, v, dist[static_cast<size_t>(v)] - t.labelOf(s) + t.labelOf(v), hop,
				                     4);
			}
		}
		co_yield t.mark(s, NodeMark::Visited, 3);
	}
	co_yield t.message("Done: every entry is a shortest distance", 4);
}

} // namespace

std::vector<GraphAlgorithm> allPairsAlgorithms() {
	return {
	    {
	        .id = "floyd_warshall",
	        .name = "Floyd-Warshall",
	        .family = "All pairs",
	        .description = "Fills a distance matrix for every pair of nodes. Round k allows paths through "
	                       "node k: dist[i][j] becomes dist[i][k] + dist[k][j] when that is shorter. Three "
	                       "nested loops; handles negative weights, and a negative entry on the diagonal "
	                       "means a negative cycle.",
	        .pseudocode =
	            {"dist = edge weights; dist[i][i] = 0; else inf", "for each node k:", "  for each i, j:",
	             "    if dist[i][k] + dist[k][j] < dist[i][j]: dist[i][j] = dist[i][k] + dist[k][j]",
	             "negative cycle if some dist[i][i] < 0"},
	        .time = "O(V^3)",
	        .space = "O(V^2)",
	        .usesMatrix = true,
	        .stepUnit = "round",
	        .run = floydWarshall,
	    },
	    {
	        .id = "johnson",
	        .name = "Johnson",
	        .family = "All pairs",
	        .description =
	            "All pairs for sparse graphs with negative weights: Bellman-Ford from an extra node "
	            "gives every node a potential h (shown on the node); reweighting with it makes all "
	            "weights non-negative without changing which paths are shortest, so Dijkstra can "
	            "run from every node.",
	        .pseudocode = {"add node q with a 0-weight edge to every node",
	                       "h = Bellman-Ford distances from q (stop on a negative cycle)",
	                       "reweight: w'(u, v) = w(u, v) + h(u) - h(v) >= 0",
	                       "for each node s: Dijkstra with w'", "  dist[s][v] = d'(s, v) - h(s) + h(v)"},
	        .time = "O(V E log V)",
	        .space = "O(V^2)",
	        .usesMatrix = true,
	        .labelName = "h",
	        .stepUnit = "source",
	        .run = johnson,
	    },
	};
}

} // namespace graphs
