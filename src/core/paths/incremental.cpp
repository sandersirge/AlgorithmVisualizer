// Incremental searches for dynamic pathfinding: LPA* and D* Lite repair their result when costs change
// while they run, instead of starting over.
//
// Both keep two numbers per node: g, the distance as in Dijkstra, and rhs, a one-step lookahead (the
// best g of a neighbour plus the move). A node is consistent when g == rhs; exactly the inconsistent
// nodes are in the queue. A cost change only gives the nodes next to it a new rhs; the search then
// fixes the inconsistencies that spread from there and keeps everything else it knew.
//
// Events: g and the parent are the node's distance and parent (Reach), rhs is its label (NodeLabel),
// queued nodes are Frontier, consistent reached ones Visited, the path Path. D* Lite's agent is node
// group 1 and the cells it walked group 0.
//
// Changes (SearchProblem::changes) are applied at checks before each expansion and after each move,
// once the run has emitted as many events as the change's `at`: so a run replayed with the same
// changes gives the same events, and the grid tab can restart it and seek back to where it was.
#include "common.hpp"
#include "core/grid.hpp"

#include <algorithm>
#include <format>
#include <functional>
#include <queue>
#include <string>
#include <tuple>
#include <utility>
#include <vector>

namespace paths {
namespace {

// Where each part of the two algorithms is in its pseudocode
struct Lines {
	int init;
	int pop;
	int settle;
	int raise;
	int neighbours;
	int path;
	int move;
	int change;
	int rhs;
	int queue;
};
constexpr Lines LPA_LINES{0, 2, 3, 4, 5, 6, 6, 7, 8, 9};
constexpr Lines DSTAR_LINES{0, 2, 4, 5, 6, 7, 8, 9, 10, 11};

std::string formatCost(const SearchProblem& p, long long cost) {
	if (p.grid) {
		return std::format("{:.1f}", static_cast<double>(cost) / 10.0);
	}
	return std::to_string(cost);
}

std::string plural(int count, const char* one, const char* many) {
	return std::format("{} {}", count, count == 1 ? one : many);
}

// One run of LPA* (forward: from the start towards the goal) or D* Lite (backward: from the goal
// towards the agent, which walks from the start). The run coroutines are members, so the object must
// outlive them: the public functions below keep it in their own coroutine frame.
class Incremental {
public:
	Incremental(GraphTracer& t, const SearchProblem& p, bool backward)
	    : t_(t), p_(p), backward_(backward), lines_(backward ? DSTAR_LINES : LPA_LINES),
	      n_(p.space.nodeCount()), source_(backward ? p.goal : p.start), target_(backward ? p.start : p.goal),
	      last_(p.start), via_(static_cast<size_t>(n_), -1), queued_(static_cast<size_t>(n_), -1),
	      seen_(static_cast<size_t>(n_), 0) {}

	// Events passed on so far (counted by the caller): changes with at <= emitted are due
	std::size_t emitted = 0;

	Generator<Event> lpaStar() {
		YIELD_FROM(begin());
		for (;;) {
			YIELD_FROM(compute());
			YIELD_FROM(showPath());
			if (!pending()) {
				co_return;
			}
			// Done, but the user changed costs: apply the next change and repair
			YIELD_FROM(applyDue(true));
		}
	}

	Generator<Event> dStarLite() {
		YIELD_FROM(begin());
		co_yield t_.group(target_, 1, lines_.init);
		std::vector<int> walked{target_};
		long long walkedCost = 0;
		YIELD_FROM(compute());
		std::vector<Arc> arcs;
		while (target_ != p_.goal) {
			// Costs changed since the last move: replan from here
			changed_ = false;
			YIELD_FROM(applyDue(false));
			if (changed_) {
				YIELD_FROM(compute());
			}
			if (g(target_) >= INF_DISTANCE) {
				// Walled in: the run ends here, unless the user changed costs since (the same events
				// either way, so a change made at the end lands where it was made)
				YIELD_FROM(noPath(lines_.path));
				if (!pending()) {
					co_return;
				}
				YIELD_FROM(applyDue(true));
				YIELD_FROM(compute());
				continue;
			}
			YIELD_FROM(showPath());
			// Move to the successor with the smallest c(start, s) + g(s)
			p_.space.neighbors(target_, arcs);
			int next = -1;
			long long best = INF_DISTANCE;
			long long step = 0;
			for (const Arc& arc : arcs) {
				if (g(arc.to) < INF_DISTANCE && arc.cost + g(arc.to) < best) {
					best = arc.cost + g(arc.to);
					next = arc.to;
					step = arc.cost;
				}
			}
			if (next < 0) {
				YIELD_FROM(noPath(lines_.path)); // not reached: g(start) < inf means a successor has one
				co_return;
			}
			// The new cell first: mid-move both are the agent's, so neither can become a wall
			t_.beginStep();
			co_yield t_.group(next, 1, lines_.move);
			co_yield t_.group(target_, 0, lines_.move);
			target_ = next;
			walked.push_back(next);
			walkedCost += step;
		}
		// Arrived: the walked cells are the path
		t_.beginStep();
		t_.setPath(walked);
		co_yield t_.message(std::format("Arrived at the goal: {}, cost {}",
		                                plural(static_cast<int>(walked.size()) - 1, "move", "moves"),
		                                formatCost(p_, walkedCost)),
		                    lines_.move);
		for (size_t i = 0; i < walked.size(); i++) {
			int cell = walked[i];
			int parent = i + 1 < walked.size() ? walked[i + 1] : t_.parentOf(cell);
			if (t_.parentOf(cell) != parent) {
				co_yield t_.reach(cell, parent, g(cell), lines_.move, NodeMark::Path);
			} else if (t_.markOf(cell) != NodeMark::Path) {
				co_yield t_.mark(cell, NodeMark::Path, lines_.move);
			}
		}
	}

private:
	using Key = std::pair<long long, long long>;
	// (key, stamp, node): ties go to the older entry, so runs are deterministic
	using Entry = std::tuple<long long, long long, long long, int>;

	long long g(int u) const { return t_.distanceOf(u); }
	long long rhs(int u) const { return t_.labelOf(u); }
	// LPA*: estimate from u to the goal. D* Lite: from the agent to u.
	long long h(int u) const {
		return backward_ ? p_.space.heuristic(target_, u) : p_.space.heuristic(u, target_);
	}
	Key key(int u) const {
		long long m = std::min(g(u), rhs(u));
		if (m >= INF_DISTANCE) {
			return {INF_DISTANCE, INF_DISTANCE};
		}
		return {m + h(u) + km_, m};
	}
	void push(int u) {
		auto [k1, k2] = key(u);
		queued_[static_cast<size_t>(u)] = order_;
		open_.emplace(k1, k2, order_++, u);
	}
	// Drops queue entries that were replaced or removed
	void dropStale() {
		while (!open_.empty() &&
		       queued_[static_cast<size_t>(std::get<3>(open_.top()))] != std::get<2>(open_.top())) {
			open_.pop();
		}
	}
	// The mark of a node that is not on the path
	NodeMark restMark(int u) const {
		if (queued_[static_cast<size_t>(u)] >= 0) {
			return NodeMark::Frontier;
		}
		return g(u) < INF_DISTANCE ? NodeMark::Visited : NodeMark::Unseen;
	}
	bool pending() const { return p_.changes && next_ < p_.changes->size(); }

	Generator<Event> begin() {
		co_yield t_.reach(source_, -1, INF_DISTANCE, lines_.init, NodeMark::Frontier);
		co_yield t_.label(source_, 0, lines_.init);
		push(source_);
	}

	// UpdateVertex: a new rhs from the neighbours' g, and into or out of the queue
	Generator<Event> update(int v) {
		if (v != source_) {
			// LPA*: the best way in from a predecessor; D* Lite: the best way on through a successor
			std::vector<Arc> arcs;
			if (backward_) {
				p_.space.neighbors(v, arcs);
			} else {
				p_.space.predecessors(v, arcs);
			}
			long long best = INF_DISTANCE;
			int via = -1;
			for (const Arc& arc : arcs) {
				if (g(arc.to) < INF_DISTANCE && g(arc.to) + arc.cost < best) {
					best = g(arc.to) + arc.cost;
					via = arc.to;
				}
			}
			via_[static_cast<size_t>(v)] = via;
			if (best != rhs(v)) {
				co_yield t_.label(v, best, lines_.rhs);
			}
		}
		if (g(v) != rhs(v)) {
			push(v);
			if (t_.markOf(v) != NodeMark::Frontier) {
				co_yield t_.mark(v, NodeMark::Frontier, lines_.queue);
			}
		} else {
			queued_[static_cast<size_t>(v)] = -1;
			if (t_.markOf(v) == NodeMark::Frontier) {
				co_yield t_.mark(v, restMark(v), lines_.queue);
			}
		}
	}

	// ComputeShortestPath: expands inconsistent nodes until the target is consistent and nothing in
	// the queue could still make it cheaper
	Generator<Event> compute() {
		std::vector<Arc> arcs;
		for (;;) {
			YIELD_FROM(applyDue(false));
			dropStale();
			if (open_.empty()) {
				co_return;
			}
			auto [k1, k2, stamp, u] = open_.top();
			if (Key{k1, k2} >= key(target_) && g(target_) == rhs(target_)) {
				co_return;
			}
			open_.pop();
			queued_[static_cast<size_t>(u)] = -1;
			if (Key{k1, k2} < key(u)) {
				push(u); // D* Lite: km grew since u was queued, so its key did too
				continue;
			}
			t_.beginStep();
			co_yield t_.mark(u, NodeMark::Visited, lines_.pop);
			if (g(u) > rhs(u)) {
				// Overconsistent: a cheaper way was found, settle it
				co_yield t_.reach(u, via_[static_cast<size_t>(u)], rhs(u), lines_.settle, NodeMark::Visited);
			} else {
				// Underconsistent: its way got more expensive; forget g and look again
				co_yield t_.reach(u, -1, INF_DISTANCE, lines_.raise,
				                  rhs(u) < INF_DISTANCE ? NodeMark::Frontier : NodeMark::Unseen);
				YIELD_FROM(update(u));
			}
			if (backward_) {
				p_.space.predecessors(u, arcs);
			} else {
				p_.space.neighbors(u, arcs);
			}
			std::vector<Arc> around = arcs; // update() reads the space again
			for (const Arc& arc : around) {
				YIELD_FROM(update(arc.to));
			}
		}
	}

	// Applies the changes that are due; force: at least the next one (the run would end otherwise)
	Generator<Event> applyDue(bool force) {
		while (pending() && ((*p_.changes)[next_].at <= emitted || force)) {
			force = false;
			YIELD_FROM(apply((*p_.changes)[next_++]));
		}
	}

	Generator<Event> apply(const CostChange& change) {
		Grid* grid = p_.editable;
		if (!grid) {
			co_return;
		}
		// The agent's cell, the start and the goal never become walls
		std::vector<CellChange> cells;
		int added = 0;
		int removed = 0;
		int weights = 0;
		for (const CellChange& c : change.cells) {
			if (c.cell < 0 || c.cell >= n_ || grid->weight(c.cell) == c.weight ||
			    (c.weight == Grid::WALL &&
			     (c.cell == p_.start || c.cell == p_.goal || c.cell == source_ || c.cell == target_))) {
				continue;
			}
			if (c.weight == Grid::WALL) {
				added++;
			} else if (grid->isWall(c.cell)) {
				removed++;
			} else {
				weights++;
			}
			cells.push_back(c);
		}
		if (cells.empty()) {
			co_return;
		}
		changed_ = true;
		std::vector<std::string> parts;
		if (added > 0) {
			parts.push_back(plural(added, "wall added", "walls added"));
		}
		if (removed > 0) {
			parts.push_back(plural(removed, "wall removed", "walls removed"));
		}
		if (weights > 0) {
			parts.push_back(plural(weights, "weight changed", "weights changed"));
		}
		std::string what;
		for (const std::string& part : parts) {
			what += (what.empty() ? "" : ", ") + part;
		}
		t_.beginStep();
		co_yield t_.message(std::format("Costs changed ({}): update the cells around them", what),
		                    lines_.change);
		if (backward_) {
			// The keys already queued were computed from where the agent was: km keeps them comparable
			km_ += p_.space.heuristic(last_, target_);
			last_ = target_;
		}
		for (const CellChange& c : cells) {
			grid->setWeight(c.cell, c.weight);
		}
		// A changed cell changes the moves into and out of it, and the diagonal moves past it (they need
		// both straight cells open): update it and its 8 neighbours
		seenStamp_++;
		std::vector<int> affected;
		for (const CellChange& c : cells) {
			for (int dy = -1; dy <= 1; dy++) {
				for (int dx = -1; dx <= 1; dx++) {
					int x = grid->xOf(c.cell) + dx;
					int y = grid->yOf(c.cell) + dy;
					if (!grid->inside(x, y)) {
						continue;
					}
					int v = grid->index(x, y);
					if (seen_[static_cast<size_t>(v)] != seenStamp_) {
						seen_[static_cast<size_t>(v)] = seenStamp_;
						affected.push_back(v);
					}
				}
			}
		}
		for (int v : affected) {
			YIELD_FROM(update(v));
		}
	}

	// The cheapest way between start and goal by the current g: LPA* follows the cheapest predecessors
	// back from the goal, D* Lite the cheapest successors on from the agent. Empty = none.
	std::vector<int> trace() const {
		std::vector<int> cells;
		if (g(target_) >= INF_DISTANCE) {
			return cells;
		}
		int end = backward_ ? p_.goal : p_.start;
		std::vector<Arc> arcs;
		cells.push_back(target_);
		for (int cur = target_; cur != end;) {
			if (backward_) {
				p_.space.neighbors(cur, arcs);
			} else {
				p_.space.predecessors(cur, arcs);
			}
			int best = -1;
			long long bestCost = INF_DISTANCE;
			for (const Arc& arc : arcs) {
				if (g(arc.to) < INF_DISTANCE && g(arc.to) + arc.cost < bestCost) {
					bestCost = g(arc.to) + arc.cost;
					best = arc.to;
				}
			}
			if (best < 0 || static_cast<int>(cells.size()) > n_) {
				return {};
			}
			cells.push_back(best);
			cur = best;
		}
		if (!backward_) {
			std::ranges::reverse(cells);
		}
		return cells;
	}

	// Marks the path (LPA*) or the agent's plan (D* Lite); only the cells that changed since last time
	Generator<Event> showPath() {
		std::vector<int> cells = trace();
		if (cells.empty()) {
			if (!backward_) {
				YIELD_FROM(noPath(lines_.path));
			}
			co_return;
		}
		// Each path cell's parent is the cell before it (LPA*) or after it (D* Lite: towards the goal)
		auto parentOf = [&](size_t i) {
			if (backward_) {
				return i + 1 < cells.size() ? cells[i + 1] : -2;
			}
			return i > 0 ? cells[i - 1] : -2; // -2 = any
		};
		seenStamp_++;
		for (int cell : cells) {
			seen_[static_cast<size_t>(cell)] = seenStamp_;
		}
		std::vector<int> drop;
		for (int cell : plan_) {
			if (seen_[static_cast<size_t>(cell)] != seenStamp_ && t_.markOf(cell) == NodeMark::Path &&
			    t_.groupOf(cell) < 0) {
				drop.push_back(cell);
			}
		}
		std::vector<size_t> fix;
		for (size_t i = 0; i < cells.size(); i++) {
			int parent = parentOf(i);
			if (t_.markOf(cells[i]) != NodeMark::Path || (parent != -2 && t_.parentOf(cells[i]) != parent)) {
				fix.push_back(i);
			}
		}
		bool again = !plan_.empty();
		plan_ = cells;
		if (drop.empty() && fix.empty()) {
			co_return;
		}
		t_.beginStep();
		if (!backward_) {
			t_.setPath(cells);
		}
		std::string steps = plural(static_cast<int>(cells.size()) - 1, backward_ ? "move" : "step",
		                           backward_ ? "moves" : "steps");
		std::string cost = formatCost(p_, g(target_));
		if (backward_) {
			co_yield t_.message(
			    std::format("{}: {} to the goal, cost {}", again ? "New plan" : "Plan", steps, cost),
			    lines_.path);
		} else {
			co_yield t_.message(
			    std::format("{}: {}, cost {}", again ? "Path repaired" : "Path found", steps, cost),
			    lines_.path);
		}
		for (int cell : drop) {
			co_yield t_.mark(cell, restMark(cell), lines_.path);
		}
		for (size_t i : fix) {
			int cell = cells[i];
			int parent = parentOf(i);
			if (parent != -2 && t_.parentOf(cell) != parent) {
				co_yield t_.reach(cell, parent, g(cell), lines_.path, NodeMark::Path);
			} else {
				co_yield t_.mark(cell, NodeMark::Path, lines_.path);
			}
		}
	}

	Generator<Event> noPath(int line) {
		t_.beginStep();
		t_.setPath({});
		co_yield t_.message("No path: the goal cannot be reached", line);
		for (int cell : plan_) {
			if (t_.markOf(cell) == NodeMark::Path && t_.groupOf(cell) < 0) {
				co_yield t_.mark(cell, restMark(cell), line);
			}
		}
		plan_.clear();
	}

	GraphTracer& t_;
	const SearchProblem& p_;
	bool backward_;
	Lines lines_;
	int n_;
	int source_; // where the search starts: the start (LPA*) or the goal (D* Lite)
	int target_; // what it searches for: the goal, or the agent's cell
	int last_;   // D* Lite: the agent's cell at the last cost change
	long long km_ = 0;
	std::priority_queue<Entry, std::vector<Entry>, std::greater<>> open_;
	long long order_ = 0;
	std::vector<int> via_;          // the neighbour rhs came from
	std::vector<long long> queued_; // the stamp of the node's live queue entry, -1 = not queued
	std::vector<int> seen_;
	int seenStamp_ = 0;
	std::vector<int> plan_; // the cells marked as the path
	std::size_t next_ = 0;  // the next change to apply
	bool changed_ = false;  // a change was applied (D* Lite replans after a move)
};

// Counts the events, so the run knows which changes are due
Generator<Event> counted(Incremental& run, Generator<Event> events) {
	for (const Event& event : events) {
		run.emitted++;
		co_yield event;
	}
}

Generator<Event> lpaStar(GraphTracer& t, const SearchProblem& p) {
	Incremental run(t, p, false);
	YIELD_FROM(counted(run, run.lpaStar()));
}

Generator<Event> dStarLite(GraphTracer& t, const SearchProblem& p) {
	Incremental run(t, p, true);
	YIELD_FROM(counted(run, run.dStarLite()));
}

} // namespace

std::vector<PathAlgorithm> incrementalSearches() {
	return {
	    {
	        .id = "lpastar",
	        .name = "LPA*",
	        .family = "Incremental (dynamic)",
	        .description =
	            "Lifelong Planning A*: A* that can repair its path. Each cell has g (its distance) and rhs "
	            "(the best neighbour's g plus the move); cells where they differ are inconsistent and "
	            "queued. Paint walls or weights while it runs: only the cells next to the change get a new "
	            "rhs, and the search fixes what spreads from there instead of starting over.",
	        .pseudocode = {"g = rhs = inf; rhs[start] = 0; open = [start]",
	                       "while top key < key(goal) or rhs[goal] != g[goal]:",
	                       "  u = pop lowest key [min(g, rhs) + h; min(g, rhs)]",
	                       "  if g[u] > rhs[u]: g[u] = rhs[u]   (settle)",
	                       "  else: g[u] = inf; update(u)   (raise)",
	                       "  for each successor v of u: update(v)",
	                       "follow the cheapest predecessors back from the goal",
	                       "costs change: update the changed cells and their neighbours; go to 2",
	                       "update(v): rhs[v] = min over predecessors u of g[u] + c(u, v)",
	                       "  if g[v] != rhs[v]: (re)queue v with its key, else take it out"},
	        .time = "O(E log V) per search",
	        .space = "O(V)",
	        .optimality = Optimality::Cost,
	        .usesHeuristic = true,
	        .dynamic = true,
	        .stepUnit = "expansion",
	        .run = lpaStar,
	    },
	    {
	        .id = "dstar_lite",
	        .name = "D* Lite",
	        .family = "Incremental (dynamic)",
	        .description =
	            "An agent walks from the start to the goal while the map changes, the way a robot "
	            "discovers obstacles. LPA* searching backwards from the goal, so after a change the agent "
	            "replans from where it stands and reuses the rest; km keeps the old queue keys valid as "
	            "it moves. Paint a wall in its way while it walks.",
	        .pseudocode = {"g = rhs = inf; rhs[goal] = 0; open = [goal]; km = 0",
	                       "compute: while top key < key(start) or rhs[start] != g[start]:",
	                       "  u = pop lowest key [min(g, rhs) + h(start, u) + km; min(g, rhs)]",
	                       "  if its key grew (km changed): queue u again",
	                       "  else if g[u] > rhs[u]: g[u] = rhs[u]   (settle)",
	                       "  else: g[u] = inf; update(u)   (raise)",
	                       "  for each predecessor v of u: update(v)",
	                       "while start != goal: follow the cheapest successors (the plan)",
	                       "  start = argmin over successors s of c(start, s) + g[s]; move",
	                       "  costs changed: km += h(last, start); last = start; update; compute",
	                       "update(u): if u != goal: rhs[u] = min over successors s of c(u, s) + g[s]",
	                       "  if g[u] != rhs[u]: (re)queue u with its key, else take it out"},
	        .time = "O(E log V) per search",
	        .space = "O(V)",
	        .optimality = Optimality::Cost,
	        .usesHeuristic = true,
	        .dynamic = true,
	        .walks = true,
	        .stepUnit = "expansion",
	        .run = dStarLite,
	    },
	};
}

} // namespace paths
