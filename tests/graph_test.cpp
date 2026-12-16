// Graph algorithms on random graphs, against simple reference implementations: path searches
// (including Bellman-Ford with negative weights), all-pairs distances, spanning trees, topological
// order and strongly connected components. Every run must also replay and undo exactly.
#include "check.hpp"
#include "core/graph.hpp"
#include "core/graph_algorithms.hpp"
#include "core/paths.hpp"
#include "core/random.hpp"

#include <algorithm>
#include <deque>
#include <format>
#include <functional>
#include <iterator>
#include <memory>
#include <numeric>
#include <string>
#include <vector>

using test::check;

namespace {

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
				// Non-negative weights at least the straight-line length keep the A* heuristic meaningful
				g.addEdge(u, v, rng.uniform(minWeight, maxWeight));
			}
		}
	}
	if (nodes >= 2) {
		int start = rng.uniform(0, nodes - 1);
		int goal = rng.uniform(0, nodes - 2);
		g.setStart(start);
		g.setGoal(goal >= start ? goal + 1 : goal);
	}
	return g;
}

// Reference Bellman-Ford from a source; negativeCycle = a negative cycle is reachable from it
struct Distances {
	std::vector<long long> dist;
	bool negativeCycle = false;
};

Distances bellmanFord(const Graph& g, int source) {
	int n = g.nodeCount();
	Distances r{std::vector<long long>(static_cast<size_t>(n), INF_DISTANCE)};
	r.dist[static_cast<size_t>(source)] = 0;
	std::vector<Arc> arcs;
	for (int pass = 0; pass <= n; pass++) {
		bool changed = false;
		for (int u = 0; u < n; u++) {
			if (r.dist[static_cast<size_t>(u)] >= INF_DISTANCE) {
				continue;
			}
			g.neighbors(u, arcs);
			for (const Arc& a : arcs) {
				if (r.dist[static_cast<size_t>(u)] + a.cost < r.dist[static_cast<size_t>(a.to)]) {
					r.dist[static_cast<size_t>(a.to)] = r.dist[static_cast<size_t>(u)] + a.cost;
					changed = true;
				}
			}
		}
		if (!changed) {
			return r;
		}
		if (pass == n) {
			r.negativeCycle = true;
		}
	}
	return r;
}

bool anyNegativeCycle(const Graph& g) {
	for (int s = 0; s < g.nodeCount(); s++) {
		if (bellmanFord(g, s).negativeCycle) {
			return true;
		}
	}
	return false;
}

std::vector<long long> hops(const Graph& g, int source) {
	std::vector<long long> d(static_cast<size_t>(g.nodeCount()), INF_DISTANCE);
	std::deque<int> queue{source};
	d[static_cast<size_t>(source)] = 0;
	std::vector<Arc> arcs;
	while (!queue.empty()) {
		int u = queue.front();
		queue.pop_front();
		g.neighbors(u, arcs);
		for (const Arc& a : arcs) {
			if (d[static_cast<size_t>(a.to)] == INF_DISTANCE) {
				d[static_cast<size_t>(a.to)] = d[static_cast<size_t>(u)] + 1;
				queue.push_back(a.to);
			}
		}
	}
	return d;
}

// Kosaraju: component id per node
std::vector<int> referenceComponents(const Graph& g) {
	int n = g.nodeCount();
	std::vector<int> order;
	std::vector<bool> seen(static_cast<size_t>(n), false);
	std::vector<Arc> arcs;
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

// Reference minimum spanning forest weight and edge count (Kruskal with its own union-find)
std::pair<long long, int> referenceForest(const Graph& g) {
	std::vector<int> order(static_cast<size_t>(g.edgeCount()));
	std::iota(order.begin(), order.end(), 0);
	std::ranges::sort(order, [&](int a, int b) {
		return g.edges()[static_cast<size_t>(a)].weight < g.edges()[static_cast<size_t>(b)].weight;
	});
	std::vector<int> parent(static_cast<size_t>(g.nodeCount()));
	std::iota(parent.begin(), parent.end(), 0);
	std::function<int(int)> find = [&](int x) {
		return parent[static_cast<size_t>(x)] == x
		           ? x
		           : parent[static_cast<size_t>(x)] = find(parent[static_cast<size_t>(x)]);
	};
	long long weight = 0;
	int count = 0;
	for (int e : order) {
		int a = find(g.edges()[static_cast<size_t>(e)].from);
		int b = find(g.edges()[static_cast<size_t>(e)].to);
		if (a != b) {
			parent[static_cast<size_t>(a)] = b;
			weight += g.edges()[static_cast<size_t>(e)].weight;
			count++;
		}
	}
	return {weight, count};
}

// Runs to the end; checks replay and undo. Returns the tracer for further checks.
template <typename Run>
std::unique_ptr<GraphTracer> runAndReplay(const Graph& g, bool matrix, Run run, const std::string& name,
                                          std::size_t pseudocodeLines) {
	auto tracer = std::make_unique<GraphTracer>(g.nodeCount(), g.edgeCount(), matrix);
	std::vector<Event> events;
	for (const Event& event : run(*tracer)) {
		events.push_back(event);
		if (events.size() > 2'000'000) {
			check(false, name + ": too many steps");
			return tracer;
		}
	}
	GraphState start = GraphState::initial(g.nodeCount(), g.edgeCount(), matrix);
	GraphState state = start;
	bool linesOk = true;
	for (const Event& event : events) {
		apply(state, event);
		linesOk = linesOk && event.line < static_cast<int>(pseudocodeLines);
	}
	check(linesOk, name + ": every line is in the pseudocode");
	check(state == tracer->state(), name + ": replay gives the tracer's state");
	for (auto it = events.rbegin(); it != events.rend(); ++it) {
		undo(state, *it);
	}
	check(state == start, name + ": undoing all steps restores the start");
	return tracer;
}

long long pathCost(const Graph& g, const std::vector<int>& path) {
	long long cost = 0;
	std::vector<Arc> arcs;
	for (size_t i = 1; i < path.size(); i++) {
		g.neighbors(path[i - 1], arcs);
		long long best = INF_DISTANCE;
		for (const Arc& a : arcs) {
			if (a.to == path[i]) {
				best = std::min(best, a.cost);
			}
		}
		if (best == INF_DISTANCE) {
			return INF_DISTANCE;
		}
		cost += best;
	}
	return cost;
}

void testPathSearches() {
	Rng rng(31);
	for (const PathAlgorithm& algorithm : pathAlgorithms()) {
		if (algorithm.gridOnly) {
			continue;
		}
		for (int round = 0; round < 300; round++) {
			bool negative = algorithm.negativeWeights && round % 2 == 1;
			int nodes = rng.uniform(2, 9);
			double density = 0.1 * rng.uniform(1, 5);
			Graph g = randomGraph(rng, nodes, density, negative ? -4 : 1, 20, round % 3 != 0);
			std::string name = std::format("{} graph round {}", algorithm.id, round);
			SearchProblem problem{g, nullptr, g.start(), g.goal()};
			auto tracer = runAndReplay(
			    g, false, [&] ALGOVIZ_CORO_WRAPPER(GraphTracer & t) { return algorithm.run(t, problem); },
			    name, algorithm.pseudocode.size());
			Distances ref = bellmanFord(g, g.start());
			if (ref.negativeCycle) {
				check(tracer->negativeCycle() && tracer->path().empty(),
				      name + ": reports the negative cycle");
				continue;
			}
			check(!tracer->negativeCycle(), name + ": no false negative cycle");
			bool reachable = ref.dist[static_cast<size_t>(g.goal())] < INF_DISTANCE;
			const std::vector<int>& path = tracer->path();
			check(path.empty() != reachable, name + ": finds a path exactly when the goal is reachable");
			if (!reachable || path.empty()) {
				continue;
			}
			long long cost = pathCost(g, path);
			check(path.front() == g.start() && path.back() == g.goal() && cost < INF_DISTANCE,
			      name + ": a valid path from start to goal");
			if (algorithm.optimality == Optimality::Cost) {
				check(cost == ref.dist[static_cast<size_t>(g.goal())],
				      std::format("{}: cheapest path ({} vs {})", name, cost,
				                  ref.dist[static_cast<size_t>(g.goal())]));
			}
			if (algorithm.optimality == Optimality::Hops) {
				check(static_cast<long long>(path.size()) - 1 ==
				          hops(g, g.start())[static_cast<size_t>(g.goal())],
				      name + ": fewest steps");
			}
		}
	}
}

void testAllPairs() {
	Rng rng(5);
	for (std::string_view id : {"floyd_warshall", "johnson"}) {
		const GraphAlgorithm& algorithm = *findGraphAlgorithm(id);
		int cycles = 0;
		for (int round = 0; round < 300; round++) {
			bool directed = round % 4 != 0;
			int minWeight = round % 2 == 0 ? 1 : (directed ? -8 : 1); // often enough a negative cycle
			int nodes = rng.uniform(1, 8);
			double density = 0.1 * rng.uniform(1, 5);
			Graph g = randomGraph(rng, nodes, density, minWeight, 15, directed);
			std::string name = std::format("{} round {}", id, round);
			auto tracer = runAndReplay(
			    g, true, [&] ALGOVIZ_CORO_WRAPPER(GraphTracer & t) { return algorithm.run(t, g); }, name,
			    algorithm.pseudocode.size());
			bool cycle = anyNegativeCycle(g);
			cycles += cycle;
			check(tracer->negativeCycle() == cycle,
			      name + ": negative cycle detected exactly when there is one");
			if (cycle) {
				continue;
			}
			bool same = true;
			for (int s = 0; s < g.nodeCount(); s++) {
				Distances ref = bellmanFord(g, s);
				for (int v = 0; v < g.nodeCount(); v++) {
					same = same && tracer->matrixAt(s, v) == ref.dist[static_cast<size_t>(v)];
				}
			}
			check(same, name + ": matrix = Bellman-Ford from every node");
			// The next-hop matrix gives a real path for every entry, and its cost is the entry
			bool pathsOk = true;
			for (int from = 0; from < g.nodeCount(); from++) {
				for (int to = 0; to < g.nodeCount(); to++) {
					std::vector<int> path = matrixPath(tracer->state(), from, to);
					long long distance = tracer->matrixAt(from, to);
					if (distance >= INF_DISTANCE) {
						pathsOk = pathsOk && path.empty();
						continue;
					}
					pathsOk = pathsOk && !path.empty() && path.front() == from && path.back() == to &&
					          pathCost(g, path) == distance;
				}
			}
			check(pathsOk, name + ": every matrix entry has a path of exactly that cost");

			// While Floyd-Warshall runs, the next hops agree with the distances at the end of every round
			// (within a round, rows updated later still point the old way; Johnson fills whole rows one
			// source at a time, so its routes are complete only at the end)
			if (id == "floyd_warshall") {
				GraphTracer replay(g.nodeCount(), g.edgeCount(), true);
				bool roundsOk = true;
				for (const Event& event : algorithm.run(replay, g)) {
					bool roundEnds = event.type == EventType::Mark &&
					                 static_cast<NodeMark>(event.value) == NodeMark::Visited;
					for (int from = 0; roundEnds && from < g.nodeCount(); from++) {
						for (int to = 0; to < g.nodeCount(); to++) {
							long long distance = replay.matrixAt(from, to);
							std::vector<int> path = matrixPath(replay.state(), from, to);
							roundsOk = roundsOk && (distance >= INF_DISTANCE
							                            ? path.empty()
							                            : !path.empty() && pathCost(g, path) == distance);
						}
					}
				}
				check(roundsOk, name + ": after every round each entry's path costs exactly the entry");
			}
		}
		check(cycles >= 20,
		      std::format("{}: {} of 300 rounds had a negative cycle (want at least 20)", id, cycles));
	}
}

void testSpanningTrees() {
	Rng rng(8);
	for (std::string_view id : {"prim", "kruskal", "boruvka"}) {
		const GraphAlgorithm& algorithm = *findGraphAlgorithm(id);
		for (int round = 0; round < 300; round++) {
			int nodes = rng.uniform(1, 10);
			double density = 0.1 * rng.uniform(1, 6);
			Graph g =
			    randomGraph(rng, nodes, density, round % 3 == 0 ? -5 : 1, round % 2 == 0 ? 4 : 20, false);
			std::string name = std::format("{} round {}", id, round);
			auto tracer = runAndReplay(
			    g, false, [&] ALGOVIZ_CORO_WRAPPER(GraphTracer & t) { return algorithm.run(t, g); }, name,
			    algorithm.pseudocode.size());
			auto [refWeight, refCount] = referenceForest(g);
			long long weight = 0;
			int count = 0;
			std::vector<int> parent(static_cast<size_t>(g.nodeCount()));
			std::iota(parent.begin(), parent.end(), 0);
			std::function<int(int)> find = [&](int x) {
				return parent[static_cast<size_t>(x)] == x ? x : find(parent[static_cast<size_t>(x)]);
			};
			bool acyclic = true;
			for (int e = 0; e < g.edgeCount(); e++) {
				if (tracer->edgeMarkOf(e) == EdgeMark::Tree) {
					const GraphEdge& edge = g.edges()[static_cast<size_t>(e)];
					weight += edge.weight;
					count++;
					int a = find(edge.from);
					int b = find(edge.to);
					acyclic = acyclic && a != b;
					parent[static_cast<size_t>(a)] = b;
				}
			}
			check(acyclic, name + ": the chosen edges form no cycle");
			check(count == refCount, std::format("{}: {} edges (reference {})", name, count, refCount));
			check(weight == refWeight, std::format("{}: weight {} (reference {})", name, weight, refWeight));
		}
	}
}

void testDirected() {
	Rng rng(13);
	const GraphAlgorithm& topo = *findGraphAlgorithm("topological");
	const GraphAlgorithm& tarjan = *findGraphAlgorithm("tarjan");
	for (int round = 0; round < 300; round++) {
		bool dag = round % 2 == 0;
		int nodes = rng.uniform(1, 9);
		double density = 0.1 * rng.uniform(1, 4);
		Graph g = randomGraph(rng, nodes, density, 1, 9, true);
		if (dag) {
			// Keep only edges from a lower to a higher node: no cycles
			for (int e = g.edgeCount() - 1; e >= 0; e--) {
				if (g.edges()[static_cast<size_t>(e)].from > g.edges()[static_cast<size_t>(e)].to) {
					g.removeEdge(e);
				}
			}
		}
		std::vector<int> ref = referenceComponents(g);
		bool cycle = std::ranges::any_of(ref, [&](int c) { return std::ranges::count(ref, c) > 1; });

		std::string name = std::format("topological round {}", round);
		auto t = runAndReplay(
		    g, false, [&] ALGOVIZ_CORO_WRAPPER(GraphTracer & tr) { return topo.run(tr, g); }, name,
		    topo.pseudocode.size());
		const std::vector<int>& order = t->path();
		check((static_cast<int>(order.size()) < g.nodeCount()) == cycle,
		      name + ": incomplete exactly with a cycle");
		if (!cycle) {
			std::vector<int> position(static_cast<size_t>(g.nodeCount()));
			for (size_t i = 0; i < order.size(); i++) {
				position[static_cast<size_t>(order[i])] = static_cast<int>(i);
			}
			check(std::ranges::all_of(g.edges(),
			                          [&](const GraphEdge& e) {
				                          return position[static_cast<size_t>(e.from)] <
				                                 position[static_cast<size_t>(e.to)];
			                          }),
			      name + ": every edge points forward");
		}

		name = std::format("tarjan round {}", round);
		auto s = runAndReplay(
		    g, false, [&] ALGOVIZ_CORO_WRAPPER(GraphTracer & tr) { return tarjan.run(tr, g); }, name,
		    tarjan.pseudocode.size());
		check(samePartition(s->state().group, ref), name + ": components = Kosaraju's");
		check(std::ranges::all_of(s->state().group, [](int c) { return c >= 0; }),
		      name + ": every node in one");
		check(s->state().frames.empty() && s->state().calls == g.nodeCount(),
		      name + ": one visit call per node, all returned");
	}
	// Undirected graphs are refused by the topological sort, but Tarjan finds the connected parts
	Graph g = randomGraph(rng, 6, 0.3, 1, 5, false);
	auto t = runAndReplay(
	    g, false, [&] ALGOVIZ_CORO_WRAPPER(GraphTracer & tr) { return topo.run(tr, g); },
	    "topological undirected", topo.pseudocode.size());
	check(t->path().empty(), "topological sort refuses an undirected graph");
	auto s = runAndReplay(
	    g, false, [&] ALGOVIZ_CORO_WRAPPER(GraphTracer & tr) { return tarjan.run(tr, g); },
	    "tarjan undirected", tarjan.pseudocode.size());
	check(samePartition(s->state().group, referenceComponents(g)), "tarjan on undirected = connected parts");
}

void testPresets() {
	for (GraphPreset preset : ALL_PRESETS) {
		for (int nodes : {2, 3, 8, 15, 26}) {
			for (std::uint64_t seed : {1u, 2u}) {
				for (bool directed : {false, true}) {
					Graph g = makeGraph(preset, nodes, directed, seed);
					std::string name = std::format("{} n={} seed {}{}", presetName(preset), nodes, seed,
					                               directed ? " directed" : "");
					check(g.nodeCount() == nodes, name + ": node count");
					check(g.start() != g.goal(), name + ": start and goal differ");
					bool cycle = anyNegativeCycle(g);
					if (preset == GraphPreset::NegativeEdges) {
						check(!cycle, name + ": no negative cycle");
						check(nodes < 8 || g.hasNegativeWeight(), name + ": has negative weights");
					}
					if (preset == GraphPreset::NegativeCycle && nodes >= 3) {
						check(cycle, name + ": has a negative cycle");
					}
					if (preset == GraphPreset::TwoParts && nodes >= 2) {
						check(bellmanFord(g, g.start()).dist[static_cast<size_t>(g.goal())] >= INF_DISTANCE,
						      name + ": the goal is in the other part");
					}
					if (preset == GraphPreset::Dag) {
						std::vector<int> c = referenceComponents(g);
						check(std::ranges::all_of(c, [&](int x) { return std::ranges::count(c, x) == 1; }),
						      name + ": acyclic");
					}
					if (preset == GraphPreset::FlowNetwork) {
						check(g.directed() && g.start() == 0 && g.goal() == nodes - 1,
						      name + ": directed, from the first node to the last");
						check(hops(g, g.start())[static_cast<size_t>(g.goal())] < INF_DISTANCE,
						      name + ": the sink can be reached");
					}
					if (preset == GraphPreset::Bipartite) {
						check(!g.directed() && std::ranges::all_of(g.edges(),
						                                           [&](const GraphEdge& e) {
							                                           return e.from < (nodes + 1) / 2 &&
							                                                  e.to >= (nodes + 1) / 2;
						                                           }),
						      name + ": undirected, edges only between the columns");
					}
					if (preset == GraphPreset::Euler) {
						// A closed walk from node 0: balanced degrees, and every node on it reachable
						std::vector<int> out(static_cast<size_t>(nodes), 0);
						std::vector<int> in(static_cast<size_t>(nodes), 0);
						for (const GraphEdge& e : g.edges()) {
							out[static_cast<size_t>(e.from)]++;
							in[static_cast<size_t>(e.to)]++;
						}
						std::vector<long long> reach = hops(g, 0);
						bool balanced = true;
						bool connected = true;
						for (int v = 0; v < nodes; v++) {
							auto i = static_cast<size_t>(v);
							balanced = balanced && (directed ? out[i] == in[i] : (out[i] + in[i]) % 2 == 0);
							connected = connected && (out[i] + in[i] == 0 || reach[i] < INF_DISTANCE);
						}
						check(g.directed() == directed, name + ": directed as asked");
						check(nodes < 3 || (balanced && g.edgeCount() >= nodes), name + ": an Euler circuit");
						check(nodes != 2 || g.edgeCount() == 1, name + ": two nodes, one edge");
						check(connected, name + ": the walk's nodes can be reached from the first");
					}
					if (preset == GraphPreset::Random || preset == GraphPreset::Mesh) {
						if (!directed) {
							check(hops(g, g.start())[static_cast<size_t>(g.goal())] < INF_DISTANCE,
							      name + ": connected");
						}
					}
				}
			}
		}
	}
}

} // namespace

int main() {
	// The first seven in this order; later milestones append (flow.cpp: max flow and matching)
	const char* first[] = {"floyd_warshall", "johnson",     "prim",  "kruskal",
	                       "boruvka",        "topological", "tarjan"};
	bool inOrder = graphAlgorithms().size() >= std::size(first);
	for (std::size_t i = 0; inOrder && i < std::size(first); i++) {
		inOrder = graphAlgorithms()[i].id == first[i];
	}
	check(inOrder, "registry lists the 7 graph algorithms of milestone 2 first");
	for (const char* id : {"edmonds_karp", "dinic", "hopcroft_karp"}) {
		check(findGraphAlgorithm(id) != nullptr, std::string(id) + " is registered");
	}
	testPathSearches();
	testAllPairs();
	testSpanningTrees();
	testDirected();
	testPresets();
	return test::report("graph_test");
}
