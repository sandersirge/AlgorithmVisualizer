// The milestone 3.5 graph algorithms (except flows) on preset and random graphs, against brute force
// and simple references: articulation points and bridges, Kosaraju, Hierholzer, greedy and DSatur
// colouring, the bipartiteness check and the TSP heuristics. Every run must also replay and undo
// exactly. Mirrored by web/src/app/core/graph-more.spec.ts.
#include "call_check.hpp"
#include "check.hpp"
#include "core/graph.hpp"
#include "core/graph_algorithms.hpp"
#include "core/random.hpp"

#include <algorithm>
#include <deque>
#include <format>
#include <functional>
#include <memory>
#include <numeric>
#include <set>
#include <string>
#include <vector>

using test::check;

namespace {

struct Case {
	std::string name;
	Graph graph;
};

Graph randomGraph(Rng& rng, int nodes, double density, int minWeight, int maxWeight, bool directed) {
	Graph g;
	g.setDirected(directed);
	for (int i = 0; i < nodes; i++) {
		// Separate statements: compilers evaluate function arguments in different orders
		float x = static_cast<float>(rng.uniform(0, 1000)) / 1000.f;
		float y = static_cast<float>(rng.uniform(0, 1000)) / 1000.f;
		g.addNode(x, y);
	}
	for (int u = 0; u < nodes; u++) {
		for (int v = 0; v < nodes; v++) {
			if (u != v && (directed || u < v) && rng.chance(density)) {
				g.addEdge(u, v, rng.uniform(minWeight, maxWeight));
			}
		}
	}
	return g;
}

// A random walk that only takes new edges, so its edges have an Euler path (a circuit when the edge
// back to the first node could be added)
Graph walkGraph(Rng& rng, int nodes, int steps, bool directed, bool closed) {
	Graph g;
	g.setDirected(directed);
	for (int i = 0; i < nodes; i++) {
		float x = static_cast<float>(rng.uniform(0, 1000)) / 1000.f;
		float y = static_cast<float>(rng.uniform(0, 1000)) / 1000.f;
		g.addNode(x, y);
	}
	int at = 0;
	for (int step = 0; step < steps; step++) {
		for (int attempt = 0; attempt < 10; attempt++) {
			int w = rng.uniform(0, nodes - 1);
			if (w != at && g.findEdge(at, w) < 0) {
				g.addEdge(at, w, rng.uniform(1, 9));
				at = w;
				break;
			}
		}
	}
	if (closed && at != 0 && g.findEdge(at, 0) < 0) {
		g.addEdge(at, 0, rng.uniform(1, 9));
	}
	return g;
}

std::vector<Case> cases() {
	std::vector<Case> all;
	for (GraphPreset preset : ALL_PRESETS) {
		for (int nodes : {2, 6, 11, 18}) {
			for (std::uint64_t seed : {1u, 2u, 3u}) {
				for (bool directed : {false, true}) {
					all.push_back({std::format("{} n={} seed {}{}", presetName(preset), nodes, seed,
					                           directed ? " directed" : ""),
					               makeGraph(preset, nodes, directed, seed)});
				}
			}
		}
	}
	Rng rng(35);
	for (int round = 0; round < 150; round++) {
		int nodes = rng.uniform(1, 9);
		double density = 0.1 * rng.uniform(1, 6);
		all.push_back(
		    {std::format("random {}", round), randomGraph(rng, nodes, density, 1, 9, round % 3 == 2)});
	}
	for (int round = 0; round < 80; round++) {
		int nodes = rng.uniform(2, 9);
		int steps = rng.uniform(1, 16);
		all.push_back(
		    {std::format("walk {}", round), walkGraph(rng, nodes, steps, round % 2 == 1, round % 4 < 2)});
	}
	return all;
}

// Connected parts with edges counted both ways, without one node and/or one edge (-1 = none)
int countParts(const Graph& g, int skipNode = -1, int skipEdge = -1) {
	int n = g.nodeCount();
	std::vector<int> part(static_cast<size_t>(n));
	std::iota(part.begin(), part.end(), 0);
	std::function<int(int)> find = [&](int x) {
		return part[static_cast<size_t>(x)] == x
		           ? x
		           : part[static_cast<size_t>(x)] = find(part[static_cast<size_t>(x)]);
	};
	for (int e = 0; e < g.edgeCount(); e++) {
		const GraphEdge& edge = g.edges()[static_cast<size_t>(e)];
		if (e != skipEdge && edge.from != skipNode && edge.to != skipNode) {
			part[static_cast<size_t>(find(edge.from))] = find(edge.to);
		}
	}
	int count = 0;
	for (int v = 0; v < n; v++) {
		count += v != skipNode && find(v) == v ? 1 : 0;
	}
	return count;
}

// Kosaraju with plain recursion: component id per node
std::vector<int> referenceComponents(const Graph& g) {
	int n = g.nodeCount();
	std::vector<int> order;
	std::vector<bool> seen(static_cast<size_t>(n), false);
	std::function<void(int)> first = [&](int u) {
		seen[static_cast<size_t>(u)] = true;
		std::vector<Arc> out;
		g.neighbors(u, out);
		for (const Arc& a : out) {
			if (!seen[static_cast<size_t>(a.to)]) {
				first(a.to);
			}
		}
		order.push_back(u);
	};
	for (int u = 0; u < n; u++) {
		if (!seen[static_cast<size_t>(u)]) {
			first(u);
		}
	}
	std::vector<int> component(static_cast<size_t>(n), -1);
	std::function<void(int, int)> second = [&](int u, int c) {
		component[static_cast<size_t>(u)] = c;
		std::vector<Arc> in;
		g.predecessors(u, in);
		for (const Arc& a : in) {
			if (component[static_cast<size_t>(a.to)] == -1) {
				second(a.to, c);
			}
		}
	};
	int c = 0;
	for (auto it = order.rbegin(); it != order.rend(); ++it) {
		if (component[static_cast<size_t>(*it)] == -1) {
			second(*it, c++);
		}
	}
	return component;
}

bool samePartition(const std::vector<int>& a, const std::vector<int>& b) {
	for (size_t i = 0; i < a.size(); i++) {
		for (size_t j = 0; j < a.size(); j++) {
			if ((a[i] == a[j]) != (b[i] == b[j])) {
				return false;
			}
		}
	}
	return true;
}

// 0 = no Euler walk, 1 = an Euler path (not closed), 2 = an Euler circuit
int eulerKind(const Graph& g) {
	int n = g.nodeCount();
	if (g.edgeCount() == 0) {
		return 0;
	}
	std::vector<int> out(static_cast<size_t>(n), 0);
	std::vector<int> in(static_cast<size_t>(n), 0);
	for (const GraphEdge& e : g.edges()) {
		out[static_cast<size_t>(e.from)]++;
		in[static_cast<size_t>(e.to)]++;
	}
	int isolated = 0;
	for (int v = 0; v < n; v++) {
		isolated += out[static_cast<size_t>(v)] + in[static_cast<size_t>(v)] == 0 ? 1 : 0;
	}
	if (countParts(g) - isolated > 1) {
		return 0;
	}
	int odd = 0;
	int plus = 0;
	int minus = 0;
	int other = 0;
	for (int v = 0; v < n; v++) {
		int d = out[static_cast<size_t>(v)] - in[static_cast<size_t>(v)];
		odd += (out[static_cast<size_t>(v)] + in[static_cast<size_t>(v)]) % 2;
		plus += d == 1 ? 1 : 0;
		minus += d == -1 ? 1 : 0;
		other += d < -1 || d > 1 ? 1 : 0;
	}
	if (g.directed()) {
		if (plus + minus + other == 0) {
			return 2;
		}
		return plus == 1 && minus == 1 && other == 0 ? 1 : 0;
	}
	return odd == 0 ? 2 : odd == 2 ? 1 : 0;
}

// Two sides by BFS (edges both ways), or empty when an edge stays inside a side
std::vector<int> referenceSides(const Graph& g) {
	int n = g.nodeCount();
	std::vector<int> side(static_cast<size_t>(n), -1);
	for (int root = 0; root < n; root++) {
		if (side[static_cast<size_t>(root)] >= 0) {
			continue;
		}
		side[static_cast<size_t>(root)] = 0;
		std::deque<int> queue{root};
		while (!queue.empty()) {
			int u = queue.front();
			queue.pop_front();
			for (const GraphEdge& e : g.edges()) {
				if (e.from != u && e.to != u) {
					continue;
				}
				int w = e.from == u ? e.to : e.from;
				if (side[static_cast<size_t>(w)] < 0) {
					side[static_cast<size_t>(w)] = 1 - side[static_cast<size_t>(u)];
					queue.push_back(w);
				} else if (side[static_cast<size_t>(w)] == side[static_cast<size_t>(u)]) {
					return {};
				}
			}
		}
	}
	return side;
}

// Shortest-path distances over the edges both ways
std::vector<std::vector<long long>> referenceDistances(const Graph& g) {
	auto n = static_cast<size_t>(g.nodeCount());
	std::vector<std::vector<long long>> d(n, std::vector<long long>(n, INF_DISTANCE));
	for (size_t v = 0; v < n; v++) {
		d[v][v] = 0;
	}
	for (const GraphEdge& e : g.edges()) {
		auto a = static_cast<size_t>(e.from);
		auto b = static_cast<size_t>(e.to);
		d[a][b] = std::min(d[a][b], e.weight);
		d[b][a] = std::min(d[b][a], e.weight);
	}
	for (size_t k = 0; k < n; k++) {
		for (size_t i = 0; i < n; i++) {
			for (size_t j = 0; j < n; j++) {
				if (d[i][k] < INF_DISTANCE && d[k][j] < INF_DISTANCE) {
					d[i][j] = std::min(d[i][j], d[i][k] + d[k][j]);
				}
			}
		}
	}
	return d;
}

// Runs to the end; checks lines, calls, replay and undo. Returns the tracer for further checks.
std::unique_ptr<GraphTracer> runAndReplay(const Graph& g, const GraphAlgorithm& algorithm,
                                          const std::string& name) {
	auto tracer = std::make_unique<GraphTracer>(g.nodeCount(), g.edgeCount(), false);
	std::vector<Event> events;
	for (const Event& event : algorithm.run(*tracer, g)) {
		events.push_back(event);
		if (events.size() > 2'000'000) {
			check(false, name + ": too many steps");
			return tracer;
		}
	}
	GraphState start = GraphState::initial(g.nodeCount(), g.edgeCount(), false);
	GraphState state = start;
	bool linesOk = true;
	for (const Event& event : events) {
		apply(state, event);
		linesOk = linesOk && event.line < static_cast<int>(algorithm.pseudocode.size());
	}
	check(linesOk, name + ": every line is in the pseudocode");
	check(state == tracer->state(), name + ": replay gives the tracer's state");
	test::CallStats calls = test::checkCalls(events, algorithm.calls, name);
	check(calls.openAtEnd == 0, name + ": call stack empty at the end");
	for (auto it = events.rbegin(); it != events.rend(); ++it) {
		undo(state, *it);
	}
	check(state == start, name + ": undoing all steps restores the start");
	return tracer;
}

const GraphAlgorithm& algorithm(std::string_view id) {
	const GraphAlgorithm* a = findGraphAlgorithm(id);
	check(a != nullptr, std::string(id) + " is registered");
	return *a;
}

void testArticulation(const Case& c) {
	const Graph& g = c.graph;
	std::string name = "articulation " + c.name;
	auto t = runAndReplay(g, algorithm("articulation"), name);
	int parts = countParts(g);
	bool cutsOk = true;
	for (int v = 0; v < g.nodeCount(); v++) {
		bool cut = countParts(g, v) > parts;
		cutsOk = cutsOk && cut == (t->markOf(v) == NodeMark::Path);
	}
	check(cutsOk, name + ": cut vertices = the nodes whose removal splits a part");
	bool bridgesOk = true;
	for (int e = 0; e < g.edgeCount(); e++) {
		bool bridge = countParts(g, -1, e) > parts;
		bridgesOk = bridgesOk && bridge == (t->edgeMarkOf(e) == EdgeMark::Tree);
	}
	check(bridgesOk, name + ": bridges = the edges whose removal splits a part");
	check(t->state().calls == g.nodeCount(), name + ": one visit per node");
}

void testKosaraju(const Case& c) {
	const Graph& g = c.graph;
	std::string name = "kosaraju " + c.name;
	auto k = runAndReplay(g, algorithm("kosaraju"), name);
	auto t = runAndReplay(g, algorithm("tarjan"), "tarjan " + c.name);
	check(std::ranges::all_of(k->state().group, [](int x) { return x >= 0; }), name + ": every node in one");
	check(samePartition(k->state().group, t->state().group), name + ": same components as Tarjan");
	check(samePartition(k->state().group, referenceComponents(g)),
	      name + ": same components as the reference");
	check(k->state().calls == 2 * g.nodeCount(), name + ": two visits per node");
}

void testHierholzer(const Case& c, int& found) {
	const Graph& g = c.graph;
	std::string name = "hierholzer " + c.name;
	auto t = runAndReplay(g, algorithm("hierholzer"), name);
	int kind = eulerKind(g);
	const std::vector<int>& walk = t->path();
	if (kind == 0) {
		check(walk.empty(), name + ": no walk without an Euler path");
		return;
	}
	found++;
	if (!check(static_cast<int>(walk.size()) == g.edgeCount() + 1, name + ": one node more than edges")) {
		return;
	}
	check((walk.front() == walk.back()) == (kind == 2), name + ": closed exactly for a circuit");
	std::vector<bool> used(static_cast<size_t>(g.edgeCount()), false);
	bool valid = true;
	for (size_t i = 0; i + 1 < walk.size(); i++) {
		int e = g.findEdge(walk[i], walk[i + 1]);
		valid = valid && e >= 0 && !used[static_cast<size_t>(e)];
		if (e >= 0) {
			used[static_cast<size_t>(e)] = true;
		}
	}
	check(valid, name + ": consecutive nodes are joined by an edge not used before");
	bool allTree = true;
	for (int e = 0; e < g.edgeCount(); e++) {
		allTree = allTree && t->edgeMarkOf(e) == EdgeMark::Tree;
	}
	check(allTree, name + ": every edge is in the tour");
}

// Checks that the colouring is proper and the message counts its colours; returns the number
int testColouring(const Case& c, std::string_view id) {
	const Graph& g = c.graph;
	std::string name = std::string(id) + " " + c.name;
	auto t = runAndReplay(g, algorithm(id), name);
	const std::vector<int>& group = t->state().group;
	check(std::ranges::all_of(group, [](int x) { return x >= 0; }), name + ": every node coloured");
	check(std::ranges::all_of(g.edges(),
	                          [&](const GraphEdge& e) {
		                          return group[static_cast<size_t>(e.from)] !=
		                                 group[static_cast<size_t>(e.to)];
	                          }),
	      name + ": the ends of every edge differ");
	int colours = group.empty() ? 0 : std::ranges::max(group) + 1;
	check(static_cast<int>(std::set<int>(group.begin(), group.end()).size()) == colours,
	      name + ": colours 0..k-1 all used");
	check(!t->messages().empty() &&
	          t->messages().back().find(" " + std::to_string(colours) + " colour") != std::string::npos,
	      name + ": the message gives the number of colours");
	return colours;
}

void testBipartite(const Case& c) {
	const Graph& g = c.graph;
	std::string name = "bipartite " + c.name;
	auto t = runAndReplay(g, algorithm("bipartite"), name);
	bool bipartite = !referenceSides(g).empty() || g.nodeCount() == 0;
	const std::vector<int>& cycle = t->path();
	check(cycle.empty() == bipartite, name + ": verdict = the reference");
	if (bipartite) {
		const std::vector<int>& group = t->state().group;
		check(std::ranges::all_of(group, [](int x) { return x == 0 || x == 1; }), name + ": two sides");
		check(std::ranges::all_of(g.edges(),
		                          [&](const GraphEdge& e) {
			                          return group[static_cast<size_t>(e.from)] !=
			                                 group[static_cast<size_t>(e.to)];
		                          }),
		      name + ": every edge joins the two sides");
		return;
	}
	check(cycle.size() % 2 == 1, name + ": the cycle is odd");
	check(std::set<int>(cycle.begin(), cycle.end()).size() == cycle.size(), name + ": the cycle is simple");
	bool closed = true;
	for (size_t i = 0; i < cycle.size(); i++) {
		int a = cycle[i];
		int b = cycle[(i + 1) % cycle.size()];
		closed = closed && (g.findEdge(a, b) >= 0 || g.findEdge(b, a) >= 0);
	}
	check(closed, name + ": consecutive cycle nodes are joined by an edge");
}

void testTsp(const Case& c) {
	const Graph& g = c.graph;
	int n = g.nodeCount();
	auto d = referenceDistances(g);
	bool possible =
	    n > 0 && !g.hasNegativeWeight() &&
	    std::ranges::all_of(d[static_cast<size_t>(g.start())], [](long long x) { return x < INF_DISTANCE; });
	long long costs[2] = {0, 0};
	int i = 0;
	for (std::string_view id : {"tsp_nearest", "tsp_2opt"}) {
		std::string name = std::string(id) + " " + c.name;
		auto t = runAndReplay(g, algorithm(id), name);
		const std::vector<int>& tour = t->path();
		int which = i++;
		if (!possible) {
			check(tour.empty(), name + ": no tour on a split graph or with negative weights");
			continue;
		}
		if (!check(static_cast<int>(tour.size()) == n + 1, name + ": a closed tour of every node")) {
			continue;
		}
		check(tour.front() == g.start() && tour.back() == g.start(), name + ": from the start back to it");
		check(static_cast<int>(std::set<int>(tour.begin(), tour.end() - 1).size()) == n,
		      name + ": every node once");
		for (size_t k = 0; k + 1 < tour.size(); k++) {
			costs[which] += d[static_cast<size_t>(tour[k])][static_cast<size_t>(tour[k + 1])];
		}
		check(t->messages().back().find("cost " + std::to_string(costs[which])) != std::string::npos,
		      name + ": the message gives the cost");
	}
	if (possible) {
		check(costs[1] <= costs[0], "tsp " + c.name + ": 2-opt is no longer than nearest neighbour");
	}
}

} // namespace

int main() {
	for (std::string_view id : {"kosaraju", "articulation", "hierholzer", "greedy_colouring", "dsatur",
	                            "bipartite", "tsp_nearest", "tsp_2opt"}) {
		algorithm(id);
	}
	int eulerFound = 0;
	int dsaturWorse = 0;
	int bipartiteGraphs = 0;
	std::vector<Case> all = cases();
	for (const Case& c : all) {
		testArticulation(c);
		testKosaraju(c);
		testHierholzer(c, eulerFound);
		int greedy = testColouring(c, "greedy_colouring");
		int dsatur = testColouring(c, "dsatur");
		dsaturWorse += dsatur > greedy ? 1 : 0;
		if (!referenceSides(c.graph).empty() && c.graph.edgeCount() > 0) {
			// DSatur is exact on bipartite graphs
			check(dsatur == 2, "dsatur " + c.name + ": 2 colours on a bipartite graph");
			bipartiteGraphs++;
		}
		testBipartite(c);
		testTsp(c);
	}
	check(eulerFound >= 60, std::format("Euler walks in {} graphs (want 60 or more)", eulerFound));
	check(dsaturWorse * 10 <= static_cast<int>(all.size()),
	      std::format("DSatur used more colours than greedy on {} of {} graphs", dsaturWorse, all.size()));
	check(bipartiteGraphs >= 20, std::format("{} bipartite graphs (want 20 or more)", bipartiteGraphs));
	return test::report("graph_more_test");
}
