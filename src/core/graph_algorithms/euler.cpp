// Euler paths and circuits (every edge exactly once) with Hierholzer's algorithm
#include "common.hpp"

#include <algorithm>
#include <string>
#include <vector>

namespace graphs {
namespace {

// " A C F"
std::string nodeNames(const std::vector<int>& nodes) {
	std::string text;
	for (int v : nodes) {
		text += " " + Graph::nodeName(v);
	}
	return text;
}

// First the degree test, then the walk. walk(v) leaves v by unused edges until it is stuck, and the
// tour is the order in which the calls return, backwards. A node that still has unused edges after a
// call returned starts a detour: a closed walk that is spliced into the tour at that node.
// label = unused edges left at the node (out-edges on a directed graph).
Generator<Event> hierholzer(GraphTracer& t, const Graph& g) {
	int n = g.nodeCount();
	int m = g.edgeCount();
	if (m == 0) {
		co_yield t.message("No edges: there is nothing to walk", 0);
		co_return;
	}
	bool directed = g.directed();
	// The edges each node can leave by: all its edges, or only the outgoing ones when directed
	std::vector<std::vector<Arc>> arcs(static_cast<size_t>(n));
	std::vector<long long> left(static_cast<size_t>(n));
	std::vector<long long> inDegree(static_cast<size_t>(n), 0);
	for (int v = 0; v < n; v++) {
		if (directed) {
			g.neighbors(v, arcs[static_cast<size_t>(v)]);
		} else {
			incidentArcs(g, v, arcs[static_cast<size_t>(v)]);
		}
		left[static_cast<size_t>(v)] = static_cast<long long>(arcs[static_cast<size_t>(v)].size());
	}
	for (const GraphEdge& edge : g.edges()) {
		inDegree[static_cast<size_t>(edge.to)]++;
	}
	int line = directed ? 1 : 0;
	for (int v = 0; v < n; v++) {
		if (left[static_cast<size_t>(v)] > 0) {
			co_yield t.label(v, left[static_cast<size_t>(v)], line);
		}
	}
	// The nodes whose degree breaks the rule: odd (undirected) or out - in != 0 (directed)
	std::vector<int> unbalanced;
	int start = -1;
	int end = -1;
	bool possible = false;
	if (!directed) {
		for (int v = 0; v < n; v++) {
			if (left[static_cast<size_t>(v)] % 2 != 0) {
				unbalanced.push_back(v);
			}
		}
		if (unbalanced.size() == 2) {
			bool swap = g.start() == unbalanced[1]; // start at the start node when it is one of the two
			start = unbalanced[swap ? 1 : 0];
			end = unbalanced[swap ? 0 : 1];
		}
		possible = unbalanced.empty() || unbalanced.size() == 2;
	} else {
		int plus = 0;
		int minus = 0;
		for (int v = 0; v < n; v++) {
			long long d = left[static_cast<size_t>(v)] - inDegree[static_cast<size_t>(v)];
			if (d != 0) {
				unbalanced.push_back(v);
			}
			if (d == 1) {
				plus++;
				start = v;
			} else if (d == -1) {
				minus++;
				end = v;
			}
		}
		possible = unbalanced.empty() || (unbalanced.size() == 2 && plus == 1 && minus == 1);
	}
	for (int v : unbalanced) {
		co_yield t.mark(v, NodeMark::Path, line);
	}
	if (!possible) {
		co_yield t.message(directed ? "Out - in is not 0 at" + nodeNames(unbalanced) +
		                                  ": an Euler walk needs 0 everywhere, or +1 at one node and -1 at "
		                                  "another"
		                            : std::to_string(unbalanced.size()) + " nodes have an odd degree (" +
		                                  nodeNames(unbalanced).substr(1) + "): an Euler walk needs 0 or 2",
		                   line);
		co_return;
	}
	if (unbalanced.empty()) {
		co_yield t.message(directed ? "In-degree = out-degree everywhere: look for an Euler circuit"
		                            : "Every degree is even: look for an Euler circuit",
		                   line);
	} else {
		co_yield t.message(
		    (directed ? "One more edge out of " + Graph::nodeName(start) + ", one more into " +
		                    Graph::nodeName(end)
		              : "Odd degree at " + Graph::nodeName(start) + " and " + Graph::nodeName(end)) +
		        ": an Euler path from " + Graph::nodeName(start) + " to " + Graph::nodeName(end),
		    line);
	}
	// All edges in one part (directions ignored)
	auto hasEdges = [&](int v) {
		return left[static_cast<size_t>(v)] > 0 || inDegree[static_cast<size_t>(v)] > 0;
	};
	Components parts(n);
	std::vector<int> moved;
	for (const GraphEdge& edge : g.edges()) {
		parts.merge(edge.from, edge.to, moved);
	}
	std::vector<int> roots;
	for (int v = 0; v < n; v++) {
		if (hasEdges(v) && std::ranges::find(roots, parts.find(v)) == roots.end()) {
			roots.push_back(parts.find(v));
		}
	}
	if (roots.size() > 1) {
		co_yield t.message(
		    "The edges lie in " + std::to_string(roots.size()) + " separate parts: no Euler walk", 2);
		co_return;
	}
	if (start < 0) {
		start = left[static_cast<size_t>(g.start())] > 0 ? g.start() : -1;
		for (int v = 0; v < n && start < 0; v++) {
			if (left[static_cast<size_t>(v)] > 0) {
				start = v;
			}
		}
	}

	struct WalkFrame {
		int node;
		int inEdge;    // the edge that led here, -1 at the start
		bool returned; // a call from here has returned (a further edge starts a detour)
	};
	std::vector<WalkFrame> frames;
	std::vector<bool> used(static_cast<size_t>(m), false);
	std::vector<size_t> nextArc(static_cast<size_t>(n), 0);
	std::vector<int> onStack(static_cast<size_t>(n), 0);
	std::vector<int> tour;
	t.beginStep();
	co_yield t.call(0, start, -1, -1, 3);
	frames.push_back({start, -1, false});
	onStack[static_cast<size_t>(start)]++;
	co_yield t.mark(start, NodeMark::Frontier, 4);
	while (!frames.empty()) {
		int v = frames.back().node;
		const std::vector<Arc>& list = arcs[static_cast<size_t>(v)];
		size_t& i = nextArc[static_cast<size_t>(v)];
		while (i < list.size() && used[static_cast<size_t>(list[i].edge)]) {
			i++;
		}
		if (i < list.size()) {
			const Arc arc = list[i++];
			int w = arc.to;
			used[static_cast<size_t>(arc.edge)] = true;
			t.beginStep();
			if (frames.back().returned) {
				frames.back().returned = false;
				co_yield t.message(Graph::nodeName(v) +
				                       " still has unused edges: the closed detour from here is spliced into "
				                       "the tour at " +
				                       Graph::nodeName(v),
				                   4);
			}
			co_yield t.markEdge(arc.edge, EdgeMark::Candidate, 5);
			co_yield t.label(v, --left[static_cast<size_t>(v)], 5);
			if (!directed) {
				co_yield t.label(w, --left[static_cast<size_t>(w)], 5);
			}
			co_yield t.call(0, w, -1, -1, 5);
			frames.push_back({w, arc.edge, false});
			onStack[static_cast<size_t>(w)]++;
			if (t.markOf(w) != NodeMark::Frontier) {
				co_yield t.mark(w, NodeMark::Frontier, 4);
			}
			continue;
		}
		// v is stuck: it goes to the front of the tour
		WalkFrame done = frames.back();
		frames.pop_back();
		tour.push_back(v);
		if (--onStack[static_cast<size_t>(v)] == 0) {
			co_yield t.mark(v, NodeMark::Visited, 6);
		}
		if (done.inEdge >= 0) {
			co_yield t.markEdge(done.inEdge, EdgeMark::Tree, 6);
		}
		co_yield t.ret(frames.empty() ? 3 : 5);
		if (!frames.empty()) {
			frames.back().returned = true;
		}
	}
	std::ranges::reverse(tour);
	t.setPath(tour);
	co_yield t.message((tour.front() == tour.back() ? "Euler circuit:" : "Euler path:") + nodeNames(tour), 3);
}

} // namespace

std::vector<GraphAlgorithm> eulerAlgorithms() {
	return {
	    {
	        .id = "hierholzer",
	        .name = "Euler path (Hierholzer)",
	        .family = "Walks and tours",
	        .description =
	            "Walks every edge exactly once. That works when all degrees are even (a circuit) or "
	            "exactly two are odd (a path between them), and all edges are in one part; on a directed "
	            "graph in = out everywhere, or one node has one more edge out and another one more in. "
	            "The walk leaves each node by an unused edge until it is stuck; the tour is read off "
	            "backwards as the calls return, and a node with edges left starts a detour that is "
	            "spliced into the tour there.",
	        .pseudocode = {"degrees: all even = circuit, two odd = path from one to the other",
	                       "  directed: out - in = 0 everywhere, or +1 at the start and -1 at the end",
	                       "all edges must be in one connected part",
	                       "walk(start); the tour is read backwards",
	                       "walk(v): while v has an unused edge (v, w):", "    use the edge; walk(w)",
	                       "  v is stuck: put v at the front of the tour"},
	        .time = "O(V + E)",
	        .space = "O(V + E)",
	        .labelName = "left",
	        .stepUnit = "edge",
	        .calls = {{"walk", {"v"}, 1, CallRange::None}},
	        .run = hierholzer,
	    },
	};
}

} // namespace graphs
