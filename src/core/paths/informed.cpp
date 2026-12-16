// Searches guided by a heuristic: an estimate of the remaining cost to the goal
#include "common.hpp"

#include <algorithm>
#include <array>
#include <cstddef>
#include <format>
#include <functional>
#include <queue>
#include <string>
#include <tuple>
#include <utility>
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
	open.emplace(estimate(p, p.start, p.goal), 0, order++, p.start);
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
				open.emplace(estimate(p, arc.to, p.goal), 0, order++, arc.to);
			}
		}
	}
	YIELD_FROM(noPath(t, 5));
}

// A* with f = g + w h, w = tenths / 10, ordered by 10 f = 10 g + tenths h (integers). w = 1 is plain
// A*; a larger weight trusts the estimate more: fewer expansions, but the path can cost up to w times
// the cheapest.
Generator<Event> weightedAStar(GraphTracer& t, const SearchProblem& p, long long tenths) {
	MinQueue open;
	long long order = 0;
	co_yield t.reach(p.start, -1, 0, 0);
	long long h0 = estimate(p, p.start, p.goal);
	open.emplace(tenths * h0, h0, order++, p.start);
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
				long long h = estimate(p, arc.to, p.goal);
				open.emplace(10 * (g + arc.cost) + tenths * h, h, order++, arc.to);
			}
		}
	}
	YIELD_FROM(noPath(t, 7));
}

Generator<Event> aStar(GraphTracer& t, const SearchProblem& p) {
	YIELD_FROM(weightedAStar(t, p, 10));
}

Generator<Event> weightedAStarW(GraphTracer& t, const SearchProblem& p) {
	YIELD_FROM(weightedAStar(t, p, std::clamp(p.weightTenths, 10, 50)));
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
	long long bound = estimate(p, p.start, p.goal);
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
			long long f = g + estimate(p, arc.to, p.goal);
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

// Bidirectional A* with the average potential (Ikeda et al. 1994; Goldberg and Harrelson 2005):
// p(v) = (h(v, goal) - h(start, v)) / 2. With consistent estimates the reduced edge costs
// w(u, v) - p(u) + p(v) are >= 0, and the forward search on them is ordered by d_f(v) + p(v), the
// backward search (reduced by -p) by d_b(v) - p(v). That is bidirectional Dijkstra on the reduced
// costs, so its stopping rule stays exact: once the two smallest keys add up to at least mu (the best
// path seen, in real costs: the potentials cancel along a whole path), no path can be cheaper. Keys are
// doubled to stay integers. Like bidirectional Dijkstra, a finished node keeps its parent.
Generator<Event> bidirectionalAStar(GraphTracer& t, const SearchProblem& p) {
	if (p.start == p.goal) {
		co_yield t.reach(p.start, -1, 0, 0);
		YIELD_FROM(markPath(t, {p.start}, 7));
		co_return;
	}
	int n = p.space.nodeCount();
	struct Side {
		std::vector<long long> dist;
		std::vector<int> parent;
		std::vector<bool> done;
		std::priority_queue<std::pair<long long, int>, std::vector<std::pair<long long, int>>, std::greater<>>
		    queue; // (doubled key, node)
	};
	std::array<Side, 2> sides; // 0 = from the start, 1 = from the goal (along reversed edges)
	for (Side& side : sides) {
		side.dist.assign(static_cast<size_t>(n), INF_DISTANCE);
		side.parent.assign(static_cast<size_t>(n), -1);
		side.done.assign(static_cast<size_t>(n), false);
	}
	// 2 p(v), and the doubled key of v on side s
	auto potential = [&p](int v) { return estimate(p, v, p.goal) - estimate(p, p.start, v); };
	auto key = [&potential](int s, long long d, int v) { return 2 * d + (s == 0 ? 1 : -1) * potential(v); };
	std::vector<int> owner(static_cast<size_t>(n), -1); // which side the drawing shows for a node
	auto at = [](std::vector<long long>& v, int i) -> long long& { return v[static_cast<size_t>(i)]; };
	at(sides[0].dist, p.start) = 0;
	at(sides[1].dist, p.goal) = 0;
	sides[0].queue.emplace(key(0, 0, p.start), p.start);
	sides[1].queue.emplace(key(1, 0, p.goal), p.goal);
	owner[static_cast<size_t>(p.start)] = 0;
	owner[static_cast<size_t>(p.goal)] = 1;
	co_yield t.reach(p.start, -1, 0, 0);
	co_yield t.reach(p.goal, -1, 0, 0, NodeMark::FrontierB);

	long long mu = INF_DISTANCE;
	int meetFrom = -1; // the best path so far: start .. meetFrom -> meetTo .. goal
	int meetTo = -1;
	std::vector<Arc> arcs;
	while (true) {
		for (Side& side : sides) {
			while (!side.queue.empty() && side.done[static_cast<size_t>(side.queue.top().second)]) {
				side.queue.pop();
			}
		}
		if (sides[0].queue.empty() || sides[1].queue.empty()) {
			break;
		}
		long long top0 = sides[0].queue.top().first;
		long long top1 = sides[1].queue.top().first;
		if (mu < INF_DISTANCE && top0 + top1 >= 2 * mu) {
			co_yield t.message(
			    std::format("Stop: the smallest keys add up to {:.1f}, no cheaper than the best "
			                "path {}",
			                static_cast<double>(top0 + top1) / 2.0, mu),
			    6);
			break;
		}
		int s = top0 <= top1 ? 0 : 1;
		Side& side = sides[static_cast<size_t>(s)];
		Side& other = sides[static_cast<size_t>(1 - s)];
		int u = side.queue.top().second;
		side.queue.pop();
		side.done[static_cast<size_t>(u)] = true;
		t.beginStep();
		if (owner[static_cast<size_t>(u)] == s) {
			co_yield t.mark(u, s == 0 ? NodeMark::Visited : NodeMark::VisitedB, 3);
		}
		if (s == 0) {
			p.space.neighbors(u, arcs);
		} else {
			p.space.predecessors(u, arcs);
		}
		long long d = at(side.dist, u);
		for (const Arc& arc : arcs) {
			int v = arc.to;
			if (!side.done[static_cast<size_t>(v)] && d + arc.cost < at(side.dist, v)) {
				at(side.dist, v) = d + arc.cost;
				side.parent[static_cast<size_t>(v)] = u;
				side.queue.emplace(key(s, d + arc.cost, v), v);
				if (owner[static_cast<size_t>(v)] == -1 || owner[static_cast<size_t>(v)] == s) {
					owner[static_cast<size_t>(v)] = s;
					co_yield t.reach(v, u, d + arc.cost, 4,
					                 s == 0 ? NodeMark::Frontier : NodeMark::FrontierB);
				}
			}
			if (at(other.dist, v) < INF_DISTANCE && d + arc.cost + at(other.dist, v) < mu) {
				mu = d + arc.cost + at(other.dist, v);
				meetFrom = s == 0 ? u : v;
				meetTo = s == 0 ? v : u;
				co_yield t.message("The searches meet: a path of cost " + std::to_string(mu), 5);
			}
		}
	}
	if (meetFrom == -1) {
		YIELD_FROM(noPath(t, 8));
		co_return;
	}
	std::vector<int> nodes;
	for (int v = meetFrom; v != -1; v = sides[0].parent[static_cast<size_t>(v)]) {
		nodes.push_back(v);
	}
	std::ranges::reverse(nodes);
	for (int v = meetTo; v != -1; v = sides[1].parent[static_cast<size_t>(v)]) {
		nodes.push_back(v);
	}
	YIELD_FROM(markPath(t, std::move(nodes), 7));
}

// Beam search: breadth-first by layers, but each layer keeps only the BEAM_WIDTH cells with the
// lowest h; the rest are dropped for good. Little memory, often fast, but not complete: when every way
// to the goal has been dropped it fails although a path exists.
constexpr int BEAM_WIDTH = 4;

Generator<Event> beamSearch(GraphTracer& t, const SearchProblem& p) {
	co_yield t.reach(p.start, -1, 0, 0);
	std::vector<int> layer{p.start};
	std::vector<Arc> arcs;
	for (int depth = 0; !layer.empty(); depth++) {
		t.beginStep();
		co_yield t.message(std::format("Layer {}: {} cells in the beam", depth, layer.size()), 1);
		std::vector<std::pair<long long, int>> next; // (h, cell) in the order found
		for (int u : layer) {
			co_yield t.mark(u, NodeMark::Visited, 2);
			if (u == p.goal) {
				YIELD_FROM(markPath(t, chainTo(t, u), 2));
				co_return;
			}
			p.space.neighbors(u, arcs);
			for (const Arc& arc : arcs) {
				if (t.markOf(arc.to) == NodeMark::Unseen) {
					co_yield t.reach(arc.to, u, t.distanceOf(u) + arc.cost, 3);
					next.emplace_back(estimate(p, arc.to, p.goal), arc.to);
				}
			}
		}
		std::ranges::stable_sort(next, {}, &std::pair<long long, int>::first);
		layer.clear();
		for (std::size_t i = 0; i < next.size(); i++) {
			if (i < static_cast<std::size_t>(BEAM_WIDTH)) {
				layer.push_back(next[i].second);
			} else {
				co_yield t.mark(next[i].second, NodeMark::Scanned, 4);
			}
		}
	}
	t.beginStep();
	t.setPath({});
	co_yield t.message("Beam search failed: every way to the goal fell out of the beam (it is not complete)",
	                   5);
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
	        .name = "Weighted A*",
	        .family = "Informed (heuristic)",
	        .description =
	            "A* that counts the estimate w times: f = g + w h (w from 1 to 5, 2 by default). It "
	            "heads for the goal more directly and expands far fewer nodes, but gives up the "
	            "guarantee: the path can cost up to w times the cheapest. Between A* (w = 1) and "
	            "greedy best-first (w = infinity).",
	        .pseudocode = {"g[start] = 0; open = [(w h(start), start)]", "while open is not empty:",
	                       "  u = pop lowest f = g + w h", "  if u closed: skip (outdated entry)",
	                       "  close u; if u == goal: follow the parents back",
	                       "  for each neighbour v, cost w:",
	                       "    if g[u] + w < g[v]: g[v] = g[u] + w; parent[v] = u; push", "no path"},
	        .time = "O(E log V)",
	        .space = "O(V)",
	        .optimality = Optimality::None, // at most w times the cheapest cost
	        .usesHeuristic = true,
	        .usesWeight = true,
	        .stepUnit = "expansion",
	        .run = weightedAStarW,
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
	    {
	        .id = "bidirectional_astar",
	        .name = "Bidirectional A*",
	        .family = "Informed (heuristic)",
	        .description =
	            "A* from the start and from the goal at once (orange: from the goal), each guided "
	            "towards the other end by the average of the two estimates, p(v) = (h(v, goal) - "
	            "h(start, v)) / 2. That turns it into bidirectional Dijkstra on costs adjusted by p, "
	            "so the usual rule stops it exactly: when the two smallest keys add up to the best "
	            "path found. Cheapest path with a consistent heuristic.",
	        .pseudocode = {"dist_f[start] = dist_b[goal] = 0; mu = infinity",
	                       "p(v) = (h(v, goal) - h(start, v)) / 2; keys: d_f + p forward, d_b - p backward",
	                       "while both queues are not empty:",
	                       "  side = the smaller key; u = pop it; visit u",
	                       "  for each edge u -> v (reversed for the goal side): relax dist_side[v]",
	                       "    if v was reached from the other side: mu = min(mu, path through u, v)",
	                       "  stop when min key_f + min key_b >= mu", "path: start .. meeting edge .. goal",
	                       "no path"},
	        .time = "O((V + E) log V)",
	        .space = "O(V)",
	        .optimality = Optimality::Cost,
	        .usesHeuristic = true,
	        .stepUnit = "expansion",
	        .run = bidirectionalAStar,
	    },
	};
}

std::vector<PathAlgorithm> beamSearches() {
	return {
	    {
	        .id = "beam",
	        .name = "Beam search (width 4)",
	        .family = "Informed (heuristic)",
	        .description =
	            "Breadth-first by layers, but every layer keeps only the 4 cells with the lowest "
	            "heuristic and drops the rest for good (grey). Needs little memory and often finds "
	            "a path quickly, but it is not complete: when every way to the goal fell out of the "
	            "beam it fails although there is a path.",
	        .pseudocode = {"beam = [start]",
	                       "while the beam is not empty:", "  visit each cell of the beam (stop at the goal)",
	                       "  add their unseen neighbours to the next layer",
	                       "  keep the 4 with the lowest h, drop the rest for good",
	                       "failed: the goal fell out of the beam"},
	        .time = "O(d b log b)",
	        .space = "O(b)",
	        .optimality = Optimality::None,
	        .usesHeuristic = true,
	        .gridOnly = true,
	        .stepUnit = "layer",
	        .run = beamSearch,
	    },
	};
}

} // namespace paths
