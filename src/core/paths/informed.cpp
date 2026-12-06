// Searches guided by a heuristic: an estimate of the remaining cost to the goal
#include "common.hpp"

#include <algorithm>
#include <functional>
#include <queue>
#include <string>
#include <tuple>
#include <vector>

namespace paths {
namespace {

// Priority queue entry: (priority, tie-break, node). Ties go to the entry with the smaller
// heuristic (closer to the goal), then to the older entry, so runs are deterministic.
using Entry = std::tuple<long long, long long, long long, int>;
using MinQueue = std::priority_queue<Entry, std::vector<Entry>, std::greater<>>;

Generator<Event> greedyBestFirst(GraphTracer& t, const SearchProblem& p) {
	MinQueue open;
	long long order = 0;
	co_yield t.reach(p.start, -1, 0, 0);
	open.emplace(p.space.heuristic(p.start, p.goal), 0, order++, p.start);
	std::vector<Arc> arcs;
	while (!open.empty()) {
		int u = std::get<3>(open.top());
		open.pop();
		if (t.markOf(u) == NodeMark::Visited) {
			continue;
		}
		t.beginStep();
		co_yield t.mark(u, NodeMark::Visited, 3);
		if (u == p.goal) {
			YIELD_FROM(markPath(t, chainTo(t, u), 3));
			co_return;
		}
		p.space.neighbors(u, arcs);
		for (const Arc& arc : arcs) {
			if (t.markOf(arc.to) == NodeMark::Unseen) {
				co_yield t.reach(arc.to, u, t.distanceOf(u) + arc.cost, 4);
				open.emplace(p.space.heuristic(arc.to, p.goal), 0, order++, arc.to);
			}
		}
	}
	YIELD_FROM(noPath(t, 5));
}

// A* with f = g + weight * h. Weight 1 is plain A*; a larger weight trusts the estimate more: fewer
// expansions, but the path can cost up to weight times the cheapest.
Generator<Event> weightedAStar(GraphTracer& t, const SearchProblem& p, long long weight) {
	MinQueue open;
	long long order = 0;
	co_yield t.reach(p.start, -1, 0, 0);
	long long h0 = p.space.heuristic(p.start, p.goal);
	open.emplace(weight * h0, h0, order++, p.start);
	std::vector<Arc> arcs;
	while (!open.empty()) {
		int u = std::get<3>(open.top());
		open.pop();
		if (t.markOf(u) == NodeMark::Visited) {
			continue; // outdated entry
		}
		t.beginStep();
		co_yield t.mark(u, NodeMark::Visited, 4);
		if (u == p.goal) {
			YIELD_FROM(markPath(t, chainTo(t, u), 4));
			co_return;
		}
		p.space.neighbors(u, arcs);
		long long g = t.distanceOf(u);
		for (const Arc& arc : arcs) {
			// With a consistent heuristic a closed node never gets cheaper
			if (t.markOf(arc.to) != NodeMark::Visited && g + arc.cost < t.distanceOf(arc.to)) {
				co_yield t.reach(arc.to, u, g + arc.cost, 6);
				long long h = p.space.heuristic(arc.to, p.goal);
				open.emplace(g + arc.cost + weight * h, h, order++, arc.to);
			}
		}
	}
	YIELD_FROM(noPath(t, 7));
}

Generator<Event> aStar(GraphTracer& t, const SearchProblem& p) {
	YIELD_FROM(weightedAStar(t, p, 1));
}

Generator<Event> weightedAStar2(GraphTracer& t, const SearchProblem& p) {
	YIELD_FROM(weightedAStar(t, p, 2));
}

// IDA*: depth-first searches with a growing bound on f = g + h. The depth-first search is iterative
// (an explicit stack) so the recursion does not have to pass events through many coroutine frames.
// Per iteration it remembers the best g of each node and prunes worse arrivals; this keeps the
// result optimal and stops the search from re-exploring the same cells exponentially often.
Generator<Event> iterativeDeepeningAStar(GraphTracer& t, const SearchProblem& p) {
	struct Frame {
		int node;
		std::vector<Arc> arcs;
		size_t next = 0;
	};
	int n = p.space.nodeCount();
	long long bound = p.space.heuristic(p.start, p.goal);
	std::vector<long long> bestG(static_cast<size_t>(n));
	std::vector<int> touched;
	for (int iteration = 1;; iteration++) {
		t.beginStep();
		co_yield t.message("Iteration " + std::to_string(iteration) + ": bound f <= " + std::to_string(bound),
		                   0);
		// Clear the previous iteration's marks
		for (int node : touched) {
			if (t.markOf(node) != NodeMark::Unseen) {
				co_yield t.mark(node, NodeMark::Unseen, 1);
			}
		}
		touched.clear();
		std::ranges::fill(bestG, INF_DISTANCE);

		long long nextBound = INF_DISTANCE;
		std::vector<Frame> stack;
		auto enter = [&](int node, int parent, long long g) {
			bestG[static_cast<size_t>(node)] = g;
			touched.push_back(node);
			Frame frame{node, {}, 0};
			p.space.neighbors(node, frame.arcs);
			stack.push_back(std::move(frame));
			return t.reach(node, parent, g, 8);
		};
		co_yield t.call(0, p.start, 0, static_cast<int>(bound), 2);
		co_yield enter(p.start, -1, 0);
		while (!stack.empty()) {
			Frame& top = stack.back();
			int u = top.node;
			if (u == p.goal) {
				std::vector<int> nodes;
				nodes.reserve(stack.size());
				for (const Frame& frame : stack) {
					nodes.push_back(frame.node);
				}
				YIELD_FROM(markPath(t, std::move(nodes), 7));
				co_return;
			}
			if (top.next == top.arcs.size()) {
				// All neighbours tried: back up
				stack.pop_back();
				co_yield t.mark(u, NodeMark::Visited, 9);
				co_yield t.ret(stack.empty() ? 2 : 8);
				continue;
			}
			Arc arc = top.arcs[top.next++];
			long long g = t.distanceOf(u) + arc.cost;
			long long f = g + p.space.heuristic(arc.to, p.goal);
			if (f > bound) {
				nextBound = std::min(nextBound, f);
				continue; // over the bound: remember the smallest f that was cut off
			}
			if (g >= bestG[static_cast<size_t>(arc.to)]) {
				continue; // reached before in this iteration at least as cheaply (or it is on the path)
			}
			co_yield t.call(0, arc.to, static_cast<int>(g), static_cast<int>(bound), 8);
			co_yield enter(arc.to, u, g);
		}
		if (nextBound == INF_DISTANCE) {
			YIELD_FROM(noPath(t, 3));
			co_return;
		}
		bound = nextBound;
	}
}

} // namespace

std::vector<PathAlgorithm> informedSearches() {
	return {
	    {
	        .id = "greedy",
	        .name = "Greedy best-first search",
	        .family = "Informed (heuristic)",
	        .description = "Always expands the node that looks closest to the goal by the heuristic alone, "
	                       "ignoring the cost so far. Often very fast, but the path can be far from the "
	                       "cheapest one.",
	        .pseudocode = {"open = [(h(start), start)]", "while open is not empty:", "  u = pop lowest h",
	                       "  if u visited: skip; visit u (stop at the goal)",
	                       "  for each unseen neighbour v: parent[v] = u; push (h(v), v)", "no path"},
	        .time = "O(E log V)",
	        .space = "O(V)",
	        .optimality = Optimality::None,
	        .usesHeuristic = true,
	        .stepUnit = "expansion",
	        .run = greedyBestFirst,
	    },
	    {
	        .id = "astar",
	        .name = "A*",
	        .family = "Informed (heuristic)",
	        .description =
	            "Dijkstra guided by a heuristic: expands the node with the smallest f = g + h, "
	            "the cost so far plus an estimate of the rest (octile/Manhattan distance on grids, "
	            "straight-line distance on graphs). The estimate never overestimates, so the "
	            "path is the cheapest.",
	        .pseudocode = {"g[start] = 0; open = [(h(start), start)]", "while open is not empty:",
	                       "  u = pop lowest f = g + h", "  if u closed: skip (outdated entry)",
	                       "  close u; if u == goal: follow the parents back",
	                       "  for each neighbour v, cost w:",
	                       "    if g[u] + w < g[v]: g[v] = g[u] + w; parent[v] = u; push", "no path"},
	        .time = "O(E log V)",
	        .space = "O(V)",
	        .optimality = Optimality::Cost,
	        .usesHeuristic = true,
	        .stepUnit = "expansion",
	        .run = aStar,
	    },
	    {
	        .id = "weighted_astar",
	        .name = "Weighted A* (w = 2)",
	        .family = "Informed (heuristic)",
	        .description =
	            "A* that counts the estimate twice: f = g + 2h. It heads for the goal much more "
	            "directly and expands far fewer nodes, but gives up the guarantee: the path can cost "
	            "up to twice the cheapest. Between A* (w = 1) and greedy best-first (w = infinity).",
	        .pseudocode = {"g[start] = 0; open = [(2 h(start), start)]", "while open is not empty:",
	                       "  u = pop lowest f = g + 2 h", "  if u closed: skip (outdated entry)",
	                       "  close u; if u == goal: follow the parents back",
	                       "  for each neighbour v, cost w:",
	                       "    if g[u] + w < g[v]: g[v] = g[u] + w; parent[v] = u; push", "no path"},
	        .time = "O(E log V)",
	        .space = "O(V)",
	        .optimality = Optimality::None, // at most twice the cheapest cost
	        .usesHeuristic = true,
	        .stepUnit = "expansion",
	        .run = weightedAStar2,
	    },
	    {
	        .id = "idastar",
	        .name = "IDA*",
	        .family = "Informed (heuristic)",
	        .description = "Iterative deepening A*: depth-first searches that stop where f = g + h exceeds a "
	                       "bound; each iteration raises the bound to the smallest f that was cut off. Needs "
	                       "memory only for the current path (purple), but repeats work; many different "
	                       "weights mean many iterations.",
	        .pseudocode = {"bound = h(start)", "loop:", "  t = search(start, 0, bound)",
	                       "  if t == INF: no path", "  bound = t", "search(u, g, bound):",
	                       "  f = g + h(u); if f > bound: return f", "  if u == goal: found",
	                       "  for each neighbour v: t = search(v, g + w, bound)", "  return the smallest t"},
	        .time = "O(b^d)",
	        .space = "O(d)",
	        .optimality = Optimality::Cost,
	        .usesHeuristic = true,
	        .stepUnit = "iteration",
	        .calls = {{"search", {"u", "g", "bound"}, 1, CallRange::None}},
	        .run = iterativeDeepeningAStar,
	    },
	};
}

} // namespace paths
