// Searches that know nothing about where the goal is
#include "common.hpp"

#include <algorithm>
#include <array>
#include <deque>
#include <functional>
#include <queue>
#include <ranges>
#include <string>
#include <utility>
#include <vector>

namespace paths {
namespace {

Generator<Event> breadthFirst(GraphTracer& t, const SearchProblem& p) {
	std::deque<int> queue{p.start};
	co_yield t.reach(p.start, -1, 0, 0);
	std::vector<Arc> arcs;
	while (!queue.empty()) {
		int u = queue.front();
		queue.pop_front();
		t.beginStep();
		co_yield t.mark(u, NodeMark::Visited, 2);
		if (u == p.goal) {
			YIELD_FROM(markPath(t, chainTo(t, u), 3));
			co_return;
		}
		p.space.neighbors(u, arcs);
		for (const Arc& arc : arcs) {
			if (t.markOf(arc.to) == NodeMark::Unseen) {
				co_yield t.reach(arc.to, u, t.distanceOf(u) + 1, 5);
				queue.push_back(arc.to);
			}
		}
	}
	YIELD_FROM(noPath(t, 6));
}

Generator<Event> depthFirst(GraphTracer& t, const SearchProblem& p) {
	std::vector<int> stack{p.start};
	co_yield t.reach(p.start, -1, 0, 0);
	std::vector<Arc> arcs;
	while (!stack.empty()) {
		int u = stack.back();
		stack.pop_back();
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
		// Pushed in reverse so the first neighbour is explored first
		for (const Arc& arc : arcs | std::views::reverse) {
			if (t.markOf(arc.to) != NodeMark::Visited) {
				co_yield t.reach(arc.to, u, t.distanceOf(u) + 1, 4);
				stack.push_back(arc.to);
			}
		}
	}
	YIELD_FROM(noPath(t, 5));
}

Generator<Event> bidirectionalBreadthFirst(GraphTracer& t, const SearchProblem& p) {
	if (p.start == p.goal) {
		co_yield t.reach(p.start, -1, 0, 0);
		YIELD_FROM(markPath(t, {p.start}, 6));
		co_return;
	}
	// Forward search from the start (Frontier/Visited) and backward from the goal (FrontierB/VisitedB).
	// A backward node's parent is its next node towards the goal.
	std::vector<int> forward{p.start};
	std::vector<int> backward{p.goal};
	co_yield t.reach(p.start, -1, 0, 0);
	co_yield t.reach(p.goal, -1, 0, 0, NodeMark::FrontierB);
	std::vector<Arc> arcs;
	auto seenForward = [&t](int v) {
		return t.markOf(v) == NodeMark::Frontier || t.markOf(v) == NodeMark::Visited;
	};
	auto seenBackward = [&t](int v) {
		return t.markOf(v) == NodeMark::FrontierB || t.markOf(v) == NodeMark::VisitedB;
	};
	while (!forward.empty() && !backward.empty()) {
		bool fromStart = forward.size() <= backward.size();
		std::vector<int>& level = fromStart ? forward : backward;
		std::vector<int> next;
		long long best = INF_DISTANCE;
		std::pair<int, int> meeting{-1, -1}; // (forward node, backward node)
		t.beginStep();
		for (int u : level) {
			co_yield t.mark(u, fromStart ? NodeMark::Visited : NodeMark::VisitedB, 2);
			if (fromStart) {
				p.space.neighbors(u, arcs);
			} else {
				p.space.predecessors(u, arcs);
			}
			for (const Arc& arc : arcs) {
				int v = arc.to;
				bool otherSide = fromStart ? seenBackward(v) : seenForward(v);
				if (otherSide) {
					long long total = t.distanceOf(u) + 1 + t.distanceOf(v);
					if (total < best) {
						best = total;
						meeting = fromStart ? std::pair{u, v} : std::pair{v, u};
						co_yield t.message("The searches meet", 4);
					}
				} else if (t.markOf(v) == NodeMark::Unseen) {
					co_yield t.reach(v, u, t.distanceOf(u) + 1, 5,
					                 fromStart ? NodeMark::Frontier : NodeMark::FrontierB);
					next.push_back(v);
				}
			}
		}
		if (meeting.first != -1) {
			std::vector<int> nodes = chainTo(t, meeting.first);
			// The backward half: follow the parents from the meeting node to the goal
			for (int v = meeting.second; v != -1; v = t.parentOf(v)) {
				nodes.push_back(v);
			}
			YIELD_FROM(markPath(t, std::move(nodes), 6));
			co_return;
		}
		level = std::move(next);
	}
	YIELD_FROM(noPath(t, 7));
}

Generator<Event> dijkstra(GraphTracer& t, const SearchProblem& p) {
	using Entry = std::pair<long long, int>; // (distance, node)
	std::priority_queue<Entry, std::vector<Entry>, std::greater<>> queue;
	co_yield t.reach(p.start, -1, 0, 0);
	queue.emplace(0, p.start);
	std::vector<Arc> arcs;
	while (!queue.empty()) {
		auto [d, u] = queue.top();
		queue.pop();
		if (t.markOf(u) == NodeMark::Visited) {
			continue; // an outdated entry: u was reached more cheaply since
		}
		t.beginStep();
		co_yield t.mark(u, NodeMark::Visited, 4);
		if (u == p.goal) {
			YIELD_FROM(markPath(t, chainTo(t, u), 4));
			co_return;
		}
		p.space.neighbors(u, arcs);
		for (const Arc& arc : arcs) {
			if (t.markOf(arc.to) != NodeMark::Visited && d + arc.cost < t.distanceOf(arc.to)) {
				co_yield t.reach(arc.to, u, d + arc.cost, 6);
				queue.emplace(d + arc.cost, arc.to);
			}
		}
	}
	YIELD_FROM(noPath(t, 7));
}

// Dijkstra from both ends at once; each round the side whose queue holds the smaller distance
// expands. Every edge scanned between the two sides is a candidate path (mu = its total cost); the
// search stops once the two queue minimums together cannot beat mu. The distances of each side are
// kept here (a node can be reached from both), the tracer shows the side that reached it first.
Generator<Event> bidirectionalDijkstra(GraphTracer& t, const SearchProblem& p) {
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
		    queue;
	};
	std::array<Side, 2> sides; // 0 = from the start, 1 = from the goal (along reversed edges)
	for (Side& side : sides) {
		side.dist.assign(static_cast<size_t>(n), INF_DISTANCE);
		side.parent.assign(static_cast<size_t>(n), -1);
		side.done.assign(static_cast<size_t>(n), false);
	}
	std::vector<int> owner(static_cast<size_t>(n), -1); // which side the drawing shows for a node
	auto at = [](std::vector<long long>& v, int i) -> long long& { return v[static_cast<size_t>(i)]; };
	at(sides[0].dist, p.start) = 0;
	at(sides[1].dist, p.goal) = 0;
	sides[0].queue.emplace(0, p.start);
	sides[1].queue.emplace(0, p.goal);
	owner[static_cast<size_t>(p.start)] = 0;
	owner[static_cast<size_t>(p.goal)] = 1;
	co_yield t.reach(p.start, -1, 0, 0);
	co_yield t.reach(p.goal, -1, 0, 0, NodeMark::FrontierB);

	long long mu = INF_DISTANCE;
	int meetFrom = -1; // the best path so far: start .. meetFrom -> meetTo .. goal
	int meetTo = -1;
	std::vector<Arc> arcs;
	while (true) {
		// Drop outdated queue entries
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
		if (top0 + top1 >= mu) {
			co_yield t.message("Stop: the queues' minimums " + std::to_string(top0) + " + " +
			                       std::to_string(top1) + " cannot beat the best path " + std::to_string(mu),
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
			// A node this side has finished keeps its parent: with a negative edge it could get a cheaper
			// distance, and its parents would form a cycle that the path could not be read back from
			if (!side.done[static_cast<size_t>(v)] && d + arc.cost < at(side.dist, v)) {
				at(side.dist, v) = d + arc.cost;
				side.parent[static_cast<size_t>(v)] = u;
				side.queue.emplace(d + arc.cost, v);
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

} // namespace

std::vector<PathAlgorithm> uninformedSearches() {
	return {
	    {
	        .id = "bfs",
	        .name = "Breadth-first search",
	        .family = "Uninformed",
	        .description = "Explores in rings: first every node one step away, then two steps, and so on, "
	                       "using a queue. Finds the path with the fewest steps but ignores the weights.",
	        .pseudocode = {"queue = [start]; mark start seen", "while queue is not empty:",
	                       "  u = queue.pop_front()", "  if u == goal: follow the parents back",
	                       "  for each neighbour v of u:", "    if v not seen: parent[v] = u; queue.push(v)",
	                       "no path"},
	        .time = "O(V + E)",
	        .space = "O(V)",
	        .optimality = Optimality::Hops,
	        .ignoresWeights = true,
	        .stepUnit = "expansion",
	        .run = breadthFirst,
	    },
	    {
	        .id = "dfs",
	        .name = "Depth-first search",
	        .family = "Uninformed",
	        .description =
	            "Follows one direction as deep as it can with a stack and backtracks at dead ends. "
	            "Finds a path if there is one, but usually a long, winding one.",
	        .pseudocode = {"stack = [start]", "while stack is not empty:", "  u = stack.pop()",
	                       "  if u visited: skip; else visit u (stop at the goal)",
	                       "  for each neighbour v not visited: parent[v] = u; stack.push(v)", "no path"},
	        .time = "O(V + E)",
	        .space = "O(V)",
	        .optimality = Optimality::None,
	        .ignoresWeights = true,
	        .stepUnit = "expansion",
	        .run = depthFirst,
	    },
	    {
	        .id = "bidirectional_bfs",
	        .name = "Bidirectional BFS",
	        .family = "Uninformed",
	        .description = "Two breadth-first searches, one from the start and one from the goal (other "
	                       "colour), always growing the smaller one by a whole ring. They stop when they "
	                       "meet; two small circles cover far fewer nodes than one big one.",
	        .pseudocode = {"front = [start], back = [goal]",
	                       "while both are not empty:", "  expand the smaller side by one level",
	                       "  for each neighbour v:", "    if the other side has seen v: they meet",
	                       "    elif v unseen: add v to this side",
	                       "  after a meeting: join both halves into the path", "no path"},
	        .time = "O(b^(d/2))",
	        .space = "O(b^(d/2))",
	        .optimality = Optimality::Hops,
	        .ignoresWeights = true,
	        .stepUnit = "level",
	        .run = bidirectionalBreadthFirst,
	    },
	    {
	        .id = "dijkstra",
	        .name = "Dijkstra",
	        .family = "Uninformed",
	        .description = "Always expands the unvisited node with the smallest known distance (a priority "
	                       "queue), so every visited node has its final, cheapest distance. Finds the "
	                       "cheapest path with non-negative weights.",
	        .pseudocode = {"dist[start] = 0; queue = [(0, start)]", "while queue is not empty:",
	                       "  (d, u) = queue.pop_min()", "  if u visited: skip (outdated entry)",
	                       "  visit u; if u == goal: follow the parents back",
	                       "  for each neighbour v, cost w:",
	                       "    if d + w < dist[v]: dist[v] = d + w; parent[v] = u; push", "no path"},
	        .time = "O((V + E) log V)",
	        .space = "O(V)",
	        .optimality = Optimality::Cost,
	        .stepUnit = "expansion",
	        .run = dijkstra,
	    },
	    {
	        .id = "bidijkstra",
	        .name = "Bidirectional Dijkstra",
	        .family = "Uninformed",
	        .description =
	            "Dijkstra from the start and from the goal at the same time (orange: from the goal), "
	            "always growing the side with the smaller distance. When the two meet, the best "
	            "connection found is not yet final: the search stops only once the two smallest queue "
	            "distances add up to at least its cost. Explores about half the area of Dijkstra.",
	        .pseudocode =
	            {"dist_f[start] = dist_b[goal] = 0; mu = infinity", "while both queues are not empty:",
	             "  side = the queue with the smaller minimum; u = its pop_min()", "  visit u from that side",
	             "  for each edge u -> v (reversed for the goal side): relax dist_side[v]",
	             "    if v was reached from the other side: mu = min(mu, path through u, v)",
	             "  stop when min_f + min_b >= mu", "path: start .. meeting edge .. goal", "no path"},
	        .time = "O((V + E) log V)",
	        .space = "O(V)",
	        .optimality = Optimality::Cost,
	        .stepUnit = "expansion",
	        .run = bidirectionalDijkstra,
	    },
	};
}

} // namespace paths
