// Graph colouring (greedy, DSatur) and the bipartiteness check (2-colouring by BFS). Edges count as
// undirected; a node's group is its colour.
#include "common.hpp"

#include <algorithm>
#include <deque>
#include <string>
#include <vector>

namespace graphs {
namespace {

std::string colourCount(int colours) {
	return std::to_string(colours) + (colours == 1 ? " colour" : " colours");
}

// The smallest colour not in `taken`
int smallestFree(const std::vector<bool>& taken) {
	int c = 0;
	while (c < static_cast<int>(taken.size()) && taken[static_cast<size_t>(c)]) {
		c++;
	}
	return c;
}

Generator<Event> greedyColouring(GraphTracer& t, const Graph& g) {
	int n = g.nodeCount();
	std::vector<int> colour(static_cast<size_t>(n), -1);
	std::vector<Arc> arcs;
	int colours = 0;
	for (int v = 0; v < n; v++) {
		t.beginStep();
		co_yield t.mark(v, NodeMark::Frontier, 0);
		incidentArcs(g, v, arcs);
		std::vector<bool> taken(static_cast<size_t>(n), false);
		for (const Arc& arc : arcs) {
			int c = colour[static_cast<size_t>(arc.to)];
			if (c >= 0) {
				taken[static_cast<size_t>(c)] = true;
				co_yield t.markEdge(arc.edge, EdgeMark::Candidate, 1);
			}
		}
		int c = smallestFree(taken);
		colour[static_cast<size_t>(v)] = c;
		colours = std::max(colours, c + 1);
		co_yield t.group(v, c, 2);
		co_yield t.mark(v, NodeMark::Visited, 2);
		for (const Arc& arc : arcs) {
			if (t.edgeMarkOf(arc.edge) == EdgeMark::Candidate) {
				co_yield t.markEdge(arc.edge, EdgeMark::None, 2);
			}
		}
	}
	co_yield t.message("Proper colouring with " + colourCount(colours), 3);
}

// label = saturation: the number of different colours among the node's neighbours
Generator<Event> dsatur(GraphTracer& t, const Graph& g) {
	int n = g.nodeCount();
	std::vector<int> colour(static_cast<size_t>(n), -1);
	std::vector<int> degree(static_cast<size_t>(n));
	// seen[v][c]: a neighbour of v has colour c
	std::vector<std::vector<bool>> seen(static_cast<size_t>(n),
	                                    std::vector<bool>(static_cast<size_t>(n), false));
	std::vector<Arc> arcs;
	for (int v = 0; v < n; v++) {
		incidentArcs(g, v, arcs);
		degree[static_cast<size_t>(v)] = static_cast<int>(arcs.size());
		co_yield t.label(v, 0, 0);
	}
	int colours = 0;
	for (int step = 0; step < n; step++) {
		// Highest saturation, then most edges, then the first node
		int v = -1;
		for (int u = 0; u < n; u++) {
			if (colour[static_cast<size_t>(u)] >= 0) {
				continue;
			}
			if (v < 0 || t.labelOf(u) > t.labelOf(v) ||
			    (t.labelOf(u) == t.labelOf(v) &&
			     degree[static_cast<size_t>(u)] > degree[static_cast<size_t>(v)])) {
				v = u;
			}
		}
		t.beginStep();
		co_yield t.mark(v, NodeMark::Frontier, 1);
		int c = smallestFree(seen[static_cast<size_t>(v)]);
		colour[static_cast<size_t>(v)] = c;
		colours = std::max(colours, c + 1);
		co_yield t.group(v, c, 2);
		co_yield t.mark(v, NodeMark::Visited, 2);
		incidentArcs(g, v, arcs);
		for (const Arc& arc : arcs) {
			int w = arc.to;
			if (colour[static_cast<size_t>(w)] < 0 && !seen[static_cast<size_t>(w)][static_cast<size_t>(c)]) {
				seen[static_cast<size_t>(w)][static_cast<size_t>(c)] = true;
				co_yield t.label(w, t.labelOf(w) + 1, 3);
			}
		}
	}
	co_yield t.message("Proper colouring with " + colourCount(colours), 4);
}

// Breadth-first search that gives the two ends of every edge different sides (groups 0 and 1);
// distance = depth in the search tree. An edge inside one side closes an odd cycle, which is shown.
Generator<Event> bipartite(GraphTracer& t, const Graph& g) {
	int n = g.nodeCount();
	if (n == 0) {
		co_return;
	}
	std::vector<int> parentEdge(static_cast<size_t>(n), -1);
	std::vector<int> roots{g.start()};
	for (int v = 0; v < n; v++) {
		roots.push_back(v);
	}
	std::vector<Arc> arcs;
	std::deque<int> queue;
	for (int root : roots) {
		if (t.groupOf(root) >= 0) {
			continue;
		}
		t.beginStep();
		co_yield t.reach(root, -1, 0, 0);
		co_yield t.group(root, 0, 0);
		queue.push_back(root);
		while (!queue.empty()) {
			int u = queue.front();
			queue.pop_front();
			t.beginStep();
			co_yield t.mark(u, NodeMark::Visited, 1);
			incidentArcs(g, u, arcs);
			for (const Arc& arc : arcs) {
				int w = arc.to;
				if (t.groupOf(w) < 0) {
					parentEdge[static_cast<size_t>(w)] = arc.edge;
					co_yield t.reach(w, u, t.distanceOf(u) + 1, 2);
					co_yield t.group(w, 1 - t.groupOf(u), 2);
					co_yield t.markEdge(arc.edge, EdgeMark::Tree, 2);
					queue.push_back(w);
				} else if (t.groupOf(w) == t.groupOf(u)) {
					co_yield t.markEdge(arc.edge, EdgeMark::Rejected, 3);
					// The tree paths from u and w up to the first node they share
					std::vector<int> up{u};
					while (t.parentOf(up.back()) >= 0) {
						up.push_back(t.parentOf(up.back()));
					}
					std::vector<int> down{w};
					while (std::ranges::find(up, down.back()) == up.end()) {
						down.push_back(t.parentOf(down.back()));
					}
					// u .. meeting point .. w
					std::vector<int> cycle(up.begin(), std::ranges::find(up, down.back()) + 1);
					cycle.insert(cycle.end(), down.rbegin() + 1, down.rend());
					for (int x : cycle) {
						co_yield t.mark(x, NodeMark::Path, 4);
					}
					for (size_t i = 0; i + 1 < cycle.size(); i++) {
						// Consecutive cycle nodes are a child and its parent
						int child = t.parentOf(cycle[i]) == cycle[i + 1] ? cycle[i] : cycle[i + 1];
						co_yield t.markEdge(parentEdge[static_cast<size_t>(child)], EdgeMark::Rejected, 4);
					}
					t.setPath(cycle);
					std::string names;
					for (int x : cycle) {
						names += " " + Graph::nodeName(x);
					}
					co_yield t.message("Not bipartite: odd cycle" + names + " (" +
					                       std::to_string(cycle.size()) + " edges)",
					                   4);
					co_return;
				}
			}
		}
	}
	std::string sides[2];
	for (int v = 0; v < n; v++) {
		sides[t.groupOf(v)] += " " + Graph::nodeName(v);
	}
	co_yield t.message("Bipartite: sides" + sides[0] + " and" + sides[1], 5);
}

} // namespace

std::vector<GraphAlgorithm> colouringAlgorithms() {
	return {
	    {
	        .id = "greedy_colouring",
	        .name = "Greedy colouring",
	        .family = "Colouring",
	        .description = "Colours the nodes so that the two ends of every edge differ. Takes the nodes in "
	                       "order (A, B, C, ...) and gives each the smallest colour that none of its "
	                       "already coloured neighbours has. Fast, but the order matters: it can use many "
	                       "more colours than needed.",
	        .pseudocode = {"for each node v in order A, B, C, ...:",
	                       "  look at the colours of v's coloured neighbours",
	                       "  give v the smallest colour none of them has",
	                       "the number of colours used (at least the chromatic number)"},
	        .time = "O(V + E)",
	        .space = "O(V)",
	        .kind = GraphKind::Undirected,
	        .stepUnit = "node",
	        .run = greedyColouring,
	    },
	    {
	        .id = "dsatur",
	        .name = "DSatur colouring",
	        .family = "Colouring",
	        .description = "Greedy colouring in a smarter order: always colours next the node whose "
	                       "neighbours already have the most different colours (its saturation, shown on the "
	                       "node), ties broken by the number of edges. The most constrained node goes first, "
	                       "which usually needs fewer colours than the plain order.",
	        .pseudocode = {"saturation of every node = 0",
	                       "v = the uncoloured node with the highest saturation (ties: most edges)",
	                       "  give v the smallest colour none of its neighbours has",
	                       "  uncoloured neighbours that had not seen this colour: saturation + 1",
	                       "the number of colours used"},
	        .time = "O(V^2 + E)",
	        .space = "O(V^2)",
	        .kind = GraphKind::Undirected,
	        .labelName = "sat",
	        .stepUnit = "node",
	        .run = dsatur,
	    },
	    {
	        .id = "bipartite",
	        .name = "Bipartiteness check",
	        .family = "Colouring",
	        .description = "Can the nodes be split into two sides so that every edge goes from one side to "
	                       "the other? A breadth-first search puts each new node on the other side than the "
	                       "node it came from. An edge between two nodes of the same side closes a cycle of "
	                       "odd length, and then it is impossible.",
	        .pseudocode = {"for each node without a side: side[v] = 0; queue = [v]", "  u = queue.pop()",
	                       "  for each edge (u, w): if w has no side: side[w] = 1 - side[u]; queue w",
	                       "    elif side[w] == side[u]: the edge stays inside one side",
	                       "      tree paths from u and w to where they meet + the edge = an odd cycle",
	                       "every edge joins the two sides: bipartite"},
	        .time = "O(V + E)",
	        .space = "O(V)",
	        .kind = GraphKind::Undirected,
	        .distanceName = "depth",
	        .stepUnit = "node",
	        .run = bipartite,
	    },
	};
}

} // namespace graphs
