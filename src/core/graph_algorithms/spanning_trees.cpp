// Minimum spanning trees (forests when the graph is not connected). Edges count as undirected.
#include "common.hpp"

#include <algorithm>
#include <functional>
#include <numeric>
#include <queue>
#include <string>
#include <tuple>
#include <vector>

namespace graphs {
namespace {

// The cheaper of two edges, ties by id, so every algorithm picks the same tree
bool lighter(const Graph& g, int a, int b) {
	return std::pair{g.edges()[static_cast<size_t>(a)].weight, a} <
	       std::pair{g.edges()[static_cast<size_t>(b)].weight, b};
}

Generator<Event> prim(GraphTracer& t, const Graph& g) {
	int n = g.nodeCount();
	if (n == 0) {
		co_return;
	}
	std::vector<bool> inTree(static_cast<size_t>(n), false);
	using Entry = std::tuple<long long, int>; // (weight, edge)
	std::priority_queue<Entry, std::vector<Entry>, std::greater<>> queue;
	auto other = [&g](int edge, int node) {
		const GraphEdge& e = g.edges()[static_cast<size_t>(edge)];
		return e.from == node ? e.to : e.from;
	};
	// Edges are undirected here: both ends' incident edges
	auto incident = [&g](int node) {
		std::vector<int> result;
		for (int e = 0; e < g.edgeCount(); e++) {
			if (g.edges()[static_cast<size_t>(e)].from == node ||
			    g.edges()[static_cast<size_t>(e)].to == node) {
				result.push_back(e);
			}
		}
		return result;
	};
	// Start at the start node, then at every node not reached yet (a forest for split graphs)
	std::vector<int> roots{g.start()};
	for (int v = 0; v < n; v++) {
		roots.push_back(v);
	}
	for (int root : roots) {
		if (inTree[static_cast<size_t>(root)]) {
			continue;
		}
		if (root != g.start()) {
			co_yield t.message("Not connected: start a new tree at " + Graph::nodeName(root), 0);
		}
		inTree[static_cast<size_t>(root)] = true;
		co_yield t.reach(root, -1, 0, 0, NodeMark::Visited);
		for (int e : incident(root)) {
			co_yield t.markEdge(e, EdgeMark::Candidate, 0);
			queue.emplace(g.edges()[static_cast<size_t>(e)].weight, e);
		}
		while (!queue.empty()) {
			auto [w, e] = queue.top();
			queue.pop();
			t.beginStep();
			const GraphEdge& edge = g.edges()[static_cast<size_t>(e)];
			bool fromIn = inTree[static_cast<size_t>(edge.from)];
			bool toIn = inTree[static_cast<size_t>(edge.to)];
			if (fromIn && toIn) {
				co_yield t.markEdge(e, EdgeMark::Rejected, 3);
				continue;
			}
			int u = fromIn ? edge.from : edge.to;
			int v = other(e, u);
			co_yield t.markEdge(e, EdgeMark::Tree, 4);
			inTree[static_cast<size_t>(v)] = true;
			co_yield t.reach(v, u, w, 4, NodeMark::Visited);
			for (int next : incident(v)) {
				if (!inTree[static_cast<size_t>(other(next, v))]) {
					co_yield t.markEdge(next, EdgeMark::Candidate, 5);
					queue.emplace(g.edges()[static_cast<size_t>(next)].weight, next);
				}
			}
		}
	}
	co_yield t.message("Spanning tree complete: weight " + std::to_string([&] {
		                   long long total = 0;
		                   for (int e = 0; e < g.edgeCount(); e++) {
			                   total += t.edgeMarkOf(e) == EdgeMark::Tree
			                                ? g.edges()[static_cast<size_t>(e)].weight
			                                : 0;
		                   }
		                   return total;
	                   }()),
	                   1);
}

// Recolours the nodes whose component changed
Generator<Event> recolour(GraphTracer& t, int root, std::vector<int> moved, int line) {
	for (int node : moved) {
		co_yield t.group(node, root, line);
	}
}

Generator<Event> kruskal(GraphTracer& t, const Graph& g) {
	int n = g.nodeCount();
	std::vector<int> order(static_cast<size_t>(g.edgeCount()));
	std::iota(order.begin(), order.end(), 0);
	std::ranges::sort(order, [&g](int a, int b) { return lighter(g, a, b); });
	co_yield t.message("Sorted " + std::to_string(order.size()) + " edges by weight", 0);
	Components components(n);
	std::vector<int> moved; // the nodes of the last merge (filled by Components::merge)
	for (int v = 0; v < n; v++) {
		co_yield t.group(v, v, 1);
	}
	int accepted = 0;
	for (int e : order) {
		if (accepted == n - 1) {
			break; // a spanning tree has V - 1 edges
		}
		const GraphEdge& edge = g.edges()[static_cast<size_t>(e)];
		t.beginStep();
		co_yield t.markEdge(e, EdgeMark::Candidate, 2);
		if (components.find(edge.from) != components.find(edge.to)) {
			co_yield t.markEdge(e, EdgeMark::Tree, 3);
			int root = components.merge(edge.from, edge.to, moved);
			YIELD_FROM(recolour(t, root, moved, 3));
			accepted++;
		} else {
			co_yield t.markEdge(e, EdgeMark::Rejected, 4);
		}
	}
}

Generator<Event> boruvka(GraphTracer& t, const Graph& g) {
	int n = g.nodeCount();
	Components components(n);
	std::vector<int> moved; // the nodes of the last merge (filled by Components::merge)
	for (int v = 0; v < n; v++) {
		co_yield t.group(v, v, 0);
	}
	for (int round = 1; components.count() > 1; round++) {
		t.beginStep();
		co_yield t.message(
		    "Round " + std::to_string(round) + ": " + std::to_string(components.count()) + " components", 1);
		// The cheapest edge leaving each component
		std::vector<int> cheapest(static_cast<size_t>(n), -1);
		for (int e = 0; e < g.edgeCount(); e++) {
			const GraphEdge& edge = g.edges()[static_cast<size_t>(e)];
			int a = components.find(edge.from);
			int b = components.find(edge.to);
			if (a == b) {
				continue;
			}
			for (int c : {a, b}) {
				int& best = cheapest[static_cast<size_t>(c)];
				if (best == -1 || lighter(g, e, best)) {
					best = e;
				}
			}
		}
		bool merged = false;
		for (int c = 0; c < n; c++) {
			int e = cheapest[static_cast<size_t>(c)];
			if (e != -1 && t.edgeMarkOf(e) != EdgeMark::Candidate) {
				co_yield t.markEdge(e, EdgeMark::Candidate, 2);
			}
		}
		for (int c = 0; c < n; c++) {
			int e = cheapest[static_cast<size_t>(c)];
			if (e == -1) {
				continue;
			}
			const GraphEdge& edge = g.edges()[static_cast<size_t>(e)];
			if (components.find(edge.from) != components.find(edge.to)) {
				co_yield t.markEdge(e, EdgeMark::Tree, 3);
				int root = components.merge(edge.from, edge.to, moved);
				YIELD_FROM(recolour(t, root, moved, 4));
				merged = true;
			}
		}
		if (!merged) {
			co_yield t.message("No edge leaves any component: the graph is not connected (a forest)", 1);
			break;
		}
	}
}

} // namespace

std::vector<GraphAlgorithm> spanningTreeAlgorithms() {
	return {
	    {
	        .id = "prim",
	        .name = "Prim",
	        .family = "Minimum spanning tree",
	        .description = "Grows one tree from the start node: always adds the cheapest edge (from a "
	                       "priority queue of candidate edges) that connects the tree to a new node. Edges "
	                       "whose ends are both in the tree by the time they come up are dropped.",
	        .pseudocode = {"tree = {start}; queue = edges of start", "while the queue is not empty:",
	                       "  e = the cheapest edge in the queue", "  if both ends are in the tree: drop e",
	                       "  else: add e and its new node v to the tree",
	                       "    queue the edges from v to nodes outside"},
	        .time = "O(E log V)",
	        .space = "O(E)",
	        .kind = GraphKind::Undirected,
	        .distanceName = "key",
	        .stepUnit = "edge",
	        .run = prim,
	    },
	    {
	        .id = "kruskal",
	        .name = "Kruskal",
	        .family = "Minimum spanning tree",
	        .description = "Takes the edges from cheapest to most expensive and keeps an edge when it joins "
	                       "two different components (node colours), using union-find. An edge inside one "
	                       "component would close a cycle and is dropped.",
	        .pseudocode = {"sort the edges by weight", "every node is its own component",
	                       "for each edge (u, v):",
	                       "  if u and v are in different components: keep it, merge them",
	                       "  else: drop it (it would close a cycle)"},
	        .time = "O(E log E)",
	        .space = "O(V)",
	        .kind = GraphKind::Undirected,
	        .stepUnit = "edge",
	        .run = kruskal,
	    },
	    {
	        .id = "boruvka",
	        .name = "Boruvka",
	        .family = "Minimum spanning tree",
	        .description =
	            "Works in rounds: every component (colour) picks its cheapest outgoing edge at the "
	            "same time, and all those edges are added. The number of components at least halves "
	            "each round, which makes it easy to run in parallel.",
	        .pseudocode = {"every node is its own component", "while there is more than one component:",
	                       "  for each component: find its cheapest outgoing edge", "  add all those edges",
	                       "  merge the components they connect"},
	        .time = "O(E log V)",
	        .space = "O(V)",
	        .kind = GraphKind::Undirected,
	        .stepUnit = "round",
	        .run = boruvka,
	    },
	};
}

} // namespace graphs
