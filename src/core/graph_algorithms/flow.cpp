// Maximum flow (Edmonds-Karp, Dinic) and maximum bipartite matching (Hopcroft-Karp). A flow network
// is a directed graph whose weights are the capacities (negative weights count as 0); the source is
// the start node and the sink the goal node. The flow through each edge is the edge's label.
#include "common.hpp"

#include <algorithm>
#include <deque>
#include <string>
#include <vector>

namespace graphs {
namespace {

// An arc of the residual graph: along an edge (forward: room = capacity - flow) or against it
// (backward: room = the flow, pushing there cancels flow)
struct ResidualArc {
	int edge = -1;
	int to = -1;
	bool forward = true;
};

// The flow on every edge and the residual arcs of every node (in edge order: forward and backward
// arcs mixed, as the edges come)
class Network {
public:
	explicit Network(const Graph& g)
	    : g_(g), flow_(static_cast<size_t>(g.edgeCount()), 0), arcs_(static_cast<size_t>(g.nodeCount())) {
		for (int u = 0; u < g.nodeCount(); u++) {
			for (int e = 0; e < g.edgeCount(); e++) {
				const GraphEdge& edge = g.edges()[static_cast<size_t>(e)];
				if (edge.from == u) {
					arcs_[static_cast<size_t>(u)].push_back({e, edge.to, true});
				} else if (edge.to == u) {
					arcs_[static_cast<size_t>(u)].push_back({e, edge.from, false});
				}
			}
		}
	}

	long long capacity(int edge) const { return std::max(0LL, g_.edges()[static_cast<size_t>(edge)].weight); }
	long long flow(int edge) const { return flow_[static_cast<size_t>(edge)]; }
	long long room(const ResidualArc& arc) const {
		return arc.forward ? capacity(arc.edge) - flow(arc.edge) : flow(arc.edge);
	}
	// Sends `amount` along the arc; returns the edge's new flow
	long long push(const ResidualArc& arc, long long amount) {
		long long& f = flow_[static_cast<size_t>(arc.edge)];
		f += arc.forward ? amount : -amount;
		return f;
	}
	const std::vector<ResidualArc>& arcs(int node) const { return arcs_[static_cast<size_t>(node)]; }

private:
	const Graph& g_;
	std::vector<long long> flow_;
	std::vector<std::vector<ResidualArc>> arcs_;
};

// Why the graph is no flow network (empty = it is one)
std::string flowProblem(const Graph& g) {
	if (!g.directed()) {
		return "Maximum flow needs a directed graph: tick \"Directed\" or pick the flow network preset";
	}
	if (g.start() == g.goal()) {
		return "The source (start) and the sink (goal) are the same node: choose another goal";
	}
	return {};
}

std::string route(const std::vector<int>& nodes, const char* joint) {
	std::string text;
	for (int v : nodes) {
		text += (text.empty() ? "" : joint) + Graph::nodeName(v);
	}
	return text;
}

// The end of a round: the nodes forget their marks and values, edges being looked at are released
Generator<Event> clearRound(GraphTracer& t, int edges, int line) {
	for (int v = 0; v < t.nodeCount(); v++) {
		if (t.markOf(v) != NodeMark::Unseen || t.distanceOf(v) < INF_DISTANCE) {
			co_yield t.reach(v, -1, INF_DISTANCE, line, NodeMark::Unseen);
		}
	}
	for (int e = 0; e < edges; e++) {
		if (t.edgeMarkOf(e) == EdgeMark::Candidate) {
			co_yield t.markEdge(e, EdgeMark::None, line);
		}
	}
}

// After the last search, which did not reach the sink: the nodes it reached are the source side of
// a minimum cut (group 0), the rest the sink side (group 1). The edges across are full.
Generator<Event> minimumCut(GraphTracer& t, const Graph& g, const Network& net, int line) {
	int n = g.nodeCount();
	for (int v = 0; v < n; v++) {
		co_yield t.group(v, t.markOf(v) != NodeMark::Unseen ? 0 : 1, line);
	}
	long long value = 0;
	std::string across;
	for (int e = 0; e < g.edgeCount(); e++) {
		const GraphEdge& edge = g.edges()[static_cast<size_t>(e)];
		if (t.groupOf(edge.from) == 0) {
			value += net.flow(e);
		}
		if (t.groupOf(edge.to) == 0) {
			value -= net.flow(e);
		}
		if (t.groupOf(edge.from) == 0 && t.groupOf(edge.to) == 1) {
			co_yield t.markEdge(e, EdgeMark::Cut, line);
			across +=
			    (across.empty() ? "" : ", ") + Graph::nodeName(edge.from) + "→" + Graph::nodeName(edge.to);
		}
	}
	if (across.empty()) {
		co_yield t.message("Maximum flow 0: no path from the source to the sink", line);
	} else {
		co_yield t.message(
		    "Maximum flow " + std::to_string(value) + " = capacity of the minimum cut " + across, line);
	}
}

Generator<Event> edmondsKarp(GraphTracer& t, const Graph& g) {
	std::string problem = flowProblem(g);
	if (!problem.empty()) {
		co_yield t.message(problem, 0);
		co_return;
	}
	Network net(g);
	int source = g.start();
	int sink = g.goal();
	for (int e = 0; e < g.edgeCount(); e++) {
		co_yield t.edgeLabel(e, 0, 0);
	}
	std::vector<ResidualArc> via(static_cast<size_t>(g.nodeCount()));
	long long total = 0;
	while (true) {
		// Breadth-first search in the residual graph; a node's distance is the most that can reach it
		t.beginStep();
		co_yield t.reach(source, -1, INF_DISTANCE, 2);
		std::deque<int> queue{source};
		while (!queue.empty() && t.markOf(sink) == NodeMark::Unseen) {
			int u = queue.front();
			queue.pop_front();
			co_yield t.mark(u, NodeMark::Visited, 2);
			for (const ResidualArc& arc : net.arcs(u)) {
				long long room = net.room(arc);
				if (room > 0 && t.markOf(arc.to) == NodeMark::Unseen) {
					via[static_cast<size_t>(arc.to)] = arc;
					co_yield t.reach(arc.to, u, std::min(t.distanceOf(u), room), 2);
					queue.push_back(arc.to);
				}
			}
		}
		if (t.markOf(sink) == NodeMark::Unseen) {
			break;
		}
		long long bottleneck = t.distanceOf(sink);
		std::vector<int> nodes{sink};
		for (int v = sink; v != source; v = t.parentOf(v)) {
			nodes.push_back(t.parentOf(v));
		}
		std::ranges::reverse(nodes);
		for (std::size_t i = 0; i < nodes.size(); i++) {
			co_yield t.mark(nodes[i], NodeMark::Path, 4);
			if (i > 0) {
				co_yield t.markEdge(via[static_cast<size_t>(nodes[i])].edge, EdgeMark::Candidate, 4);
			}
		}
		for (std::size_t i = 1; i < nodes.size(); i++) {
			const ResidualArc arc = via[static_cast<size_t>(nodes[i])];
			co_yield t.edgeLabel(arc.edge, net.push(arc, bottleneck), 5);
		}
		total += bottleneck;
		co_yield t.message("Push " + std::to_string(bottleneck) + " along " + route(nodes, " → ") +
		                       ": the flow is " + std::to_string(total),
		                   5);
		for (Event event : clearRound(t, g.edgeCount(), 1)) {
			co_yield event;
		}
	}
	t.beginStep();
	for (Event event : minimumCut(t, g, net, 6)) {
		co_yield event;
	}
}

Generator<Event> dinic(GraphTracer& t, const Graph& g) {
	std::string problem = flowProblem(g);
	if (!problem.empty()) {
		co_yield t.message(problem, 0);
		co_return;
	}
	Network net(g);
	int n = g.nodeCount();
	int source = g.start();
	int sink = g.goal();
	for (int e = 0; e < g.edgeCount(); e++) {
		co_yield t.edgeLabel(e, 0, 0);
	}
	long long total = 0;
	while (true) {
		// The level graph: a node's distance is its breadth-first depth in the residual graph
		t.beginStep();
		co_yield t.reach(source, -1, 0, 2);
		std::deque<int> queue{source};
		while (!queue.empty()) {
			int u = queue.front();
			queue.pop_front();
			co_yield t.mark(u, NodeMark::Visited, 2);
			for (const ResidualArc& arc : net.arcs(u)) {
				if (net.room(arc) > 0 && t.markOf(arc.to) == NodeMark::Unseen) {
					co_yield t.reach(arc.to, u, t.distanceOf(u) + 1, 2);
					queue.push_back(arc.to);
				}
			}
		}
		if (t.markOf(sink) == NodeMark::Unseen) {
			break;
		}
		// A blocking flow: depth-first searches from the source, only one level down per edge. Each
		// node remembers the arc it tries next; nodes that lead nowhere are dead ends (Scanned).
		std::vector<std::size_t> next(static_cast<size_t>(n), 0);
		std::vector<int> stack{source};
		std::vector<ResidualArc> path;
		while (true) {
			int u = stack.back();
			if (u == sink) {
				long long bottleneck = INF_DISTANCE;
				for (const ResidualArc& arc : path) {
					bottleneck = std::min(bottleneck, net.room(arc));
				}
				t.beginStep();
				for (const ResidualArc& arc : path) {
					co_yield t.edgeLabel(arc.edge, net.push(arc, bottleneck), 4);
				}
				total += bottleneck;
				co_yield t.message("Push " + std::to_string(bottleneck) + " along " + route(stack, " → ") +
				                       ": the flow is " + std::to_string(total),
				                   4);
				for (const ResidualArc& arc : path) {
					co_yield t.markEdge(arc.edge, EdgeMark::None, 4);
				}
				stack.assign(1, source);
				path.clear();
				continue;
			}
			const std::vector<ResidualArc>& arcs = net.arcs(u);
			auto usable = [&](const ResidualArc& arc) {
				return net.room(arc) > 0 && t.distanceOf(arc.to) == t.distanceOf(u) + 1 &&
				       t.markOf(arc.to) != NodeMark::Scanned;
			};
			std::size_t& i = next[static_cast<size_t>(u)];
			while (i < arcs.size() && !usable(arcs[i])) {
				i++;
			}
			if (i < arcs.size()) {
				const ResidualArc arc = arcs[i];
				co_yield t.markEdge(arc.edge, EdgeMark::Candidate, 3);
				stack.push_back(arc.to);
				path.push_back(arc);
				continue;
			}
			if (u == source) {
				break;
			}
			// A dead end: step back and skip it from now on
			co_yield t.mark(u, NodeMark::Scanned, 5);
			stack.pop_back();
			const ResidualArc back = path.back();
			path.pop_back();
			co_yield t.markEdge(back.edge, EdgeMark::None, 5);
			next[static_cast<size_t>(stack.back())]++;
		}
		for (Event event : clearRound(t, g.edgeCount(), 1)) {
			co_yield event;
		}
	}
	t.beginStep();
	for (Event event : minimumCut(t, g, net, 6)) {
		co_yield event;
	}
}

// An edge seen from one of its ends (direction does not matter for matchings)
struct Link {
	int to = -1;
	int edge = -1;
};

// Hopcroft-Karp. The sides are the node groups (0 = left: where the searches start). Each phase
// layers the graph by a breadth-first search from all free left nodes (left to right on free edges,
// right to left on matched ones; a node's distance is its layer), then depth-first searches find
// shortest augmenting paths that share no node, and each path flips: its free edges (Candidate)
// join the matching (Tree), its matched edges leave it.
Generator<Event> hopcroftKarp(GraphTracer& t, const Graph& g) {
	int n = g.nodeCount();
	std::vector<std::vector<Link>> links(static_cast<size_t>(n));
	for (int e = 0; e < g.edgeCount(); e++) {
		const GraphEdge& edge = g.edges()[static_cast<size_t>(e)];
		links[static_cast<size_t>(edge.from)].push_back({edge.to, e});
		links[static_cast<size_t>(edge.to)].push_back({edge.from, e});
	}
	// Two sides by colouring each component breadth-first; an edge inside a side means an odd cycle
	std::vector<int> side(static_cast<size_t>(n), -1);
	t.beginStep();
	for (int root = 0; root < n; root++) {
		if (side[static_cast<size_t>(root)] != -1) {
			continue;
		}
		side[static_cast<size_t>(root)] = 0;
		co_yield t.group(root, 0, 0);
		std::deque<int> queue{root};
		while (!queue.empty()) {
			int u = queue.front();
			queue.pop_front();
			for (const Link& link : links[static_cast<size_t>(u)]) {
				int& s = side[static_cast<size_t>(link.to)];
				if (s == -1) {
					s = 1 - side[static_cast<size_t>(u)];
					co_yield t.group(link.to, s, 0);
					queue.push_back(link.to);
				} else if (s == side[static_cast<size_t>(u)]) {
					t.beginStep();
					co_yield t.markEdge(link.edge, EdgeMark::Rejected, 0);
					co_yield t.message("Not bipartite: " + Graph::nodeName(u) + " and " +
					                       Graph::nodeName(link.to) +
					                       " are joined but on the same side (an odd cycle)",
					                   0);
					co_return;
				}
			}
		}
	}
	std::vector<int> mate(static_cast<size_t>(n), -1);
	std::vector<int> mateEdge(static_cast<size_t>(n), -1);
	auto layer = [&t](int v) { return t.distanceOf(v); };
	int size = 0;
	while (true) {
		t.beginStep();
		std::deque<int> queue;
		for (int u = 0; u < n; u++) {
			if (side[static_cast<size_t>(u)] == 0 && mate[static_cast<size_t>(u)] == -1) {
				co_yield t.reach(u, -1, 0, 2);
				queue.push_back(u);
			}
		}
		long long found = INF_DISTANCE; // the layer of the nearest free right node
		while (!queue.empty()) {
			int u = queue.front();
			queue.pop_front();
			if (layer(u) >= found) {
				break;
			}
			co_yield t.mark(u, NodeMark::Visited, 2);
			for (const Link& link : links[static_cast<size_t>(u)]) {
				int v = link.to;
				if (link.edge == mateEdge[static_cast<size_t>(u)] || t.markOf(v) != NodeMark::Unseen) {
					continue;
				}
				co_yield t.reach(v, u, layer(u) + 1, 2);
				int w = mate[static_cast<size_t>(v)];
				if (w == -1) {
					found = layer(v);
				} else if (t.markOf(w) == NodeMark::Unseen) {
					co_yield t.reach(w, v, layer(v) + 1, 2);
					queue.push_back(w);
				}
			}
		}
		if (found >= INF_DISTANCE) {
			break;
		}
		// The next free edge from u along the layers: to a free right node in the last layer, or to a
		// matched one whose partner is one layer further and not a dead end
		std::vector<std::size_t> next(static_cast<size_t>(n), 0);
		auto usable = [&](int u, const Link& link) {
			int v = link.to;
			if (link.edge == mateEdge[static_cast<size_t>(u)] || t.markOf(v) == NodeMark::Unseen ||
			    layer(v) != layer(u) + 1) {
				return false;
			}
			int w = mate[static_cast<size_t>(v)];
			if (w == -1) {
				return layer(v) == found;
			}
			return layer(v) < found && layer(w) == layer(v) + 1 && t.markOf(w) != NodeMark::Scanned;
		};
		for (int root = 0; root < n; root++) {
			if (side[static_cast<size_t>(root)] != 0 || mate[static_cast<size_t>(root)] != -1) {
				continue;
			}
			std::vector<int> stack{root}; // left nodes
			std::vector<Link> path;       // the free edge taken from each of them
			while (!stack.empty()) {
				int u = stack.back();
				std::size_t& i = next[static_cast<size_t>(u)];
				const std::vector<Link>& from = links[static_cast<size_t>(u)];
				while (i < from.size() && !usable(u, from[i])) {
					i++;
				}
				if (i == from.size()) {
					// A dead end: step back
					co_yield t.mark(u, NodeMark::Scanned, 4);
					stack.pop_back();
					if (!path.empty()) {
						const Link back = path.back();
						path.pop_back();
						co_yield t.markEdge(back.edge, EdgeMark::None, 4);
						next[static_cast<size_t>(stack.back())]++;
					}
					continue;
				}
				const Link link = from[i];
				co_yield t.markEdge(link.edge, EdgeMark::Candidate, 4);
				path.push_back(link);
				if (mate[static_cast<size_t>(link.to)] != -1) {
					stack.push_back(mate[static_cast<size_t>(link.to)]);
					continue;
				}
				// A free right node: flip the path
				std::vector<int> nodes;
				for (std::size_t k = 0; k < path.size(); k++) {
					nodes.push_back(stack[k]);
					nodes.push_back(path[k].to);
					if (k + 1 < path.size()) {
						co_yield t.markEdge(mateEdge[static_cast<size_t>(path[k].to)], EdgeMark::None, 5);
					}
				}
				for (std::size_t k = 0; k < path.size(); k++) {
					int a = stack[k];
					int b = path[k].to;
					mate[static_cast<size_t>(a)] = b;
					mate[static_cast<size_t>(b)] = a;
					mateEdge[static_cast<size_t>(a)] = mateEdge[static_cast<size_t>(b)] = path[k].edge;
					co_yield t.markEdge(path[k].edge, EdgeMark::Tree, 5);
				}
				size++;
				co_yield t.message("Augmenting path " + route(nodes, " – ") + ": the matching has " +
				                       std::to_string(size) + (size == 1 ? " edge" : " edges"),
				                   5);
				break;
			}
		}
		for (Event event : clearRound(t, g.edgeCount(), 1)) {
			co_yield event;
		}
	}
	std::string pairs;
	for (int e = 0; e < g.edgeCount(); e++) {
		if (t.edgeMarkOf(e) == EdgeMark::Tree) {
			const GraphEdge& edge = g.edges()[static_cast<size_t>(e)];
			pairs +=
			    (pairs.empty() ? ": " : ", ") + Graph::nodeName(edge.from) + "–" + Graph::nodeName(edge.to);
		}
	}
	co_yield t.message("Maximum matching: " + std::to_string(size) + (size == 1 ? " edge" : " edges") + pairs,
	                   6);
}

} // namespace

std::vector<GraphAlgorithm> flowAlgorithms() {
	return {
	    {
	        .id = "edmonds_karp",
	        .name = "Edmonds-Karp (max flow)",
	        .family = "Flow and matching",
	        .description = "The most that can flow from the source (start) to the sink (goal) when each edge "
	                       "carries at most its weight. Each round a breadth-first search finds the shortest "
	                       "path with room left in the residual graph: edges not yet full, and edges with "
	                       "flow that can be pushed back. The smallest room on it (shown as \"push\") is "
	                       "sent along. When the sink is out of reach, the nodes still reached form a "
	                       "minimum cut.",
	        .pseudocode = {"flow = 0 on every edge", "repeat:",
	                       "  BFS from s over edges with room (forward: not full, backward: has flow)",
	                       "  if t was not reached: stop", "  b = the smallest room on the path s → t",
	                       "  push b along the path (backward edges lose flow)",
	                       "minimum cut: the nodes the last BFS reached | the rest"},
	        .time = "O(V E²)",
	        .space = "O(V + E)",
	        .kind = GraphKind::Directed,
	        .negativeWeights = false,
	        .distanceName = "push",
	        .stepUnit = "round",
	        .run = edmondsKarp,
	    },
	    {
	        .id = "dinic",
	        .name = "Dinic (max flow)",
	        .family = "Flow and matching",
	        .description = "Maximum flow in phases. A breadth-first search gives each node its level in the "
	                       "residual graph; then depth-first searches push flow only along edges that go one "
	                       "level down, until no such path is left (a blocking flow). Dead ends are skipped "
	                       "for the rest of the phase. At most V phases.",
	        .pseudocode = {"flow = 0 on every edge",
	                       "while a BFS from s reaches t:", "  level[v] = BFS depth over edges with room",
	                       "  DFS from s along edges level → level + 1 with room",
	                       "  at t: push the smallest room along the path; start again at s",
	                       "  a node with no way on is a dead end: step back, skip it",
	                       "minimum cut: the nodes the last BFS reached | the rest"},
	        .time = "O(V² E)",
	        .space = "O(V + E)",
	        .kind = GraphKind::Directed,
	        .negativeWeights = false,
	        .distanceName = "level",
	        .stepUnit = "push",
	        .run = dinic,
	    },
	    {
	        .id = "hopcroft_karp",
	        .name = "Hopcroft-Karp (matching)",
	        .family = "Flow and matching",
	        .description = "The most edges that share no node, on a bipartite graph (two sides, edges only "
	                       "between them; the node colours). Each phase layers the graph by a breadth-first "
	                       "search from every free left node, then finds as many shortest augmenting paths "
	                       "(free, matched, free, ... edges from a free node to a free node) as it can and "
	                       "flips them: the matching grows by one per path.",
	        .pseudocode = {"split the nodes into two sides (BFS); an edge inside a side: not bipartite",
	                       "repeat:",
	                       "  BFS from the free left nodes: free edges to the right, matched edges back",
	                       "  if no free right node was reached: stop",
	                       "  DFS from each free left node along the layers to a free right node",
	                       "  flip the path: its free edges join the matching, its matched edges leave",
	                       "the matching is maximum"},
	        .time = "O(E sqrt(V))",
	        .space = "O(V + E)",
	        .kind = GraphKind::Undirected,
	        .distanceName = "layer",
	        .stepUnit = "phase",
	        .run = hopcroftKarp,
	    },
	};
}

} // namespace graphs
