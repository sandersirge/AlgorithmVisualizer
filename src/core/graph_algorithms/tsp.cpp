// Travelling salesman heuristics: nearest neighbour and 2-opt. The graph does not have to be
// complete: the distance between two nodes is their shortest-path distance (edges both ways), so a
// leg of the tour may pass through other nodes. The edges of all legs are marked. Negative weights and
// split graphs have no tour.
#include "common.hpp"

#include <algorithm>
#include <string>
#include <utility>
#include <vector>

namespace graphs {
namespace {

// All-pairs shortest paths over the undirected edges (Floyd-Warshall) with next hops
struct Metric {
	int n = 0;
	std::vector<long long> dist;
	std::vector<int> next;   // first node after i on the way to j
	std::vector<int> direct; // the cheapest edge between i and j (first by id), -1 = none

	long long at(int i, int j) const {
		return dist[static_cast<size_t>(i) * static_cast<size_t>(n) + static_cast<size_t>(j)];
	}

	// The edges of the shortest path from a to b
	std::vector<int> leg(int a, int b) const {
		std::vector<int> edges;
		for (int x = a; x != b;) {
			int h = next[static_cast<size_t>(x) * static_cast<size_t>(n) + static_cast<size_t>(b)];
			edges.push_back(direct[static_cast<size_t>(x) * static_cast<size_t>(n) + static_cast<size_t>(h)]);
			x = h;
		}
		return edges;
	}

	long long tourCost(const std::vector<int>& tour) const {
		long long cost = 0;
		for (size_t i = 0; i < tour.size(); i++) {
			cost += at(tour[i], tour[(i + 1) % tour.size()]);
		}
		return cost;
	}
};

Metric metricOf(const Graph& g) {
	Metric m;
	int n = g.nodeCount();
	m.n = n;
	auto cell = [n](int i, int j) {
		return static_cast<size_t>(i) * static_cast<size_t>(n) + static_cast<size_t>(j);
	};
	m.dist.assign(static_cast<size_t>(n) * static_cast<size_t>(n), INF_DISTANCE);
	m.next.assign(m.dist.size(), -1);
	m.direct.assign(m.dist.size(), -1);
	for (int i = 0; i < n; i++) {
		m.dist[cell(i, i)] = 0;
		m.next[cell(i, i)] = i;
	}
	for (int e = 0; e < g.edgeCount(); e++) {
		const GraphEdge& edge = g.edges()[static_cast<size_t>(e)];
		for (auto [a, b] : {std::pair{edge.from, edge.to}, std::pair{edge.to, edge.from}}) {
			if (edge.weight < m.dist[cell(a, b)]) {
				m.dist[cell(a, b)] = edge.weight;
				m.next[cell(a, b)] = b;
				m.direct[cell(a, b)] = e;
			}
		}
	}
	for (int k = 0; k < n; k++) {
		for (int i = 0; i < n; i++) {
			for (int j = 0; j < n; j++) {
				long long ik = m.dist[cell(i, k)];
				long long kj = m.dist[cell(k, j)];
				if (ik < INF_DISTANCE && kj < INF_DISTANCE && ik + kj < m.dist[cell(i, j)]) {
					m.dist[cell(i, j)] = ik + kj;
					m.next[cell(i, j)] = m.next[cell(i, k)];
				}
			}
		}
	}
	return m;
}

// Why there is no tour, or empty when there is one
std::string noTour(const Graph& g, const Metric& m) {
	if (g.hasNegativeWeight()) {
		return "Negative weights: a tour could go back and forth forever. The heuristics need weights >= 0";
	}
	for (int v = 0; v < g.nodeCount(); v++) {
		if (m.at(g.start(), v) >= INF_DISTANCE) {
			return Graph::nodeName(v) + " cannot be reached from " + Graph::nodeName(g.start()) +
			       ": the graph is not connected, there is no tour";
		}
	}
	return {};
}

// From the start, always on to the closest node not visited yet (ties: the first)
std::vector<int> nearestTour(const Graph& g, const Metric& m) {
	int n = g.nodeCount();
	std::vector<int> tour{g.start()};
	std::vector<bool> inTour(static_cast<size_t>(n), false);
	inTour[static_cast<size_t>(g.start())] = true;
	while (static_cast<int>(tour.size()) < n) {
		int v = tour.back();
		int best = -1;
		for (int w = 0; w < n; w++) {
			if (!inTour[static_cast<size_t>(w)] && (best < 0 || m.at(v, w) < m.at(v, best))) {
				best = w;
			}
		}
		inTour[static_cast<size_t>(best)] = true;
		tour.push_back(best);
	}
	return tour;
}

// How many legs of the tour use each edge
std::vector<int> edgeUses(const Graph& g, const Metric& m, const std::vector<int>& tour) {
	std::vector<int> uses(static_cast<size_t>(g.edgeCount()), 0);
	for (size_t i = 0; i < tour.size(); i++) {
		for (int e : m.leg(tour[i], tour[(i + 1) % tour.size()])) {
			uses[static_cast<size_t>(e)]++;
		}
	}
	return uses;
}

// Marks the edges that the tour now uses and unmarks the ones it no longer uses
Generator<Event> showEdges(GraphTracer& t, std::vector<int> uses, int line) {
	for (int e = 0; e < static_cast<int>(uses.size()); e++) {
		bool on = uses[static_cast<size_t>(e)] > 0;
		if (on != (t.edgeMarkOf(e) == EdgeMark::Tree)) {
			co_yield t.markEdge(e, on ? EdgeMark::Tree : EdgeMark::None, line);
		}
	}
}

std::string tourText(const std::vector<int>& tour) {
	std::string text;
	for (int v : tour) {
		text += " " + Graph::nodeName(v);
	}
	return text + " " + Graph::nodeName(tour.front());
}

std::string legText(int a, int b) {
	return Graph::nodeName(a) + "-" + Graph::nodeName(b);
}

// distance = position in the tour
Generator<Event> nearestNeighbour(GraphTracer& t, const Graph& g) {
	int n = g.nodeCount();
	if (n == 0) {
		co_return;
	}
	Metric m = metricOf(g);
	if (std::string why = noTour(g, m); !why.empty()) {
		co_yield t.message(why, 0);
		co_return;
	}
	co_yield t.message("Distances = shortest paths: a leg may pass through other nodes", 0);
	std::vector<int> tour = nearestTour(g, m);
	std::vector<int> uses(static_cast<size_t>(g.edgeCount()), 0);
	t.beginStep();
	co_yield t.reach(tour[0], -1, 0, 1, NodeMark::Visited);
	for (int i = 1; i <= n; i++) {
		int v = tour[static_cast<size_t>(i - 1)];
		int w = tour[static_cast<size_t>(i % n)];
		t.beginStep();
		if (i < n) {
			co_yield t.reach(w, v, i, 3, NodeMark::Visited);
		}
		for (int e : m.leg(v, w)) {
			uses[static_cast<size_t>(e)]++;
		}
		YIELD_FROM(showEdges(t, uses, i < n ? 4 : 5));
	}
	t.setPath([&] {
		std::vector<int> closed = tour;
		closed.push_back(tour.front());
		return closed;
	}());
	co_yield t.message("Tour" + tourText(tour) + ": cost " + std::to_string(m.tourCost(tour)), 5);
}

// First the nearest neighbour tour, then 2-opt moves: two legs a-b and c-d are replaced by a-c and
// b-d (the part from b to c is reversed) while that makes the tour shorter
Generator<Event> twoOpt(GraphTracer& t, const Graph& g) {
	int n = g.nodeCount();
	if (n == 0) {
		co_return;
	}
	Metric m = metricOf(g);
	if (std::string why = noTour(g, m); !why.empty()) {
		co_yield t.message(why, 0);
		co_return;
	}
	co_yield t.message("Distances = shortest paths: a leg may pass through other nodes", 0);
	std::vector<int> tour = nearestTour(g, m);
	t.beginStep();
	for (int i = 0; i < n; i++) {
		co_yield t.reach(tour[static_cast<size_t>(i)], i > 0 ? tour[static_cast<size_t>(i - 1)] : -1, i, 1,
		                 NodeMark::Visited);
	}
	YIELD_FROM(showEdges(t, edgeUses(g, m, tour), 1));
	long long first = m.tourCost(tour);
	long long cost = first;
	co_yield t.message("Nearest neighbour tour: cost " + std::to_string(cost), 1);
	bool improved = true;
	for (int pass = 1; improved; pass++) {
		improved = false;
		co_yield t.message("Pass " + std::to_string(pass) + ": cost " + std::to_string(cost), 2);
		for (int i = 0; i + 2 < n; i++) {
			for (int j = i + 2; j < n; j++) {
				if (i == 0 && j == n - 1) {
					continue; // the two legs meet at the start node
				}
				int a = tour[static_cast<size_t>(i)];
				int b = tour[static_cast<size_t>(i + 1)];
				int c = tour[static_cast<size_t>(j)];
				int d = tour[static_cast<size_t>((j + 1) % n)];
				long long delta = m.at(a, c) + m.at(b, d) - m.at(a, b) - m.at(c, d);
				if (delta >= 0) {
					continue;
				}
				t.beginStep();
				co_yield t.message("Replace " + legText(a, b) + " and " + legText(c, d) + " by " +
				                       legText(a, c) + " and " + legText(b, d) + ": cost " +
				                       std::to_string(cost) + " -> " + std::to_string(cost + delta),
				                   5);
				std::reverse(tour.begin() + i + 1, tour.begin() + j + 1);
				cost += delta;
				improved = true;
				YIELD_FROM(showEdges(t, edgeUses(g, m, tour), 5));
				for (int k = i + 1; k <= j; k++) {
					co_yield t.reach(tour[static_cast<size_t>(k)], tour[static_cast<size_t>(k - 1)], k, 5,
					                 NodeMark::Visited);
				}
			}
		}
	}
	t.setPath([&] {
		std::vector<int> closed = tour;
		closed.push_back(tour.front());
		return closed;
	}());
	co_yield t.message("2-optimal tour" + tourText(tour) + ": cost " + std::to_string(cost) +
	                       " (nearest neighbour: " + std::to_string(first) + ")",
	                   6);
}

} // namespace

std::vector<GraphAlgorithm> tspAlgorithms() {
	return {
	    {
	        .id = "tsp_nearest",
	        .name = "TSP: nearest neighbour",
	        .family = "Walks and tours",
	        .description =
	            "A short round trip through every node (travelling salesman), found greedily: from the "
	            "start, always go on to the closest node not visited yet, and at the end back to the "
	            "start. Distances are shortest-path distances, so missing edges are detours through other "
	            "nodes. Fast, but the last legs are often long.",
	        .pseudocode = {"dist = shortest-path distances between all pairs", "tour = [start]",
	                       "while some node is not in the tour:",
	                       "  w = the closest node to the last one that is not in the tour",
	                       "  append w (the leg follows the shortest path)", "go back to the start"},
	        .time = "O(V^3)",
	        .space = "O(V^2)",
	        .kind = GraphKind::Undirected,
	        .negativeWeights = false,
	        .distanceName = "#",
	        .stepUnit = "leg",
	        .run = nearestNeighbour,
	    },
	    {
	        .id = "tsp_2opt",
	        .name = "TSP: 2-opt",
	        .family = "Walks and tours",
	        .description =
	            "Improves the nearest neighbour tour: whenever replacing two legs a-b and c-d by a-c and "
	            "b-d makes the tour shorter (usually where it crosses itself), reverse the part between "
	            "them. Repeats until no such move helps: a local optimum, not always the best tour.",
	        .pseudocode = {"dist = shortest-path distances between all pairs",
	                       "tour = the nearest neighbour tour",
	                       "repeat until a pass changes nothing:", "  for each two legs a-b and c-d:",
	                       "    if dist(a, c) + dist(b, d) < dist(a, b) + dist(c, d):",
	                       "      reverse the tour from b to c (legs a-c and b-d)", "the tour is 2-optimal"},
	        .time = "O(V^3) + O(V^2) per pass",
	        .space = "O(V^2)",
	        .kind = GraphKind::Undirected,
	        .negativeWeights = false,
	        .distanceName = "#",
	        .stepUnit = "move",
	        .run = twoOpt,
	    },
	};
}

} // namespace graphs
