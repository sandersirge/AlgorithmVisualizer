// Algorithms about the direction of edges: topological order and strongly connected components
#include "common.hpp"

#include <algorithm>
#include <deque>
#include <string>
#include <vector>

namespace graphs {
namespace {

Generator<Event> topologicalSort(GraphTracer& t, const Graph& g) {
	if (!g.directed()) {
		co_yield t.message("A topological order needs a directed graph: tick \"Directed\"", 0);
		co_return;
	}
	int n = g.nodeCount();
	std::vector<long long> inDegree(static_cast<size_t>(n), 0);
	for (const GraphEdge& edge : g.edges()) {
		inDegree[static_cast<size_t>(edge.to)]++;
	}
	for (int v = 0; v < n; v++) {
		co_yield t.label(v, inDegree[static_cast<size_t>(v)], 0);
	}
	std::deque<int> queue;
	for (int v = 0; v < n; v++) {
		if (inDegree[static_cast<size_t>(v)] == 0) {
			co_yield t.mark(v, NodeMark::Frontier, 1);
			queue.push_back(v);
		}
	}
	std::vector<int> order;
	std::vector<Arc> arcs;
	while (!queue.empty()) {
		int u = queue.front();
		queue.pop_front();
		t.beginStep();
		co_yield t.reach(u, -1, static_cast<long long>(order.size()) + 1, 3, NodeMark::Visited);
		order.push_back(u);
		g.neighbors(u, arcs);
		for (const Arc& arc : arcs) {
			co_yield t.markEdge(arc.edge, EdgeMark::Tree, 4);
			long long& degree = inDegree[static_cast<size_t>(arc.to)];
			degree--;
			co_yield t.label(arc.to, degree, 4);
			if (degree == 0) {
				co_yield t.mark(arc.to, NodeMark::Frontier, 4);
				queue.push_back(arc.to);
			}
		}
	}
	t.setPath(order);
	if (static_cast<int>(order.size()) < n) {
		co_yield t.message(std::to_string(n - static_cast<int>(order.size())) +
		                       " nodes never reached in-degree 0: the graph has a cycle",
		                   5);
	} else {
		std::string text = "Order:";
		for (int v : order) {
			text += " " + Graph::nodeName(v);
		}
		co_yield t.message(text, 5);
	}
}

// Tarjan's algorithm with an explicit stack of DFS frames. A node's distance shows its DFS index,
// its label the low-link value, its group the component found.
Generator<Event> tarjan(GraphTracer& t, const Graph& g) {
	int n = g.nodeCount();
	struct Frame {
		int node;
		std::vector<Arc> arcs;
		size_t next = 0;
	};
	std::vector<bool> onStack(static_cast<size_t>(n), false);
	std::vector<int> stack;
	long long counter = 0;
	int components = 0;
	auto index = [&t](int v) { return t.distanceOf(v); };
	for (int root = 0; root < n; root++) {
		if (index(root) < INF_DISTANCE) {
			continue;
		}
		std::vector<Frame> frames;
		auto enter = [&](int v, int parent) {
			Frame frame{v, {}, 0};
			g.neighbors(v, frame.arcs);
			frames.push_back(std::move(frame));
			stack.push_back(v);
			onStack[static_cast<size_t>(v)] = true;
			return t.reach(v, parent, counter, 1);
		};
		t.beginStep();
		co_yield t.call(0, root, -1, -1, 0);
		co_yield enter(root, -1);
		co_yield t.label(root, counter++, 1);
		while (!frames.empty()) {
			int v = frames.back().node;
			if (frames.back().next < frames.back().arcs.size()) {
				const Arc arc = frames.back().arcs[frames.back().next++];
				int w = arc.to;
				if (index(w) >= INF_DISTANCE) {
					t.beginStep();
					co_yield t.call(0, w, -1, -1, 3);
					co_yield enter(w, v);
					co_yield t.label(w, counter++, 3);
				} else if (onStack[static_cast<size_t>(w)] && index(w) < t.labelOf(v)) {
					co_yield t.label(v, index(w), 4);
				}
				continue;
			}
			// All edges of v done
			frames.pop_back();
			if (t.labelOf(v) == index(v)) {
				// v is the root of a component: pop it off the stack
				int x = -1;
				do {
					x = stack.back();
					stack.pop_back();
					onStack[static_cast<size_t>(x)] = false;
					co_yield t.group(x, components, 5);
					co_yield t.mark(x, NodeMark::Visited, 5);
				} while (x != v);
				components++;
			}
			co_yield t.ret(frames.empty() ? 0 : 3);
			if (!frames.empty()) {
				int parent = frames.back().node;
				if (t.labelOf(v) < t.labelOf(parent)) {
					co_yield t.label(parent, t.labelOf(v), 3);
				}
			}
		}
	}
	co_yield t.message(std::to_string(components) + " strongly connected components", 5);
}

} // namespace

std::vector<GraphAlgorithm> directedGraphAlgorithms() {
	return {
	    {
	        .id = "topological",
	        .name = "Topological sort (Kahn)",
	        .family = "Directed graphs",
	        .description = "Orders the nodes so every edge points forward, e.g. tasks before the tasks that "
	                       "depend on them. Repeatedly takes a node nobody points to any more (in-degree 0, "
	                       "shown on the node) and removes its edges. Nodes left over lie on a cycle.",
	        .pseudocode = {"in-degree of every node", "queue = nodes with in-degree 0",
	                       "while the queue is not empty:", "  u = queue.pop(); append u to the order",
	                       "  for each edge u -> v: in-degree[v]--; if it is 0: queue v",
	                       "if some nodes are left: the graph has a cycle"},
	        .time = "O(V + E)",
	        .space = "O(V)",
	        .kind = GraphKind::Directed,
	        .distanceName = "#",
	        .labelName = "in",
	        .stepUnit = "node",
	        .run = topologicalSort,
	    },
	    {
	        .id = "tarjan",
	        .name = "Tarjan SCC",
	        .family = "Directed graphs",
	        .description = "Finds the strongly connected components (groups where every node reaches every "
	                       "other) in one depth-first search. Each node gets an index and a low-link: the "
	                       "smallest index it can reach back to on the stack. When they are equal, the node "
	                       "and everything above it on the stack form a component (one colour).",
	        .pseudocode = {"for each node not visited: visit(v)",
	                       "visit(v): index[v] = low[v] = counter++; push v", "  for each edge v -> w:",
	                       "    if w not visited: visit(w); low[v] = min(low[v], low[w])",
	                       "    elif w on the stack: low[v] = min(low[v], index[w])",
	                       "  if low[v] == index[v]: pop the stack down to v = one component"},
	        .time = "O(V + E)",
	        .space = "O(V)",
	        .distanceName = "index",
	        .labelName = "low",
	        .stepUnit = "visit",
	        .calls = {{"visit", {"v"}, 1, CallRange::None}},
	        .run = tarjan,
	    },
	};
}

} // namespace graphs
