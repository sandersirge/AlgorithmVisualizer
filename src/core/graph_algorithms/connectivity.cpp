// Connectivity: Kosaraju's strongly connected components (next to Tarjan's), articulation points and
// bridges
#include "common.hpp"

#include <string>
#include <vector>

namespace graphs {

void incidentArcs(const Graph& g, int node, std::vector<Arc>& out) {
	out.clear();
	for (int e = 0; e < g.edgeCount(); e++) {
		const GraphEdge& edge = g.edges()[static_cast<size_t>(e)];
		if (edge.from == node) {
			out.push_back({edge.to, edge.weight, e});
		} else if (edge.to == node) {
			out.push_back({edge.from, edge.weight, e});
		}
	}
}

namespace {

struct DfsFrame {
	int node;
	int parentEdge; // the edge the search came through, -1 at a root
	std::vector<Arc> arcs;
	size_t next = 0;
};

// Two depth-first searches with explicit stacks. The first finishes the nodes (label = finish
// number); the second walks the reversed edges from the node finished last, and everything it reaches
// that has no component yet is one component (group). The edges it uses are marked.
Generator<Event> kosaraju(GraphTracer& t, const Graph& g) {
	int n = g.nodeCount();
	std::vector<bool> seen(static_cast<size_t>(n), false);
	std::vector<int> order; // finishing order
	for (int root = 0; root < n; root++) {
		if (seen[static_cast<size_t>(root)]) {
			continue;
		}
		std::vector<DfsFrame> frames;
		auto enter = [&](int v) {
			DfsFrame frame{v, -1, {}, 0};
			g.neighbors(v, frame.arcs);
			frames.push_back(std::move(frame));
			seen[static_cast<size_t>(v)] = true;
		};
		t.beginStep();
		co_yield t.call(0, root, -1, -1, 0);
		enter(root);
		co_yield t.mark(root, NodeMark::Frontier, 1);
		while (!frames.empty()) {
			if (frames.back().next < frames.back().arcs.size()) {
				int w = frames.back().arcs[frames.back().next++].to;
				if (!seen[static_cast<size_t>(w)]) {
					t.beginStep();
					co_yield t.call(0, w, -1, -1, 1);
					enter(w);
					co_yield t.mark(w, NodeMark::Frontier, 1);
				}
				continue;
			}
			int v = frames.back().node;
			frames.pop_back();
			order.push_back(v);
			co_yield t.label(v, static_cast<long long>(order.size()), 2);
			co_yield t.mark(v, NodeMark::Visited, 2);
			co_yield t.ret(frames.empty() ? 0 : 1);
		}
	}
	co_yield t.message("Second pass: follow the edges backwards, starting with the last node finished", 3);
	int components = 0;
	for (auto it = order.rbegin(); it != order.rend(); ++it) {
		int root = *it;
		if (t.groupOf(root) >= 0) {
			continue;
		}
		std::vector<DfsFrame> frames;
		auto enter = [&](int v) {
			DfsFrame frame{v, -1, {}, 0};
			g.predecessors(v, frame.arcs);
			frames.push_back(std::move(frame));
		};
		t.beginStep();
		co_yield t.call(1, root, components, -1, 4);
		enter(root);
		co_yield t.group(root, components, 5);
		while (!frames.empty()) {
			if (frames.back().next < frames.back().arcs.size()) {
				const Arc arc = frames.back().arcs[frames.back().next++];
				if (t.groupOf(arc.to) < 0) {
					t.beginStep();
					co_yield t.markEdge(arc.edge, EdgeMark::Tree, 6);
					co_yield t.call(1, arc.to, components, -1, 6);
					enter(arc.to);
					co_yield t.group(arc.to, components, 5);
				}
				continue;
			}
			frames.pop_back();
			co_yield t.ret(frames.empty() ? 4 : 6);
		}
		components++;
	}
	co_yield t.message(std::to_string(components) + " strongly connected components", 4);
}

// Tarjan's low-link search on the undirected graph. distance = discovery index, label = low-link.
// Cut vertices get the Path mark, bridges the Tree edge mark; the other DFS tree edges go back to
// None when their child returns.
Generator<Event> articulation(GraphTracer& t, const Graph& g) {
	int n = g.nodeCount();
	std::vector<bool> cut(static_cast<size_t>(n), false);
	long long counter = 0;
	auto disc = [&t](int v) { return t.distanceOf(v); };
	auto low = [&t](int v) { return t.labelOf(v); };
	for (int root = 0; root < n; root++) {
		if (disc(root) < INF_DISTANCE) {
			continue;
		}
		std::vector<DfsFrame> frames;
		int children = 0; // DFS children of the root
		auto enter = [&](int v, int parent, int edge) {
			DfsFrame frame{v, edge, {}, 0};
			incidentArcs(g, v, frame.arcs);
			frames.push_back(std::move(frame));
			return t.reach(v, parent, counter, 1);
		};
		t.beginStep();
		co_yield t.call(0, root, -1, -1, 0);
		co_yield enter(root, -1, -1);
		co_yield t.label(root, counter++, 1);
		while (!frames.empty()) {
			int v = frames.back().node;
			if (frames.back().next < frames.back().arcs.size()) {
				const Arc arc = frames.back().arcs[frames.back().next++];
				if (arc.edge == frames.back().parentEdge) {
					continue; // not back along the same edge (a parallel edge does count)
				}
				int w = arc.to;
				if (disc(w) >= INF_DISTANCE) {
					children += frames.size() == 1 ? 1 : 0;
					t.beginStep();
					co_yield t.markEdge(arc.edge, EdgeMark::Candidate, 3);
					co_yield t.call(0, w, -1, -1, 3);
					co_yield enter(w, v, arc.edge);
					co_yield t.label(w, counter++, 1);
				} else if (disc(w) < low(v)) {
					co_yield t.label(v, disc(w), 6);
				}
				continue;
			}
			// All edges of v done
			int parentEdge = frames.back().parentEdge;
			frames.pop_back();
			if (frames.empty()) {
				cut[static_cast<size_t>(v)] = children >= 2;
				co_yield t.mark(v, cut[static_cast<size_t>(v)] ? NodeMark::Path : NodeMark::Visited, 7);
				co_yield t.ret(0);
				continue;
			}
			if (!cut[static_cast<size_t>(v)]) {
				co_yield t.mark(v, NodeMark::Visited, 2);
			}
			co_yield t.ret(3);
			int parent = frames.back().node;
			if (low(v) < low(parent)) {
				co_yield t.label(parent, low(v), 3);
			}
			if (low(v) > disc(parent)) {
				co_yield t.markEdge(parentEdge, EdgeMark::Tree, 4);
			} else {
				co_yield t.markEdge(parentEdge, EdgeMark::None, 3);
			}
			if (low(v) >= disc(parent) && frames.size() > 1 && !cut[static_cast<size_t>(parent)]) {
				cut[static_cast<size_t>(parent)] = true;
				co_yield t.mark(parent, NodeMark::Path, 5);
			}
		}
	}
	std::string cuts;
	int cutCount = 0;
	for (int v = 0; v < n; v++) {
		if (cut[static_cast<size_t>(v)]) {
			cuts += " " + Graph::nodeName(v);
			cutCount++;
		}
	}
	std::string bridges;
	int bridgeCount = 0;
	for (int e = 0; e < g.edgeCount(); e++) {
		if (t.edgeMarkOf(e) == EdgeMark::Tree) {
			const GraphEdge& edge = g.edges()[static_cast<size_t>(e)];
			bridges += " " + Graph::nodeName(edge.from) + "-" + Graph::nodeName(edge.to);
			bridgeCount++;
		}
	}
	co_yield t.message(std::to_string(cutCount) + " cut vertices" + (cutCount > 0 ? ":" + cuts : "") + ", " +
	                       std::to_string(bridgeCount) + " bridges" + (bridgeCount > 0 ? ":" + bridges : ""),
	                   7);
}

} // namespace

std::vector<GraphAlgorithm> connectivityAlgorithms() {
	return {
	    {
	        .id = "kosaraju",
	        .name = "Kosaraju SCC",
	        .family = "Directed graphs",
	        .description = "Finds the strongly connected components with two depth-first searches. The "
	                       "first only records the order in which nodes finish (shown on the node). The "
	                       "second follows the edges backwards, starting from the node that finished last: "
	                       "everything it reaches without a component yet is one component (one colour).",
	        .pseudocode = {"for each node not marked: dfs1(v)",
	                       "dfs1(v): mark v; for each edge v -> w: if w not marked: dfs1(w)",
	                       "  v is finished: append it to the order",
	                       "for each node v from the last finished to the first:",
	                       "  if v has no component: dfs2(v, c); c = c + 1", "dfs2(v, c): component[v] = c",
	                       "  for each edge w -> v (backwards): if w has no component: dfs2(w, c)"},
	        .time = "O(V + E)",
	        .space = "O(V)",
	        .labelName = "finish",
	        .stepUnit = "visit",
	        .calls = {{"dfs1", {"v"}, 1, CallRange::None}, {"dfs2", {"v", "c"}, 1, CallRange::None}},
	        .run = kosaraju,
	    },
	    {
	        .id = "articulation",
	        .name = "Articulation points and bridges",
	        .family = "Connectivity",
	        .description =
	            "Finds the nodes (cut vertices) and edges (bridges) whose removal splits the graph, in one "
	            "depth-first search. Each node gets a discovery index and a low-link: the smallest index "
	            "its subtree reaches with one edge that is not the tree edge it came through. A child "
	            "that cannot reach above its parent makes the parent a cut vertex; one that cannot even "
	            "reach the parent makes the edge between them a bridge.",
	        .pseudocode = {"for each node not visited: visit(v, none)",
	                       "visit(v, p): disc[v] = low[v] = counter++",
	                       "  for each edge e = (v, w) other than p:",
	                       "    if w not visited: visit(w, e); low[v] = min(low[v], low[w])",
	                       "      if low[w] > disc[v]: e is a bridge",
	                       "      if low[w] >= disc[v] and v is not a root: v is a cut vertex",
	                       "    else: low[v] = min(low[v], disc[w])",
	                       "a root is a cut vertex when it has two or more children"},
	        .time = "O(V + E)",
	        .space = "O(V)",
	        .kind = GraphKind::Undirected,
	        .distanceName = "disc",
	        .labelName = "low",
	        .stepUnit = "visit",
	        .calls = {{"visit", {"v"}, 1, CallRange::None}},
	        .run = articulation,
	    },
	};
}

} // namespace graphs
