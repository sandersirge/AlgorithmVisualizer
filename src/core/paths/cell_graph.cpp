// Graph algorithms on the grid's cells (GridGraph): minimum spanning trees and connected components.
// The graph view's algorithms take a Graph of at most 26 nodes, so these are their own versions for
// thousands of cells; the union-find is the graph algorithms' Components.
#include "common.hpp"

#include "../graph_algorithms/common.hpp"
#include "core/grid.hpp"
#include "core/grid_graph.hpp"

#include <algorithm>
#include <deque>
#include <format>
#include <functional>
#include <numeric>
#include <optional>
#include <queue>
#include <string>
#include <tuple>
#include <utility>
#include <vector>

namespace paths {
namespace {

std::string cellText(const Grid& grid, int cell) {
	return std::format("({}, {})", grid.xOf(cell), grid.yOf(cell));
}

// Costs are shown divided by 10, as everywhere on the grid
std::string costText(long long cost) {
	return std::format("{}.{}", cost / 10, cost % 10);
}

// The run needs the grid, and a tracer made with the cell graph's edges
bool usable(GraphTracer& t, const SearchProblem& p, const GridGraph* g) {
	return p.grid != nullptr && g != nullptr &&
	       static_cast<int>(t.state().edgeMarks.size()) == g->edgeCount();
}

// The cheaper of two edges, ties by id, so every algorithm picks the same tree
bool lighter(const GridGraph& g, int a, int b) {
	return std::pair{g.edge(a).weight, a} < std::pair{g.edge(b).weight, b};
}

Generator<Event> forestDone(GraphTracer& t, const GridGraph& g, int trees, int line) {
	long long total = 0;
	for (int e = 0; e < g.edgeCount(); e++) {
		total += t.edgeMarkOf(e) == EdgeMark::Tree ? g.edge(e).weight : 0;
	}
	t.beginStep();
	co_yield t.message(trees <= 1 ? std::format("Spanning tree complete: weight {}", costText(total))
	                              : std::format("Spanning forest of {} trees (the open cells are not "
	                                            "connected): weight {}",
	                                            trees, costText(total)),
	                   line);
}

Generator<Event> gridPrim(GraphTracer& t, const SearchProblem& p) {
	std::optional<GridGraph> graph;
	if (p.grid != nullptr) {
		graph.emplace(*p.grid);
	}
	if (!usable(t, p, graph ? &*graph : nullptr)) {
		co_yield t.message("Needs the grid and its cell graph", -1);
		co_return;
	}
	const Grid& grid = *p.grid;
	const GridGraph& g = *graph;
	int n = g.nodeCount();
	std::vector<bool> inTree(static_cast<size_t>(n), false);
	using Entry = std::tuple<long long, int>; // (weight, edge)
	std::priority_queue<Entry, std::vector<Entry>, std::greater<>> queue;
	// Start at the start cell, then at every open cell not reached yet (a forest for split grids)
	std::vector<int> roots{p.start};
	for (int v = 0; v < n; v++) {
		roots.push_back(v);
	}
	int trees = 0;
	for (int root : roots) {
		if (grid.isWall(root) || inTree[static_cast<size_t>(root)]) {
			continue;
		}
		trees++;
		t.beginStep();
		if (root != p.start) {
			co_yield t.message("Not connected: start a new tree at " + cellText(grid, root), 0);
		}
		inTree[static_cast<size_t>(root)] = true;
		co_yield t.reach(root, -1, 0, 0, NodeMark::Visited);
		for (int e : g.incident(root)) {
			co_yield t.markEdge(e, EdgeMark::Candidate, 0);
			queue.emplace(g.edge(e).weight, e);
		}
		while (!queue.empty()) {
			auto [w, e] = queue.top();
			queue.pop();
			t.beginStep();
			const GridEdge& edge = g.edge(e);
			bool aIn = inTree[static_cast<size_t>(edge.a)];
			bool bIn = inTree[static_cast<size_t>(edge.b)];
			if (aIn && bIn) {
				co_yield t.markEdge(e, EdgeMark::Rejected, 3);
				continue;
			}
			int u = aIn ? edge.a : edge.b;
			int v = g.other(e, u);
			co_yield t.markEdge(e, EdgeMark::Tree, 4);
			inTree[static_cast<size_t>(v)] = true;
			co_yield t.reach(v, u, w, 4, NodeMark::Visited);
			for (int next : g.incident(v)) {
				if (!inTree[static_cast<size_t>(g.other(next, v))]) {
					co_yield t.markEdge(next, EdgeMark::Candidate, 5);
					queue.emplace(g.edge(next).weight, next);
				}
			}
		}
	}
	YIELD_FROM(forestDone(t, g, trees, 1));
}

// A merge recolours the cells that changed component; the remaining root gets its colour first
Generator<Event> recolour(GraphTracer& t, int root, std::vector<int> moved, int line) {
	if (t.groupOf(root) == -1) {
		co_yield t.group(root, root, line);
	}
	for (int node : moved) {
		co_yield t.group(node, root, line);
	}
}

Generator<Event> gridKruskal(GraphTracer& t, const SearchProblem& p) {
	std::optional<GridGraph> graph;
	if (p.grid != nullptr) {
		graph.emplace(*p.grid);
	}
	if (!usable(t, p, graph ? &*graph : nullptr)) {
		co_yield t.message("Needs the grid and its cell graph", -1);
		co_return;
	}
	const GridGraph& g = *graph;
	std::vector<int> order(static_cast<size_t>(g.edgeCount()));
	std::iota(order.begin(), order.end(), 0);
	std::ranges::sort(order, [&g](int a, int b) { return lighter(g, a, b); });
	t.beginStep();
	co_yield t.message(
	    std::format("Sorted {} edges by weight; every cell is its own component", order.size()), 0);
	graphs::Components components(g.nodeCount());
	std::vector<int> moved; // the cells of the last merge (filled by Components::merge)
	int trees = g.openCells();
	for (int e : order) {
		if (trees == 1) {
			break; // a spanning tree of V cells has V - 1 edges
		}
		const GridEdge& edge = g.edge(e);
		t.beginStep();
		co_yield t.markEdge(e, EdgeMark::Candidate, 2);
		if (components.find(edge.a) != components.find(edge.b)) {
			co_yield t.markEdge(e, EdgeMark::Tree, 3);
			int root = components.merge(edge.a, edge.b, moved);
			YIELD_FROM(recolour(t, root, moved, 3));
			trees--;
		} else {
			co_yield t.markEdge(e, EdgeMark::Rejected, 4);
		}
	}
	YIELD_FROM(forestDone(t, g, trees, 1));
}

Generator<Event> gridBoruvka(GraphTracer& t, const SearchProblem& p) {
	std::optional<GridGraph> graph;
	if (p.grid != nullptr) {
		graph.emplace(*p.grid);
	}
	if (!usable(t, p, graph ? &*graph : nullptr)) {
		co_yield t.message("Needs the grid and its cell graph", -1);
		co_return;
	}
	const GridGraph& g = *graph;
	int n = g.nodeCount();
	graphs::Components components(n);
	std::vector<int> moved; // the cells of the last merge (filled by Components::merge)
	int trees = g.openCells();
	for (int round = 1; trees > 1; round++) {
		t.beginStep();
		co_yield t.message(std::format("Round {}: {} components", round, trees), 1);
		// The cheapest edge leaving each component
		std::vector<int> cheapest(static_cast<size_t>(n), -1);
		for (int e = 0; e < g.edgeCount(); e++) {
			int a = components.find(g.edge(e).a);
			int b = components.find(g.edge(e).b);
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
		for (int c = 0; c < n; c++) {
			int e = cheapest[static_cast<size_t>(c)];
			if (e != -1 && t.edgeMarkOf(e) != EdgeMark::Candidate) {
				co_yield t.markEdge(e, EdgeMark::Candidate, 2);
			}
		}
		bool merged = false;
		for (int c = 0; c < n; c++) {
			int e = cheapest[static_cast<size_t>(c)];
			if (e == -1) {
				continue;
			}
			const GridEdge& edge = g.edge(e);
			if (components.find(edge.a) != components.find(edge.b)) {
				co_yield t.markEdge(e, EdgeMark::Tree, 3);
				int root = components.merge(edge.a, edge.b, moved);
				YIELD_FROM(recolour(t, root, moved, 4));
				trees--;
				merged = true;
			}
		}
		if (!merged) {
			break; // no edge leaves any component: the rest are not connected
		}
	}
	YIELD_FROM(forestDone(t, g, trees, 1));
}

// Breadth-first flood fills: each component gets its number as its group, the fill its tree edges
Generator<Event> gridComponents(GraphTracer& t, const SearchProblem& p) {
	std::optional<GridGraph> graph;
	if (p.grid != nullptr) {
		graph.emplace(*p.grid);
	}
	if (!usable(t, p, graph ? &*graph : nullptr)) {
		co_yield t.message("Needs the grid and its cell graph", -1);
		co_return;
	}
	const Grid& grid = *p.grid;
	const GridGraph& g = *graph;
	int n = g.nodeCount();
	std::vector<int> roots{p.start};
	for (int v = 0; v < n; v++) {
		roots.push_back(v);
	}
	int count = 0;
	for (int root : roots) {
		if (grid.isWall(root) || t.groupOf(root) != -1) {
			continue;
		}
		int k = count++;
		t.beginStep();
		co_yield t.message(std::format("Component {} starts at {}", k + 1, cellText(grid, root)), 1);
		co_yield t.group(root, k, 1);
		co_yield t.mark(root, NodeMark::Frontier, 1);
		std::deque<int> queue{root};
		int size = 1;
		while (!queue.empty()) {
			int u = queue.front();
			queue.pop_front();
			co_yield t.mark(u, NodeMark::Visited, 2);
			for (int e : g.incident(u)) {
				int v = g.other(e, u);
				if (t.groupOf(v) == -1) {
					co_yield t.group(v, k, 3);
					co_yield t.mark(v, NodeMark::Frontier, 3);
					co_yield t.markEdge(e, EdgeMark::Tree, 3);
					queue.push_back(v);
					size++;
				}
			}
		}
		co_yield t.message(std::format("Component {}: {} cells", k + 1, size), 4);
	}
	t.beginStep();
	co_yield t.message(count == 1 ? std::string("Done: the open cells form 1 component")
	                              : std::format("Done: the open cells form {} components", count),
	                   5);
}

} // namespace

std::vector<PathAlgorithm> cellGraphAlgorithms() {
	constexpr std::string_view FAMILY = "Graph algorithms on the grid";
	return {
	    {
	        .id = "grid_prim",
	        .name = "Prim (spanning tree)",
	        .family = FAMILY,
	        .description = "The open cells as a graph: an edge between neighbouring cells, weighing the "
	                       "move (the mean of both cells' weights). Prim grows one minimum spanning tree "
	                       "from the start, always adding the cheapest edge (from a priority queue of "
	                       "candidates) that reaches a new cell; a new tree starts in every part the "
	                       "first cannot reach.",
	        .pseudocode = {"tree = {start}; queue = edges of start", "while the queue is not empty:",
	                       "  e = the cheapest edge in the queue", "  if both ends are in the tree: drop e",
	                       "  else: add e and its new cell v to the tree",
	                       "    queue the edges from v to cells outside"},
	        .time = "O(E log V)",
	        .space = "O(E)",
	        .optimality = Optimality::None,
	        .gridOnly = true,
	        .cellGraph = true,
	        .stepUnit = "edge",
	        .run = gridPrim,
	    },
	    {
	        .id = "grid_kruskal",
	        .name = "Kruskal (spanning tree)",
	        .family = FAMILY,
	        .description = "The open cells as a graph (edges between neighbours, weighing the move). "
	                       "Kruskal takes the edges from cheapest to most expensive and keeps one when it "
	                       "joins two different components (colours), using union-find; an edge inside "
	                       "one component would close a cycle. On an unweighted grid all straight edges "
	                       "cost the same, so it fills in index order.",
	        .pseudocode = {"sort the edges by weight", "every cell is its own component",
	                       "for each edge (u, v):",
	                       "  if u and v are in different components: keep it, merge them",
	                       "  else: drop it (it would close a cycle)"},
	        .time = "O(E log E)",
	        .space = "O(V)",
	        .optimality = Optimality::None,
	        .gridOnly = true,
	        .cellGraph = true,
	        .stepUnit = "edge",
	        .run = gridKruskal,
	    },
	    {
	        .id = "grid_boruvka",
	        .name = "Boruvka (spanning tree)",
	        .family = FAMILY,
	        .description = "The open cells as a graph (edges between neighbours, weighing the move). In "
	                       "each round every component (colour) picks its cheapest outgoing edge and all of "
	                       "them are added at once, so the number of components at least halves per "
	                       "round: few rounds even on thousands of cells.",
	        .pseudocode = {"every cell is its own component", "while there is more than one component:",
	                       "  for each component: find its cheapest outgoing edge", "  add all those edges",
	                       "  merge the components they connect"},
	        .time = "O(E log V)",
	        .space = "O(V)",
	        .optimality = Optimality::None,
	        .gridOnly = true,
	        .cellGraph = true,
	        .stepUnit = "round",
	        .run = gridBoruvka,
	    },
	    {
	        .id = "grid_components",
	        .name = "Connected components",
	        .family = FAMILY,
	        .description = "Which open cells can reach each other: a breadth-first flood fill from every "
	                       "cell that has no component yet (the start's first) gives each region its own "
	                       "colour. The fill's tree edges are drawn. Walls cut the grid into regions (a "
	                       "diagonal move never joins two: it needs both cells beside it open).",
	        .pseudocode = {"for each open cell without a component (the start first):",
	                       "  new component k: label the cell, queue it",
	                       "  while the queue is not empty: u = pop",
	                       "    each unlabelled neighbour v: label it k, queue it (tree edge)",
	                       "  the component is complete", "done: the number of components"},
	        .time = "O(V + E)",
	        .space = "O(V)",
	        .optimality = Optimality::None,
	        .gridOnly = true,
	        .cellGraph = true,
	        .stepUnit = "component",
	        .run = gridComponents,
	    },
	};
}

} // namespace paths
