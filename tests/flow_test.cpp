// Maximum flow (Edmonds-Karp, Dinic) and bipartite matching (Hopcroft-Karp) on random graphs,
// against simple reference implementations. The flows are read back from the events (the edge
// labels): capacities and conservation must hold, the cut must be as large as the flow, and every
// run must replay and undo exactly. web/src/app/core/flow.spec.ts runs the same checks.
#include "check.hpp"
#include "core/graph.hpp"
#include "core/graph_algorithms.hpp"
#include "core/random.hpp"

#include <algorithm>
#include <format>
#include <functional>
#include <memory>
#include <string>
#include <vector>

using test::check;

namespace {

// Random nodes and edges; directed graphs may have edges both ways between two nodes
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
	int start = rng.uniform(0, nodes - 1);
	int goal = rng.uniform(0, nodes - 2);
	g.setStart(start);
	g.setGoal(goal >= start ? goal + 1 : goal);
	return g;
}

// Random sides, edges only between them
Graph randomBipartite(Rng& rng, int nodes, double density) {
	Graph g;
	std::vector<int> side;
	for (int i = 0; i < nodes; i++) {
		float x = static_cast<float>(rng.uniform(0, 1000)) / 1000.f;
		float y = static_cast<float>(rng.uniform(0, 1000)) / 1000.f;
		g.addNode(x, y);
		side.push_back(rng.uniform(0, 1));
	}
	for (int u = 0; u < nodes; u++) {
		for (int v = u + 1; v < nodes; v++) {
			if (side[static_cast<size_t>(u)] != side[static_cast<size_t>(v)] && rng.chance(density)) {
				g.addEdge(u, v, 1);
			}
		}
	}
	return g;
}

// Ford-Fulkerson with depth-first searches on a capacity matrix
long long referenceMaxFlow(const Graph& g) {
	auto n = static_cast<size_t>(g.nodeCount());
	std::vector<std::vector<long long>> room(n, std::vector<long long>(n, 0));
	for (const GraphEdge& e : g.edges()) {
		room[static_cast<size_t>(e.from)][static_cast<size_t>(e.to)] += std::max(0LL, e.weight);
	}
	auto sink = static_cast<size_t>(g.goal());
	long long total = 0;
	while (true) {
		std::vector<bool> seen(n, false);
		std::function<long long(size_t, long long)> dfs = [&](size_t u, long long limit) -> long long {
			if (u == sink) {
				return limit;
			}
			seen[u] = true;
			for (size_t v = 0; v < n; v++) {
				if (!seen[v] && room[u][v] > 0) {
					long long pushed = dfs(v, std::min(limit, room[u][v]));
					if (pushed > 0) {
						room[u][v] -= pushed;
						room[v][u] += pushed;
						return pushed;
					}
				}
			}
			return 0;
		};
		long long pushed = dfs(static_cast<size_t>(g.start()), INF_DISTANCE);
		if (pushed == 0) {
			return total;
		}
		total += pushed;
	}
}

// Kuhn's augmenting paths from every node of one side (the sides by colouring)
int referenceMatching(const Graph& g) {
	int n = g.nodeCount();
	std::vector<int> side(static_cast<size_t>(n), -1);
	std::function<void(int, int)> colour = [&](int u, int s) {
		side[static_cast<size_t>(u)] = s;
		std::vector<Arc> out;
		g.neighbors(u, out);
		for (const Arc& a : out) {
			if (side[static_cast<size_t>(a.to)] == -1) {
				colour(a.to, 1 - s);
			}
		}
	};
	for (int u = 0; u < n; u++) {
		if (side[static_cast<size_t>(u)] == -1) {
			colour(u, 0);
		}
	}
	std::vector<int> mate(static_cast<size_t>(n), -1);
	int size = 0;
	for (int u = 0; u < n; u++) {
		if (side[static_cast<size_t>(u)] != 0) {
			continue;
		}
		std::vector<bool> seen(static_cast<size_t>(n), false);
		std::function<bool(int)> augment = [&](int x) {
			std::vector<Arc> out;
			g.neighbors(x, out);
			for (const Arc& a : out) {
				if (seen[static_cast<size_t>(a.to)]) {
					continue;
				}
				seen[static_cast<size_t>(a.to)] = true;
				if (mate[static_cast<size_t>(a.to)] == -1 || augment(mate[static_cast<size_t>(a.to)])) {
					mate[static_cast<size_t>(a.to)] = x;
					return true;
				}
			}
			return false;
		};
		size += augment(u) ? 1 : 0;
	}
	return size;
}

// Runs to the end; checks the pseudocode lines, replay and undo. Returns the tracer.
std::unique_ptr<GraphTracer> runAndReplay(const Graph& g, const GraphAlgorithm& algorithm,
                                          const std::string& name) {
	auto tracer = std::make_unique<GraphTracer>(g.nodeCount(), g.edgeCount());
	std::vector<Event> events;
	for (const Event& event : algorithm.run(*tracer, g)) {
		events.push_back(event);
		if (events.size() > 1'000'000) {
			check(false, name + ": too many steps");
			return tracer;
		}
	}
	GraphState start = GraphState::initial(g.nodeCount(), g.edgeCount());
	GraphState state = start;
	bool linesOk = true;
	for (const Event& event : events) {
		apply(state, event);
		linesOk = linesOk && event.line < static_cast<int>(algorithm.pseudocode.size());
	}
	check(linesOk, name + ": every line is in the pseudocode");
	check(state == tracer->state(), name + ": replay gives the tracer's state");
	for (auto it = events.rbegin(); it != events.rend(); ++it) {
		undo(state, *it);
	}
	check(state == start, name + ": undoing all steps restores the start");
	return tracer;
}

// The flow found (the edge labels) is a valid maximum flow with a minimum cut of the same size
void checkFlow(const Graph& g, const GraphState& state, long long expected, const std::string& name) {
	int n = g.nodeCount();
	std::vector<long long> net(static_cast<size_t>(n), 0); // flow in - flow out
	bool withinCapacity = true;
	for (int e = 0; e < g.edgeCount(); e++) {
		const GraphEdge& edge = g.edges()[static_cast<size_t>(e)];
		long long f = state.edgeLabel[static_cast<size_t>(e)];
		withinCapacity = withinCapacity && f >= 0 && f <= std::max(0LL, edge.weight);
		net[static_cast<size_t>(edge.to)] += f;
		net[static_cast<size_t>(edge.from)] -= f;
	}
	check(withinCapacity, name + ": 0 <= flow <= capacity on every edge");
	bool conserved = true;
	for (int v = 0; v < n; v++) {
		if (v != g.start() && v != g.goal()) {
			conserved = conserved && net[static_cast<size_t>(v)] == 0;
		}
	}
	check(conserved, name + ": flow in = flow out at every other node");
	long long value = net[static_cast<size_t>(g.goal())];
	check(value == expected, std::format("{}: flow {} (reference {})", name, value, expected));
	check(-net[static_cast<size_t>(g.start())] == value, name + ": the source sends what the sink gets");
	// The cut: the source side is group 0, the sink side group 1; the edges across are marked and
	// full, the edges back carry nothing
	check(state.group[static_cast<size_t>(g.start())] == 0 && state.group[static_cast<size_t>(g.goal())] == 1,
	      name + ": the cut separates the source from the sink");
	long long cut = 0;
	bool marksOk = true;
	for (int e = 0; e < g.edgeCount(); e++) {
		const GraphEdge& edge = g.edges()[static_cast<size_t>(e)];
		int a = state.group[static_cast<size_t>(edge.from)];
		int b = state.group[static_cast<size_t>(edge.to)];
		long long f = state.edgeLabel[static_cast<size_t>(e)];
		bool across = a == 0 && b == 1;
		marksOk = marksOk && (state.edgeMarks[static_cast<size_t>(e)] == EdgeMark::Cut) == across;
		marksOk = marksOk && (!across || f == std::max(0LL, edge.weight)) && (!(a == 1 && b == 0) || f == 0);
		cut += across ? std::max(0LL, edge.weight) : 0;
	}
	check(marksOk, name + ": the cut edges are marked and full, the edges back empty");
	check(cut == value, std::format("{}: cut capacity {} = flow {}", name, cut, value));
}

void testMaxFlow() {
	Rng rng(35);
	const GraphAlgorithm* ek = findGraphAlgorithm("edmonds_karp");
	const GraphAlgorithm* dinic = findGraphAlgorithm("dinic");
	check(ek && dinic, "Edmonds-Karp and Dinic are registered");
	if (!ek || !dinic) {
		return;
	}
	for (int round = 0; round < 300; round++) {
		int nodes = rng.uniform(2, 10);
		double density = 0.1 * rng.uniform(1, 6);
		// Every fifth round has zero and negative weights: those edges carry nothing
		Graph g = randomGraph(rng, nodes, density, round % 5 == 0 ? -3 : 1, 12, true);
		long long expected = referenceMaxFlow(g);
		for (const GraphAlgorithm* algorithm : {ek, dinic}) {
			std::string name = std::format("{} round {}", algorithm->id, round);
			auto t = runAndReplay(g, *algorithm, name);
			checkFlow(g, t->state(), expected, name);
			check(!t->messages().empty() && t->messages().back().starts_with("Maximum flow"),
			      name + ": ends with the maximum flow");
		}
	}
	// The flow network preset: some flow gets through, the same for both
	for (int nodes : {2, 3, 8, 15, 26}) {
		for (std::uint64_t seed : {1u, 2u, 3u}) {
			Graph g = makeGraph(GraphPreset::FlowNetwork, nodes, false, seed);
			long long expected = referenceMaxFlow(g);
			check(g.directed() && expected > 0,
			      std::format("flow network n={} seed {}: directed, some flow gets through", nodes, seed));
			for (const GraphAlgorithm* algorithm : {ek, dinic}) {
				std::string name =
				    std::format("{} on the flow network n={} seed {}", algorithm->id, nodes, seed);
				checkFlow(g, runAndReplay(g, *algorithm, name)->state(), expected, name);
			}
		}
	}
	// Refused: an undirected graph, and a source that is the sink
	Rng other(37);
	Graph undirected = randomGraph(other, 5, 0.5, 1, 9, false);
	Graph same = randomGraph(other, 5, 0.5, 1, 9, true);
	same.setGoal(same.start());
	for (const GraphAlgorithm* algorithm : {ek, dinic}) {
		for (const Graph* g : {&undirected, &same}) {
			std::string name = std::format("{} refused", algorithm->id);
			auto t = runAndReplay(*g, *algorithm, name);
			check(t->messages().size() == 1 &&
			          std::ranges::all_of(t->state().edgeLabel, [](long long f) { return f == NO_LABEL; }),
			      name + ": one message, no flow");
		}
	}
}

// The edges marked Tree (matched); disjoint = no node is in two of them
int matchedEdges(const Graph& g, const GraphState& state, bool& disjoint) {
	std::vector<int> used(static_cast<size_t>(g.nodeCount()), 0);
	int count = 0;
	for (int e = 0; e < g.edgeCount(); e++) {
		if (state.edgeMarks[static_cast<size_t>(e)] == EdgeMark::Tree) {
			count++;
			used[static_cast<size_t>(g.edges()[static_cast<size_t>(e)].from)]++;
			used[static_cast<size_t>(g.edges()[static_cast<size_t>(e)].to)]++;
		}
	}
	disjoint = std::ranges::all_of(used, [](int u) { return u <= 1; });
	return count;
}

void testMatching() {
	Rng rng(36);
	const GraphAlgorithm* hk = findGraphAlgorithm("hopcroft_karp");
	check(hk != nullptr, "Hopcroft-Karp is registered");
	if (!hk) {
		return;
	}
	for (int round = 0; round < 300; round++) {
		int nodes = rng.uniform(1, 14);
		double density = 0.1 * rng.uniform(1, 7);
		Graph g = randomBipartite(rng, nodes, density);
		std::string name = std::format("hopcroft_karp round {}", round);
		auto t = runAndReplay(g, *hk, name);
		bool disjoint = false;
		int size = matchedEdges(g, t->state(), disjoint);
		int expected = referenceMatching(g);
		check(disjoint, name + ": no node in two matched edges");
		check(size == expected, std::format("{}: {} matched edges (reference {})", name, size, expected));
		check(std::ranges::all_of(g.edges(),
		                          [&](const GraphEdge& e) {
			                          return t->state().group[static_cast<size_t>(e.from)] !=
			                                 t->state().group[static_cast<size_t>(e.to)];
		                          }),
		      name + ": every edge joins the two sides");
		check(!t->messages().empty() && t->messages().back().starts_with("Maximum matching"),
		      name + ": ends with the matching");
	}
	// The bipartite preset: undirected, edges from the left column to the right one
	for (int nodes : {2, 3, 8, 15, 26}) {
		for (std::uint64_t seed : {1u, 2u}) {
			Graph g = makeGraph(GraphPreset::Bipartite, nodes, true, seed);
			int left = (nodes + 1) / 2;
			std::string name = std::format("hopcroft_karp on the bipartite preset n={} seed {}", nodes, seed);
			check(!g.directed() &&
			          std::ranges::all_of(g.edges(),
			                              [&](const GraphEdge& e) { return e.from < left && e.to >= left; }),
			      name + ": undirected, edges from the left column to the right one");
			bool disjoint = false;
			int size = matchedEdges(g, runAndReplay(g, *hk, name)->state(), disjoint);
			check(disjoint && size == referenceMatching(g) && size > 0, name + ": a maximum matching");
		}
	}
	// A triangle is not bipartite
	Rng other(38);
	Graph triangle = randomBipartite(other, 6, 0.8);
	triangle.addEdge(0, 1, 1);
	triangle.addEdge(1, 2, 1);
	triangle.addEdge(2, 0, 1);
	auto t = runAndReplay(triangle, *hk, "hopcroft_karp triangle");
	check(t->messages().size() == 1 && t->messages()[0].starts_with("Not bipartite"),
	      "hopcroft_karp: a triangle is not bipartite");
	check(std::ranges::count(t->state().edgeMarks, EdgeMark::Rejected) == 1 &&
	          std::ranges::count(t->state().edgeMarks, EdgeMark::Tree) == 0,
	      "hopcroft_karp: the edge inside a side is marked, nothing matched");
	// Directions do not matter
	Graph directed = makeGraph(GraphPreset::Bipartite, 10, false, 5);
	int expected = referenceMatching(directed);
	directed.setDirected(true);
	bool disjoint = false;
	int size =
	    matchedEdges(directed, runAndReplay(directed, *hk, "hopcroft_karp directed")->state(), disjoint);
	check(size == expected, "hopcroft_karp: directions are ignored");
}

} // namespace

int main() {
	testMaxFlow();
	testMatching();
	return test::report("flow_test");
}
