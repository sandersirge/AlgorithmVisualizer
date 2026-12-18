#include "core/graph.hpp"

#include "core/random.hpp"

#include <algorithm>
#include <cmath>
#include <numeric>

std::string Graph::nodeName(int node) {
	if (node < 0) {
		return std::to_string(node);
	}
	// Spreadsheet columns: A..Z, AA..AZ, BA, ... (bijective base 26)
	std::string name;
	for (int n = node + 1; n > 0; n = (n - 1) / 26) {
		name.insert(name.begin(), static_cast<char>('A' + (n - 1) % 26));
	}
	return name;
}

int Graph::nodeIndex(std::string_view name) {
	if (name.empty() || name.size() > 4) {
		return -1;
	}
	int n = 0;
	for (char c : name) {
		char upper = c >= 'a' && c <= 'z' ? static_cast<char>(c - 'a' + 'A') : c;
		if (upper < 'A' || upper > 'Z') {
			return -1;
		}
		n = n * 26 + (upper - 'A' + 1);
	}
	return n - 1;
}

int Graph::addNode(float x, float y) {
	if (nodeCount() >= MAX_NODES) {
		return -1;
	}
	nodes_.push_back({std::clamp(x, 0.f, 1.f), std::clamp(y, 0.f, 1.f)});
	return nodeCount() - 1;
}

void Graph::moveNode(int node, float x, float y) {
	nodes_[static_cast<size_t>(node)] = {std::clamp(x, 0.f, 1.f), std::clamp(y, 0.f, 1.f)};
}

void Graph::removeNode(int node) {
	std::erase_if(edges_, [node](const GraphEdge& e) { return e.from == node || e.to == node; });
	for (GraphEdge& e : edges_) {
		e.from -= e.from > node;
		e.to -= e.to > node;
	}
	nodes_.erase(nodes_.begin() + node);
	auto shift = [node, this](int& n) {
		if (n == node) {
			n = 0;
		} else if (n > node) {
			n--;
		}
		n = std::clamp(n, 0, std::max(0, nodeCount() - 1));
	};
	shift(start_);
	shift(goal_);
}

int Graph::addEdge(int from, int to, long long weight) {
	if (from == to || from < 0 || to < 0) {
		return -1;
	}
	int existing = findEdge(from, to);
	// Only an edge in the same direction is the same edge for a directed graph
	if (existing != -1 && (!directed_ || edges_[static_cast<size_t>(existing)].from == from)) {
		edges_[static_cast<size_t>(existing)].weight = weight;
		return existing;
	}
	edges_.push_back({from, to, weight});
	return edgeCount() - 1;
}

void Graph::setWeight(int edge, long long weight) {
	edges_[static_cast<size_t>(edge)].weight = weight;
}

void Graph::removeEdge(int edge) {
	edges_.erase(edges_.begin() + edge);
}

int Graph::findEdge(int from, int to) const {
	for (int e = 0; e < edgeCount(); e++) {
		const GraphEdge& edge = edges_[static_cast<size_t>(e)];
		if ((edge.from == from && edge.to == to) || (!directed_ && edge.from == to && edge.to == from)) {
			return e;
		}
	}
	return -1;
}

bool Graph::hasNegativeWeight() const {
	return std::ranges::any_of(edges_, [](const GraphEdge& e) { return e.weight < 0; });
}

double Graph::length(int from, int to) const {
	const GraphNode& a = nodes_[static_cast<size_t>(from)];
	const GraphNode& b = nodes_[static_cast<size_t>(to)];
	return 100.0 * std::hypot(static_cast<double>(a.x - b.x), static_cast<double>(a.y - b.y));
}

void Graph::neighbors(int u, std::vector<Arc>& out) const {
	out.clear();
	for (int e = 0; e < edgeCount(); e++) {
		const GraphEdge& edge = edges_[static_cast<size_t>(e)];
		if (edge.from == u) {
			out.push_back({edge.to, edge.weight, e});
		} else if (!directed_ && edge.to == u) {
			out.push_back({edge.from, edge.weight, e});
		}
	}
}

void Graph::predecessors(int u, std::vector<Arc>& out) const {
	if (!directed_) {
		neighbors(u, out);
		return;
	}
	out.clear();
	for (int e = 0; e < edgeCount(); e++) {
		const GraphEdge& edge = edges_[static_cast<size_t>(e)];
		if (edge.to == u) {
			out.push_back({edge.from, edge.weight, e});
		}
	}
}

long long Graph::heuristic(int u, int goal) const {
	double ratio = -1;
	for (const GraphEdge& edge : edges_) {
		if (edge.weight < 0) {
			return 0;
		}
		double len = length(edge.from, edge.to);
		if (len > 1e-9) {
			double r = static_cast<double>(edge.weight) / len;
			ratio = ratio < 0 ? r : std::min(ratio, r);
		}
	}
	if (ratio <= 0) {
		return 0;
	}
	// A hair less than the exact ratio, so rounding never makes the estimate too large
	return static_cast<long long>(std::floor(ratio * (1.0 - 1e-9) * length(u, goal)));
}

// ---- Presets -------------------------------------------------------------------------------------

std::string_view presetName(GraphPreset preset) {
	switch (preset) {
	case GraphPreset::Random:
		return "Random (nearest neighbours)";
	case GraphPreset::Mesh:
		return "Mesh";
	case GraphPreset::Dag:
		return "DAG (directed, no cycles)";
	case GraphPreset::NegativeEdges:
		return "Negative weights";
	case GraphPreset::NegativeCycle:
		return "Negative cycle";
	case GraphPreset::TwoParts:
		return "Two components";
	case GraphPreset::FlowNetwork:
		return "Flow network (source to sink)";
	case GraphPreset::Bipartite:
		return "Bipartite (two columns)";
	case GraphPreset::Euler:
		return "Euler (a closed walk)";
	case GraphPreset::LargeRandom:
		return "Large random (60+ nodes)";
	case GraphPreset::GridMesh:
		return "Grid mesh (a lattice)";
	}
	return "?";
}

namespace {

float uniformFloat(Rng& rng, float lo, float hi) {
	return lo + (hi - lo) * static_cast<float>(rng.uniform(0, 10'000)) / 10'000.f;
}

// Random positions in the box, kept apart from each other where possible
void placeNodes(Graph& g, int count, Rng& rng, float x0, float x1) {
	float spacing = 0.55f / std::sqrt(static_cast<float>(std::max(1, count))) * (x1 - x0 + 0.2f);
	for (int i = 0; i < count; i++) {
		float x = 0;
		float y = 0;
		for (int attempt = 0; attempt < 200; attempt++) {
			x = uniformFloat(rng, x0, x1);
			y = uniformFloat(rng, 0.07f, 0.93f);
			bool apart = std::ranges::all_of(g.nodes(), [&](const GraphNode& n) {
				return std::hypot(n.x - x, n.y - y) >= spacing * (attempt < 100 ? 1.f : 0.6f);
			});
			if (apart) {
				break;
			}
		}
		g.addNode(x, y);
	}
}

long long lengthWeight(const Graph& g, int a, int b) {
	return std::max<long long>(1, std::llround(g.length(a, b) / 4.0));
}

// Connects each node in `ids` to its nearest neighbours, then joins the pieces into one component
void connectNearest(Graph& g, const std::vector<int>& ids, int neighbours) {
	for (int a : ids) {
		std::vector<int> others;
		for (int b : ids) {
			if (b != a) {
				others.push_back(b);
			}
		}
		std::ranges::sort(others, [&](int p, int q) { return g.length(a, p) < g.length(a, q); });
		for (int k = 0; k < neighbours && k < static_cast<int>(others.size()); k++) {
			if (g.findEdge(a, others[static_cast<size_t>(k)]) == -1 &&
			    g.findEdge(others[static_cast<size_t>(k)], a) == -1) {
				g.addEdge(a, others[static_cast<size_t>(k)],
				          lengthWeight(g, a, others[static_cast<size_t>(k)]));
			}
		}
	}
	// Join components: repeatedly add the shortest edge between the first component and the rest
	while (true) {
		std::vector<int> component(static_cast<size_t>(g.nodeCount()), -1);
		std::vector<int> stack{ids.empty() ? 0 : ids.front()};
		if (ids.empty()) {
			return;
		}
		component[static_cast<size_t>(stack.back())] = 0;
		std::vector<Arc> arcs;
		while (!stack.empty()) {
			int u = stack.back();
			stack.pop_back();
			for (const GraphEdge& e : g.edges()) {
				for (auto [x, y] : {std::pair{e.from, e.to}, std::pair{e.to, e.from}}) {
					if (x == u && component[static_cast<size_t>(y)] == -1) {
						component[static_cast<size_t>(y)] = 0;
						stack.push_back(y);
					}
				}
			}
		}
		int bestA = -1;
		int bestB = -1;
		for (int a : ids) {
			for (int b : ids) {
				if (component[static_cast<size_t>(a)] == 0 && component[static_cast<size_t>(b)] == -1 &&
				    (bestA == -1 || g.length(a, b) < g.length(bestA, bestB))) {
					bestA = a;
					bestB = b;
				}
			}
		}
		if (bestA == -1) {
			return;
		}
		g.addEdge(bestA, bestB, lengthWeight(g, bestA, bestB));
	}
}

// Gives each undirected edge a random direction, and some edges both
void orient(Graph& g, Rng& rng) {
	std::vector<GraphEdge> edges = g.edges();
	while (g.edgeCount() > 0) {
		g.removeEdge(g.edgeCount() - 1);
	}
	g.setDirected(true);
	for (const GraphEdge& e : edges) {
		bool forward = rng.chance(0.5);
		g.addEdge(forward ? e.from : e.to, forward ? e.to : e.from, e.weight);
		if (rng.chance(0.25)) {
			g.addEdge(forward ? e.to : e.from, forward ? e.from : e.to, e.weight);
		}
	}
}

void setEnds(Graph& g) {
	if (g.nodeCount() == 0) {
		return;
	}
	int left = 0;
	int right = 0;
	for (int i = 0; i < g.nodeCount(); i++) {
		if (g.nodes()[static_cast<size_t>(i)].x < g.nodes()[static_cast<size_t>(left)].x) {
			left = i;
		}
		if (g.nodes()[static_cast<size_t>(i)].x > g.nodes()[static_cast<size_t>(right)].x) {
			right = i;
		}
	}
	g.setStart(left);
	g.setGoal(right);
}

bool joined(const Graph& g, int a, int b) {
	return g.findEdge(a, b) >= 0 || g.findEdge(b, a) >= 0;
}

// A random walk from node 0 that never uses a pair of nodes twice, closed back at node 0: every edge
// once, so it is an Euler circuit. Each hop goes to one of the four nearest nodes it may still use,
// preferring one the walk has not been to.
void closedWalk(Graph& g, Rng& rng) {
	int n = g.nodeCount();
	std::vector<bool> visited(static_cast<size_t>(n), false);
	visited[0] = true;
	int unvisited = n - 1;
	std::vector<int> walk{0};
	for (int step = 0; step < 3 * n && (step < n + n / 2 || unvisited > 0); step++) {
		int at = walk.back();
		std::vector<int> candidates;
		for (int w = 0; w < n; w++) {
			if (w != at && !joined(g, at, w)) {
				candidates.push_back(w);
			}
		}
		if (candidates.empty()) {
			break;
		}
		std::ranges::stable_sort(candidates, [&](int p, int q) { return g.length(at, p) < g.length(at, q); });
		int nearest = std::min(4, static_cast<int>(candidates.size()));
		std::vector<int> fresh;
		for (int k = 0; k < nearest; k++) {
			if (!visited[static_cast<size_t>(candidates[static_cast<size_t>(k)])]) {
				fresh.push_back(candidates[static_cast<size_t>(k)]);
			}
		}
		int w = fresh.empty()
		            ? candidates[static_cast<size_t>(rng.uniform(0, nearest - 1))]
		            : fresh[static_cast<size_t>(rng.uniform(0, static_cast<int>(fresh.size()) - 1))];
		g.addEdge(at, w, lengthWeight(g, at, w));
		unvisited -= visited[static_cast<size_t>(w)] ? 0 : 1;
		visited[static_cast<size_t>(w)] = true;
		walk.push_back(w);
	}
	// Back to node 0: directly, or through one more node, or else without the last hop and again
	while (walk.size() > 1 && walk.back() != 0) {
		int at = walk.back();
		if (!joined(g, at, 0)) {
			g.addEdge(at, 0, lengthWeight(g, at, 0));
			walk.push_back(0);
			continue;
		}
		int via = -1;
		for (int w = 1; w < n; w++) {
			if (w != at && !joined(g, at, w) && !joined(g, w, 0) &&
			    (via < 0 || g.length(at, w) + g.length(w, 0) < g.length(at, via) + g.length(via, 0))) {
				via = w;
			}
		}
		if (via >= 0) {
			g.addEdge(at, via, lengthWeight(g, at, via));
			g.addEdge(via, 0, lengthWeight(g, via, 0));
			walk.push_back(via);
			walk.push_back(0);
			continue;
		}
		g.removeEdge(g.edgeCount() - 1);
		walk.pop_back();
	}
	if (g.edgeCount() == 0 && n >= 2) {
		g.addEdge(0, 1, lengthWeight(g, 0, 1)); // two nodes: no closed walk, one edge (an Euler path)
	}
}

std::vector<int> allNodes(const Graph& g) {
	std::vector<int> ids(static_cast<size_t>(g.nodeCount()));
	std::iota(ids.begin(), ids.end(), 0);
	return ids;
}

} // namespace

Graph makeGraph(GraphPreset preset, int nodes, bool directed, std::uint64_t seed) {
	Rng rng(seed);
	Graph g;
	nodes = std::clamp(nodes, 2, Graph::MAX_NODES);
	switch (preset) {
	case GraphPreset::Random:
		placeNodes(g, nodes, rng, 0.05f, 0.95f);
		connectNearest(g, allNodes(g), 2);
		if (directed) {
			orient(g, rng);
		}
		break;
	case GraphPreset::Mesh: {
		int columns = std::max(2, static_cast<int>(std::ceil(std::sqrt(nodes * 1.4))));
		int rows = (nodes + columns - 1) / columns;
		for (int i = 0; i < nodes; i++) {
			int c = i % columns;
			int r = i / columns;
			float x = 0.07f + 0.86f * (static_cast<float>(c) + 0.5f) / static_cast<float>(columns) +
			          uniformFloat(rng, -0.03f, 0.03f);
			float y = 0.07f + 0.86f * (static_cast<float>(r) + 0.5f) / static_cast<float>(std::max(1, rows)) +
			          uniformFloat(rng, -0.03f, 0.03f);
			g.addNode(x, y);
		}
		for (int i = 0; i < nodes; i++) {
			int c = i % columns;
			auto weight = [&rng] { return static_cast<long long>(rng.uniform(1, 9)); };
			if (c + 1 < columns && i + 1 < nodes) {
				g.addEdge(i, i + 1, weight());
			}
			if (i + columns < nodes) {
				g.addEdge(i, i + columns, weight());
			}
			if (c + 1 < columns && i + columns + 1 < nodes && rng.chance(0.3)) {
				g.addEdge(i, i + columns + 1, weight());
			}
		}
		if (directed) {
			orient(g, rng);
		}
		break;
	}
	case GraphPreset::Dag: {
		g.setDirected(true);
		int layers = std::max(2, static_cast<int>(std::round(std::sqrt(nodes * 1.2))));
		std::vector<int> layerOf;
		for (int i = 0; i < nodes; i++) {
			int layer = i * layers / nodes;
			int inLayer = static_cast<int>(std::ranges::count(layerOf, layer));
			int layerSize =
			    (nodes * (layer + 1) + layers - 1) / layers - (nodes * layer + layers - 1) / layers;
			float x = 0.07f + 0.86f * (static_cast<float>(layer) + 0.5f) / static_cast<float>(layers);
			float y = 0.08f + 0.84f * (static_cast<float>(inLayer) + 0.5f) /
			                      static_cast<float>(std::max(1, layerSize));
			// One random number per statement: the order of function arguments differs between compilers
			float dx = uniformFloat(rng, -0.025f, 0.025f);
			float dy = uniformFloat(rng, -0.04f, 0.04f);
			g.addNode(x + dx, y + dy);
			layerOf.push_back(layer);
		}
		for (int v = 0; v < nodes; v++) {
			if (layerOf[static_cast<size_t>(v)] == 0) {
				continue;
			}
			// One or two edges from earlier layers (mostly the previous one)
			std::vector<int> earlier;
			for (int u = 0; u < nodes; u++) {
				int gap = layerOf[static_cast<size_t>(v)] - layerOf[static_cast<size_t>(u)];
				if (gap == 1 || (gap == 2 && rng.chance(0.3))) {
					earlier.push_back(u);
				}
			}
			rng.shuffle(std::span(earlier));
			int count = std::min<int>(static_cast<int>(earlier.size()), rng.uniform(1, 2));
			for (int k = 0; k < count; k++) {
				g.addEdge(earlier[static_cast<size_t>(k)], v, rng.uniform(1, 9));
			}
		}
		break;
	}
	case GraphPreset::NegativeEdges:
	case GraphPreset::NegativeCycle: {
		placeNodes(g, nodes, rng, 0.05f, 0.95f);
		connectNearest(g, allNodes(g), 2);
		orient(g, rng);
		// w = length + p(from) - p(to): every cycle keeps its positive length, so no negative cycles
		std::vector<long long> potential(static_cast<size_t>(nodes));
		for (auto& p : potential) {
			p = rng.uniform(0, 10);
		}
		std::vector<long long> base;
		for (const GraphEdge& edge : g.edges()) {
			base.push_back(edge.weight);
		}
		auto reweight = [&] {
			for (int e = 0; e < g.edgeCount(); e++) {
				const GraphEdge& edge = g.edges()[static_cast<size_t>(e)];
				g.setWeight(e, base[static_cast<size_t>(e)] + potential[static_cast<size_t>(edge.from)] -
				                   potential[static_cast<size_t>(edge.to)]);
			}
		};
		reweight();
		if (!g.hasNegativeWeight() && g.edgeCount() > 0) {
			// Raise the potential at the end of the first edge until that edge is negative
			const GraphEdge& first = g.edges()[0];
			potential[static_cast<size_t>(first.to)] += first.weight + 2;
			reweight();
		}
		if (preset == GraphPreset::NegativeCycle && nodes >= 3) {
			// A triangle through a node near the middle, with negative total weight
			int a = nodes / 2;
			std::vector<int> others;
			for (int i = 0; i < nodes; i++) {
				if (i != a) {
					others.push_back(i);
				}
			}
			std::ranges::sort(others, [&](int p, int q) { return g.length(a, p) < g.length(a, q); });
			int b = others[0];
			int c = others[1];
			g.addEdge(a, b, -2);
			g.addEdge(b, c, -2);
			g.addEdge(c, a, -2);
		}
		break;
	}
	case GraphPreset::TwoParts: {
		int left = nodes / 2;
		placeNodes(g, left, rng, 0.05f, 0.42f);
		placeNodes(g, nodes - left, rng, 0.58f, 0.95f);
		std::vector<int> a(static_cast<size_t>(left));
		std::iota(a.begin(), a.end(), 0);
		std::vector<int> b(static_cast<size_t>(nodes - left));
		std::iota(b.begin(), b.end(), left);
		connectNearest(g, a, 2);
		connectNearest(g, b, 2);
		if (directed) {
			orient(g, rng);
		}
		break;
	}
	case GraphPreset::FlowNetwork: {
		// The source (node 0) on the left, the sink (the last node) on the right, layers in between
		g.setDirected(true);
		int middle = nodes - 2;
		int layers = middle == 0 ? 0 : std::max(1, static_cast<int>(std::round(std::sqrt(middle * 0.8))));
		g.addNode(0.04f, 0.5f);
		std::vector<int> layerOf{-1};
		for (int i = 0; i < middle; i++) {
			int layer = i * layers / middle;
			int inLayer = static_cast<int>(std::ranges::count(layerOf, layer));
			int layerSize =
			    (middle * (layer + 1) + layers - 1) / layers - (middle * layer + layers - 1) / layers;
			float x = 0.04f + 0.92f * (static_cast<float>(layer) + 1.f) / (static_cast<float>(layers) + 1.f);
			float y = 0.08f + 0.84f * (static_cast<float>(inLayer) + 0.5f) /
			                      static_cast<float>(std::max(1, layerSize));
			float dx = uniformFloat(rng, -0.025f, 0.025f);
			float dy = uniformFloat(rng, -0.03f, 0.03f);
			g.addNode(x + dx, y + dy);
			layerOf.push_back(layer);
		}
		int sink = nodes - 1;
		g.addNode(0.96f, 0.5f);
		layerOf.push_back(layers);
		auto inLayer = [&](int layer) {
			std::vector<int> ids;
			for (int v = 1; v <= middle; v++) {
				if (layerOf[static_cast<size_t>(v)] == layer) {
					ids.push_back(v);
				}
			}
			return ids;
		};
		auto capacity = [&rng] { return static_cast<long long>(rng.uniform(2, 9)); };
		// Every middle node gets one or two edges from the layer before (the source before layer 0)
		for (int v = 1; v <= middle; v++) {
			int layer = layerOf[static_cast<size_t>(v)];
			if (layer == 0) {
				g.addEdge(0, v, capacity());
				continue;
			}
			std::vector<int> earlier = inLayer(layer - 1);
			rng.shuffle(std::span(earlier));
			int count = std::min<int>(static_cast<int>(earlier.size()), rng.uniform(1, 2));
			for (int k = 0; k < count; k++) {
				g.addEdge(earlier[static_cast<size_t>(k)], v, capacity());
			}
		}
		// Every middle node gets an edge onwards: the last layer to the sink, the others to a random node
		// of the next layer when they have none yet
		for (int u = 1; u <= middle; u++) {
			int layer = layerOf[static_cast<size_t>(u)];
			if (layer == layers - 1) {
				g.addEdge(u, sink, capacity());
				continue;
			}
			std::vector<int> arcs;
			for (const GraphEdge& e : g.edges()) {
				if (e.from == u) {
					arcs.push_back(e.to);
				}
			}
			if (arcs.empty()) {
				std::vector<int> next = inLayer(layer + 1);
				int pick = rng.uniform(0, static_cast<int>(next.size()) - 1);
				g.addEdge(u, next[static_cast<size_t>(pick)], capacity());
			}
		}
		// Some edges inside a layer, downwards, so paths can cross over
		for (int u = 1; u < middle; u++) {
			if (layerOf[static_cast<size_t>(u)] == layerOf[static_cast<size_t>(u) + 1] && rng.chance(0.3)) {
				g.addEdge(u, u + 1, capacity());
			}
		}
		if (middle == 0) {
			g.addEdge(0, sink, capacity());
		}
		break;
	}
	case GraphPreset::Bipartite: {
		// The left column first (nodes 0 .. left - 1), then the right one; every left node gets one to
		// three edges to the right
		int left = (nodes + 1) / 2;
		int right = nodes - left;
		for (int side = 0; side < 2; side++) {
			int count = side == 0 ? left : right;
			for (int i = 0; i < count; i++) {
				float x = side == 0 ? 0.2f : 0.8f;
				float y = 0.08f + 0.84f * (static_cast<float>(i) + 0.5f) / static_cast<float>(count);
				float dx = uniformFloat(rng, -0.03f, 0.03f);
				g.addNode(x + dx, y);
			}
		}
		for (int u = 0; u < left; u++) {
			std::vector<int> others(static_cast<size_t>(right));
			std::iota(others.begin(), others.end(), left);
			rng.shuffle(std::span(others));
			int count = std::min(right, rng.uniform(1, 3));
			for (int k = 0; k < count; k++) {
				g.addEdge(u, others[static_cast<size_t>(k)], 1);
			}
		}
		break;
	}
	case GraphPreset::Euler:
		g.setDirected(directed);
		placeNodes(g, nodes, rng, 0.05f, 0.95f);
		closedWalk(g, rng);
		break;
	case GraphPreset::LargeRandom:
		placeNodes(g, std::max(nodes, LARGE_RANDOM_NODES), rng, 0.03f, 0.97f);
		connectNearest(g, allNodes(g), 2);
		if (directed) {
			orient(g, rng);
		}
		break;
	case GraphPreset::GridMesh: {
		// Positions in double, rounded to float once (the web version does the same)
		int columns = static_cast<int>(std::ceil(std::sqrt(static_cast<double>(nodes))));
		int rows = (nodes + columns - 1) / columns;
		for (int i = 0; i < nodes; i++) {
			double c = i % columns;
			int row = i / columns;
			double r = row;
			double x = 0.05 + 0.9 * c / (columns - 1);
			double y = rows > 1 ? 0.05 + 0.9 * r / (rows - 1) : 0.5;
			g.addNode(static_cast<float>(x), static_cast<float>(y));
		}
		for (int i = 0; i < nodes; i++) {
			if (i % columns + 1 < columns && i + 1 < nodes) {
				g.addEdge(i, i + 1, rng.uniform(1, 9));
			}
			if (i + columns < nodes) {
				g.addEdge(i, i + columns, rng.uniform(1, 9));
			}
		}
		if (directed) {
			orient(g, rng);
		}
		break;
	}
	}
	setEnds(g);
	return g;
}
