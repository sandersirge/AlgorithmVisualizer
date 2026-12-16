// Maze solvers: dead-end filling and the wall followers
#include "common.hpp"

#include "core/grid.hpp"

#include <algorithm>
#include <deque>
#include <format>
#include <string>
#include <vector>

namespace paths {
namespace {

// Dead-end filling: a dead end (an open cell other than the start and goal with at most one open
// neighbour) cannot lie on a path between them, so it is filled, which may turn its neighbour into a
// dead end. Rounds fill all current dead ends at once until none are left. What stays open contains
// every simple path from the start to the goal: the solution corridor in a perfect maze, plus the
// loops of an imperfect one. A breadth-first search over it gives the path with the fewest steps.
Generator<Event> deadEndFilling(GraphTracer& t, const SearchProblem& p) {
	int n = p.space.nodeCount();
	std::vector<bool> filled(static_cast<size_t>(n), false);
	std::vector<Arc> arcs;
	auto isDeadEnd = [&](int cell) {
		if (cell == p.start || cell == p.goal || filled[static_cast<size_t>(cell)]) {
			return false;
		}
		if (p.grid != nullptr && p.grid->isWall(cell)) {
			return false;
		}
		p.space.neighbors(cell, arcs);
		int open = 0;
		for (const Arc& arc : arcs) {
			open += filled[static_cast<size_t>(arc.to)] ? 0 : 1;
		}
		return open <= 1;
	};
	// Round 1 looks at every cell, later rounds at the neighbours of the cells just filled
	std::vector<int> candidates;
	candidates.reserve(static_cast<size_t>(n));
	for (int cell = 0; cell < n; cell++) {
		candidates.push_back(cell);
	}
	std::vector<int> queuedIn(static_cast<size_t>(n), 0); // the round a cell was last queued for
	int total = 0;
	for (int round = 1;; round++) {
		std::vector<int> deadEnds;
		for (int cell : candidates) {
			if (isDeadEnd(cell)) {
				deadEnds.push_back(cell);
			}
		}
		t.beginStep();
		co_yield t.message(deadEnds.empty()
		                       ? std::format("Round {}: no dead ends left", round)
		                       : std::format("Round {}: fill {} dead ends", round, deadEnds.size()),
		                   1);
		if (deadEnds.empty()) {
			break;
		}
		candidates.clear();
		for (int cell : deadEnds) {
			filled[static_cast<size_t>(cell)] = true;
			total++;
			co_yield t.mark(cell, NodeMark::Visited, 2);
		}
		for (int cell : deadEnds) {
			p.space.neighbors(cell, arcs);
			for (const Arc& arc : arcs) {
				if (!filled[static_cast<size_t>(arc.to)] && queuedIn[static_cast<size_t>(arc.to)] != round) {
					queuedIn[static_cast<size_t>(arc.to)] = round;
					candidates.push_back(arc.to);
				}
			}
		}
	}
	co_yield t.message(std::format("{} cells filled: what is left holds every path", total), 3);
	// The fewest steps over the cells left open
	std::vector<int> parent(static_cast<size_t>(n), -2);
	std::deque<int> queue{p.start};
	parent[static_cast<size_t>(p.start)] = -1;
	while (!queue.empty() && parent[static_cast<size_t>(p.goal)] == -2) {
		int u = queue.front();
		queue.pop_front();
		p.space.neighbors(u, arcs);
		for (const Arc& arc : arcs) {
			if (!filled[static_cast<size_t>(arc.to)] && parent[static_cast<size_t>(arc.to)] == -2) {
				parent[static_cast<size_t>(arc.to)] = u;
				queue.push_back(arc.to);
			}
		}
	}
	if (parent[static_cast<size_t>(p.goal)] == -2) {
		YIELD_FROM(noPath(t, 5));
		co_return;
	}
	std::vector<int> nodes;
	for (int v = p.goal; v != -1; v = parent[static_cast<size_t>(v)]) {
		nodes.push_back(v);
	}
	std::ranges::reverse(nodes);
	YIELD_FROM(markPath(t, std::move(nodes), 4));
}

// The four directions clockwise from north, as Grid::neighbors lists the straight moves
constexpr int DX[4] = {0, 1, 0, -1};
constexpr int DY[4] = {-1, 0, 1, 0};

// Wall follower: an agent keeps one hand on the wall. Each move it turns towards that hand if it can,
// else goes straight, else turns away, else back. In a perfect maze (and whenever the start and goal
// are on the same connected wall) this reaches the goal. Otherwise it circles around an island of walls
// forever: it stops when it stands in the same cell facing the same way a second time. The path is
// the walk with its detours (loops) erased. Moves are straight only; group 1 is the agent, group 0
// the cells it walked.
Generator<Event> wallFollower(GraphTracer& t, const SearchProblem& p, bool left) {
	if (p.grid == nullptr) {
		co_yield t.message("The wall follower works on grids only", -1);
		YIELD_FROM(noPath(t, 6));
		co_return;
	}
	const Grid& grid = *p.grid;
	int n = grid.nodeCount();
	std::vector<bool> seen(static_cast<size_t>(n) * 4, false); // (cell, direction) states
	std::vector<int> walk{p.start};                            // loop-erased
	std::vector<int> indexInWalk(static_cast<size_t>(n), -1);
	indexInWalk[static_cast<size_t>(p.start)] = 0;
	int cell = p.start;
	int facing = 0;
	int moves = 0;
	co_yield t.reach(p.start, -1, 0, 0);
	co_yield t.mark(p.start, NodeMark::Visited, 0);
	co_yield t.group(p.start, 1, 0);
	int turns[4] = {left ? 3 : 1, 0, left ? 1 : 3, 2};
	while (cell != p.goal) {
		auto state = static_cast<size_t>(cell) * 4 + static_cast<size_t>(facing);
		if (seen[state]) {
			t.beginStep();
			t.setPath({});
			co_yield t.message(std::format("Going in circles: {} moves and back in the same cell facing the "
			                               "same way. The wall it follows does not lead to the goal",
			                               moves),
			                   2);
			co_return;
		}
		seen[state] = true;
		int next = -1;
		for (int turn : turns) {
			int d = (facing + turn) % 4;
			int x = grid.xOf(cell) + DX[d];
			int y = grid.yOf(cell) + DY[d];
			if (grid.open(x, y)) {
				next = grid.index(x, y);
				facing = d;
				break;
			}
		}
		if (next == -1) {
			t.beginStep();
			t.setPath({});
			co_yield t.message("Walled in: the agent cannot move", 3);
			co_return;
		}
		t.beginStep();
		moves++;
		co_yield t.group(cell, 0, 4);
		if (t.markOf(next) == NodeMark::Unseen) {
			// A new cell: the cost of the walk so far, and visited
			co_yield t.reach(next, cell, t.distanceOf(cell) + STRAIGHT_COST * grid.weight(next), 4);
			co_yield t.mark(next, NodeMark::Visited, 4);
		}
		co_yield t.group(next, 1, 4);
		// Erase the loop when the walk comes back to a cell on it
		if (int at = indexInWalk[static_cast<size_t>(next)]; at != -1) {
			while (static_cast<int>(walk.size()) > at + 1) {
				indexInWalk[static_cast<size_t>(walk.back())] = -1;
				walk.pop_back();
			}
		} else {
			indexInWalk[static_cast<size_t>(next)] = static_cast<int>(walk.size());
			walk.push_back(next);
		}
		cell = next;
	}
	co_yield t.message(std::format("At the goal after {} moves; the path drops the detours", moves), 5);
	YIELD_FROM(markPath(t, std::move(walk), 5));
}

Generator<Event> leftHand(GraphTracer& t, const SearchProblem& p) {
	YIELD_FROM(wallFollower(t, p, true));
}

Generator<Event> rightHand(GraphTracer& t, const SearchProblem& p) {
	YIELD_FROM(wallFollower(t, p, false));
}

PathAlgorithm wallFollowerEntry(bool left) {
	return {
	    .id = left ? "wall_follower_left" : "wall_follower_right",
	    .name = left ? "Wall follower (left hand)" : "Wall follower (right hand)",
	    .family = "Maze solvers",
	    .description = left ? "Walks with the left hand on the wall: turn left if possible, else straight, "
	                          "else right, else back. Solves every perfect maze, by walking its dead ends "
	                          "too; in a maze with loops it can circle an island forever, so it stops when "
	                          "it is back in a cell facing the same way. The path drops the detours."
	                        : "Walks with the right hand on the wall: turn right if possible, else "
	                          "straight, else left, else back. Solves every perfect maze, by walking its "
	                          "dead ends too; in a maze with loops it can circle an island forever, so it "
	                          "stops when it is back in a cell facing the same way. The path drops the "
	                          "detours.",
	    .pseudocode = {"face north at the start",
	                   "while not at the goal:", "  if here facing this way before: going in circles, stop",
	                   left ? "  turn left, else straight, else right, else back (walled in: stop)"
	                        : "  turn right, else straight, else left, else back (walled in: stop)",
	                   "  step forward", "path: the walk without its loops", "no path"},
	    .time = "O(V)",
	    .space = "O(V)",
	    .optimality = Optimality::None,
	    .gridOnly = true,
	    .walks = true,
	    .stepUnit = "move",
	    .run = left ? leftHand : rightHand,
	};
}

} // namespace

std::vector<PathAlgorithm> mazeSolvers() {
	return {
	    {
	        .id = "dead_end_filling",
	        .name = "Dead-end filling",
	        .family = "Maze solvers",
	        .description =
	            "Fills the maze's dead ends (cells with one open neighbour) round by round; filling one "
	            "can make its neighbour a dead end, so whole blind corridors fill up. What stays open "
	            "holds every path: in a perfect maze exactly the solution. Looks at the maze, not at "
	            "the goal's direction, and ignores weights.",
	        .pseudocode = {"repeat:", "  dead ends = open cells (not start or goal) with <= 1 open neighbour",
	                       "  fill them (stop when there are none)", "the open cells left hold every path",
	                       "path: breadth-first search over them", "no path"},
	        .time = "O(V + E)",
	        .space = "O(V)",
	        .optimality = Optimality::Hops,
	        .gridOnly = true,
	        .ignoresWeights = true,
	        .stepUnit = "round",
	        .run = deadEndFilling,
	    },
	};
}

std::vector<PathAlgorithm> wallFollowers() {
	return {wallFollowerEntry(true), wallFollowerEntry(false)};
}

} // namespace paths
