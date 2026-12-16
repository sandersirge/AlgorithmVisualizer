// Maze generators as coroutines (see core/mazes.hpp); web/src/app/core/mazes.ts is the same line for line
#include "core/mazes.hpp"

#include "core/random.hpp"

#include <algorithm>
#include <cstddef>
#include <numeric>
#include <span>
#include <utility>
#include <vector>

// Yields the event of a cell change, if the cell changed
#define YIELD_SET(change)                                                                                    \
	if (auto change_ = (change))                                                                             \
	co_yield *change_

MazeTracer::MazeTracer(const Grid& grid) : state_(GraphState::initial(grid.nodeCount())) {
	state_.cells.resize(static_cast<size_t>(grid.nodeCount()));
	for (int cell = 0; cell < grid.nodeCount(); cell++) {
		state_.cells[static_cast<size_t>(cell)] = static_cast<std::uint8_t>(grid.weight(cell));
	}
}

Event MazeTracer::record(Event event) {
	apply(state_, event);
	event.begins = std::exchange(beginNext_, false);
	return event;
}

std::optional<Event> MazeTracer::set(Grid& grid, int cell, int weight, int line) {
	int old = grid.weight(cell);
	grid.setWeight(cell, weight);
	if (grid.weight(cell) == old) {
		return std::nullopt;
	}
	return record({.type = EventType::CellWeight,
	               .line = toLine(line),
	               .a = cell,
	               .value = grid.weight(cell),
	               .old = old});
}

Event MazeTracer::mark(int cell, NodeMark mark, int line) {
	return record({.type = EventType::Mark,
	               .line = toLine(line),
	               .a = cell,
	               .value = static_cast<long long>(mark),
	               .old = static_cast<long long>(markOf(cell))});
}

Event MazeTracer::group(int cell, int group, int line) {
	return record({.type = EventType::NodeGroup,
	               .line = toLine(line),
	               .a = cell,
	               .value = group,
	               .old = groupOf(cell)});
}

std::string_view mazeName(MazeKind kind) {
	switch (kind) {
	case MazeKind::RecursiveBacktracker:
		return "Recursive backtracker";
	case MazeKind::RandomizedPrim:
		return "Randomized Prim";
	case MazeKind::RandomizedKruskal:
		return "Randomized Kruskal";
	case MazeKind::RecursiveDivision:
		return "Recursive division";
	case MazeKind::Wilson:
		return "Wilson (loop-erased walks)";
	case MazeKind::AldousBroder:
		return "Aldous-Broder (random walk)";
	case MazeKind::GrowingTree:
		return "Growing tree";
	case MazeKind::Sidewinder:
		return "Sidewinder";
	case MazeKind::BinaryTree:
		return "Binary tree";
	case MazeKind::RandomWalls:
		return "Random walls";
	case MazeKind::RandomWeights:
		return "Random weights";
	case MazeKind::Eller:
		return "Eller (row by row)";
	}
	return "?";
}

bool mazeIsPerfect(MazeKind kind) {
	return kind != MazeKind::RandomWalls && kind != MazeKind::RandomWeights;
}

namespace {

std::vector<MazeInfo> buildInfos() {
	return {
	    {.kind = MazeKind::RecursiveBacktracker,
	     .id = "maze_backtracker",
	     .description = "A depth-first search that carves as it goes: from the room on top of the stack "
	                    "it carves into a random uncarved neighbour and pushes it; at a dead end it pops "
	                    "back to the last room with a way on. Long winding corridors, few branches.",
	     .pseudocode = {"carve the first room, push it", "while the stack is not empty:",
	                    "    room = the top of the stack", "    choices = uncarved rooms next to room",
	                    "    if choices is empty: pop room", "    else: next = a random choice",
	                    "        carve the wall between, and next", "        push next"},
	     .captions = {"Start at", "", "", "", "Dead end: back up from", "", "Carve", "Push"},
	     .time = "O(R)",
	     .space = "O(R) (the stack)",
	     .stepUnit = "move"},
	    {.kind = MazeKind::RandomizedPrim,
	     .id = "maze_prim",
	     .description = "Prim's minimum spanning tree with random weights: the maze grows from one room, "
	                    "and each step carves a random room of the frontier (the uncarved rooms next to "
	                    "the maze) into it. Many short dead ends around the start.",
	     .pseudocode = {"carve(the first room)",
	                    "while the frontier is not empty:", "    (room, from) = a random entry, taken out",
	                    "    if room is carved already: skip it", "    carve the wall between from and room",
	                    "    carve(room)", "carve(room): open it, it is in the maze",
	                    "    its uncarved neighbours join the frontier"},
	     .captions = {"", "", "", "", "Carve the passage at", "", "Carve", "Add to the frontier"},
	     .time = "O(R)",
	     .space = "O(R) (the frontier)",
	     .stepUnit = "room"},
	    {.kind = MazeKind::RandomizedKruskal,
	     .id = "maze_kruskal",
	     .description = "Kruskal's minimum spanning tree with random weights: every room starts as a set "
	                    "of its own (the colours show the sets). The walls are taken in random order, and "
	                    "a wall goes when the rooms on its sides are in different sets, which then join. "
	                    "A wall between rooms of one set stays, or it would close a loop.",
	     .pseudocode = {"every room is a set of its own", "shuffle the walls between neighbouring rooms",
	                    "for each wall:", "    if the rooms on its two sides are in different sets:",
	                    "        remove the wall", "        join the two sets",
	                    "    else keep it: removing it would close a loop"},
	     .captions = {"", "", "", "", "Remove the wall at", "Join the bigger set:", "Keep the wall at"},
	     .time = "O(R log R)",
	     .space = "O(R)",
	     .stepUnit = "wall"},
	    {.kind = MazeKind::RecursiveDivision,
	     .id = "maze_division",
	     .description = "Builds walls instead of carving: an open chamber is cut in two by a wall with one "
	                    "gap, across its longer side, and each half is divided the same way until the "
	                    "chambers are one room wide. Long straight walls, a boxy look.",
	     .pseudocode = {"open the inside, walls around it", "one chamber: the whole inside",
	                    "while there is a chamber:", "    take a chamber; one room: done with it",
	                    "    cut it across the longer way (square: a coin flip)",
	                    "    build a wall along the cut", "    leave a random gap in it",
	                    "    the two halves are chambers"},
	     .captions = {"", "", "", "", "", "Wall at", "", ""},
	     .time = "O(n log n)",
	     .space = "O(R) (the chambers)",
	     .stepUnit = "wall"},
	    {.kind = MazeKind::Wilson,
	     .id = "maze_wilson",
	     .description = "Random walks with their loops erased: from a room outside the maze a walk wanders "
	                    "until it hits the maze, a loop in the walk is erased as soon as it closes, and the "
	                    "loop-free walk is carved in. Every possible maze is equally likely (a uniform "
	                    "spanning tree); slow at first, fast at the end.",
	     .pseudocode = {"a random room is the maze", "for each room not in the maze: walk from it",
	                    "    step to a random neighbour until the walk hits the maze",
	                    "    a walk that crosses itself erases the loop", "    carve the walk into the maze"},
	     .captions = {"First room in the maze:", "Start a walk at", "Walk to", "Erase the loop at", "Carve"},
	     .time = "O(R log R) expected",
	     .space = "O(R)",
	     .stepUnit = "walk"},
	    {.kind = MazeKind::AldousBroder,
	     .id = "maze_aldous_broder",
	     .description = "One random walk over the rooms: entering a room for the first time carves the "
	                    "wall it came through. A uniform spanning tree like Wilson's, but the walk takes "
	                    "long to find the last few rooms.",
	     .pseudocode = {"start the walk in the first room",
	                    "while some room is not in the maze:", "    step to a random neighbour room",
	                    "    if it is new: carve the wall between, and it"},
	     .captions = {"Start at", "", "Walk to", "Carve"},
	     .time = "O(R log² R) expected",
	     .space = "O(R)",
	     .stepUnit = "move"},
	    {.kind = MazeKind::GrowingTree,
	     .id = "maze_growing_tree",
	     .description = "A list of active rooms: half of the time it grows from the newest one (long "
	                    "corridors, like the backtracker), otherwise from a random one (short branches, "
	                    "like Prim). A room with no uncarved neighbour leaves the list.",
	     .pseudocode = {"carve the first room, it is active", "while some room is active:",
	                    "    room = the newest active room, or (a coin flip) a random one",
	                    "    choices = uncarved rooms next to room", "    if choices is empty: room retires",
	                    "    else: carve the wall to a random choice, and it",
	                    "        the choice is active"},
	     .captions = {"Start at", "", "", "", "No way on: retire", "Carve", "Activate"},
	     .time = "O(R) to O(R²)",
	     .space = "O(R)",
	     .stepUnit = "move"},
	    {.kind = MazeKind::Sidewinder,
	     .id = "maze_sidewinder",
	     .description = "Row by row: the top row is one corridor. In the other rows a run of rooms grows "
	                    "eastwards until a coin flip (or the edge) ends it; then one random room of the run "
	                    "opens to the north. Only one row is needed at a time.",
	     .pseudocode = {"the top row is one corridor",
	                    "for each row below it:", "    for each room: carve it, it joins the run",
	                    "        if at the east edge or a coin flip says so:",
	                    "            carve north from a random room of the run", "            the run ends",
	                    "        else carve east"},
	     .captions = {"Corridor:", "", "Carve", "", "Carve north at", "Run ends:", "Carve east at"},
	     .time = "O(R)",
	     .space = "O(1) besides the grid",
	     .stepUnit = "row"},
	    {.kind = MazeKind::BinaryTree,
	     .id = "maze_binary_tree",
	     .description = "Every room opens to the north or the west, by a coin flip (rooms on the top row or "
	                    "left column have only one choice). The simplest maze, with a visible bias: "
	                    "corridors along the top and left edges, and every way leads up-left.",
	     .pseudocode = {"for each room, row by row:", "    carve it",
	                    "    carve north or west (a coin flip; one choice at an edge)"},
	     .captions = {"", "Carve", "Carve the passage at"},
	     .time = "O(R)",
	     .space = "O(1) besides the grid",
	     .stepUnit = "room"},
	    {.kind = MazeKind::RandomWalls,
	     .id = "maze_random_walls",
	     .description =
	         "Not a maze: each cell becomes a wall with probability 0.3. There can be loops, "
	         "open areas and cells that cannot be reached; the start and goal stay where they are.",
	     .pseudocode = {"clear the walls", "for each cell:", "    with probability 0.3 it becomes a wall"},
	     .captions = {"", "", "Wall at"},
	     .time = "O(n)",
	     .space = "O(1) besides the grid",
	     .stepUnit = "row"},
	    {.kind = MazeKind::RandomWeights,
	     .id = "maze_random_weights",
	     .description = "Terrain instead of walls: round hills of heavier cells (weights up to 9, lighter "
	                    "towards the edge of each hill), so the cheapest path goes around them.",
	     .pseudocode = {"clear the walls and weights", "repeat for 6 + cells / 60 hills:",
	                    "    pick a centre, a radius 2..5 and a peak weight 3..9",
	                    "    for each cell within the radius:",
	                    "        raise it to the hill's weight there (lighter at the edge)"},
	     .captions = {"", "", "", "", "Raise the weight of"},
	     .time = "O(hills · r²)",
	     .space = "O(1) besides the grid",
	     .stepUnit = "hill"},
	    {.kind = MazeKind::Eller,
	     .id = "maze_eller",
	     .description = "Row by row, remembering only the sets of the current row (the colours): "
	                    "neighbours in different sets are joined at random, then every set carves down at "
	                    "least once, so nothing gets cut off. The last row joins all sets that are left. "
	                    "A perfect maze of any height with memory for one row.",
	     .pseudocode = {"for each row of rooms, top to bottom:", "    carve the row's rooms",
	                    "    a room not joined from above gets a new set",
	                    "    for each two neighbours in different sets:",
	                    "        join them (a coin flip; always in the last row)",
	                    "        carve the wall between them", "    if this is not the last row:",
	                    "        each set carves down from a random room, and maybe more",
	                    "        the room below joins the set", "    the row is done: forget its sets"},
	     .captions = {"", "Carve", "New set for", "", "Join the set:", "Carve the wall at", "",
	                  "Carve down at", "Joins the set from above:", "Row done:"},
	     .time = "O(R)",
	     .space = "O(row) besides the grid",
	     .stepUnit = "row"},
	};
}

// Perfect mazes use the cells with odd coordinates as rooms; the cells between them are walls or
// passages. lastX/lastY are the largest odd coordinates that fit.
struct Bounds {
	int lastX;
	int lastY;
};

// Nothing when the grid is too small for a maze
std::optional<Bounds> mazeBounds(const Grid& grid) {
	int lastX = (grid.width() - 2) | 1;
	int lastY = (grid.height() - 2) | 1;
	if (lastX > grid.width() - 2) {
		lastX -= 2;
	}
	if (lastY > grid.height() - 2) {
		lastY -= 2;
	}
	if (lastX < 1 || lastY < 1 || (lastX == 1 && lastY == 1)) {
		return std::nullopt;
	}
	return Bounds{lastX, lastY};
}

struct MazeFrame {
	MazeTracer& t;
	Grid& grid;
	int lastX;
	int lastY;

	int cell(int x, int y) const { return grid.index(x, y); }
	std::optional<Event> set(int x, int y, int weight, int line) {
		return t.set(grid, grid.index(x, y), weight, line);
	}
	bool isRoom(int x, int y) const { return x >= 1 && y >= 1 && x <= lastX && y <= lastY; }
};

constexpr int ROOM_STEPS[4][2] = {{2, 0}, {-2, 0}, {0, 2}, {0, -2}};

// The rooms next to (x, y), two cells away
std::vector<std::pair<int, int>> roomNeighbours(const MazeFrame& m, int x, int y) {
	std::vector<std::pair<int, int>> out;
	for (const auto& s : ROOM_STEPS) {
		if (m.isRoom(x + s[0], y + s[1])) {
			out.emplace_back(x + s[0], y + s[1]);
		}
	}
	return out;
}

std::pair<int, int> randomOf(const std::vector<std::pair<int, int>>& items, Rng& rng) {
	return items[static_cast<size_t>(rng.uniform(0, static_cast<int>(items.size()) - 1))];
}

Generator<Event> backtracker(MazeFrame& m, Rng& rng) {
	std::vector<std::pair<int, int>> stack{{1, 1}};
	m.t.beginStep();
	YIELD_SET(m.set(1, 1, 1, 0));
	co_yield m.t.mark(m.cell(1, 1), NodeMark::Frontier, 0);
	std::vector<bool> carved(static_cast<size_t>(m.grid.nodeCount()), false);
	carved[static_cast<size_t>(m.cell(1, 1))] = true;
	while (!stack.empty()) {
		auto [x, y] = stack.back();
		std::vector<std::pair<int, int>> options;
		for (const auto& s : ROOM_STEPS) {
			int nx = x + s[0];
			int ny = y + s[1];
			if (m.isRoom(nx, ny) && !carved[static_cast<size_t>(m.cell(nx, ny))]) {
				options.emplace_back(nx, ny);
			}
		}
		m.t.beginStep();
		if (options.empty()) {
			stack.pop_back();
			co_yield m.t.mark(m.cell(x, y), NodeMark::Visited, 4);
			continue;
		}
		auto [nx, ny] = randomOf(options, rng);
		YIELD_SET(m.set((x + nx) / 2, (y + ny) / 2, 1, 6));
		YIELD_SET(m.set(nx, ny, 1, 6));
		carved[static_cast<size_t>(m.cell(nx, ny))] = true;
		stack.emplace_back(nx, ny);
		co_yield m.t.mark(m.cell(nx, ny), NodeMark::Frontier, 7);
	}
}

// (room, the carved room it would connect to)
using Frontier = std::vector<std::pair<std::pair<int, int>, std::pair<int, int>>>;

// Prim's carve(): opens the room and adds its uncarved neighbours to the frontier
Generator<Event> primCarve(MazeFrame& m, std::vector<bool>& carved, Frontier& frontier, int x, int y) {
	YIELD_SET(m.set(x, y, 1, 6));
	co_yield m.t.mark(m.cell(x, y), NodeMark::Visited, 6);
	carved[static_cast<size_t>(m.cell(x, y))] = true;
	for (const auto& s : ROOM_STEPS) {
		int nx = x + s[0];
		int ny = y + s[1];
		if (m.isRoom(nx, ny) && !carved[static_cast<size_t>(m.cell(nx, ny))]) {
			frontier.push_back({{nx, ny}, {x, y}});
			if (m.t.markOf(m.cell(nx, ny)) != NodeMark::Frontier) {
				co_yield m.t.mark(m.cell(nx, ny), NodeMark::Frontier, 7);
			}
		}
	}
}

Generator<Event> prim(MazeFrame& m, Rng& rng) {
	std::vector<bool> carved(static_cast<size_t>(m.grid.nodeCount()), false);
	Frontier frontier;
	m.t.beginStep();
	YIELD_FROM(primCarve(m, carved, frontier, 1, 1));
	while (!frontier.empty()) {
		auto pick = static_cast<size_t>(rng.uniform(0, static_cast<int>(frontier.size()) - 1));
		auto [room, from] = frontier[pick];
		frontier[pick] = frontier.back();
		frontier.pop_back();
		if (carved[static_cast<size_t>(m.cell(room.first, room.second))]) {
			continue;
		}
		m.t.beginStep();
		YIELD_SET(m.set((room.first + from.first) / 2, (room.second + from.second) / 2, 1, 4));
		YIELD_FROM(primCarve(m, carved, frontier, room.first, room.second));
	}
}

// The rooms are open already (prepareMaze); the walls between them go in random order
Generator<Event> kruskal(MazeFrame& m, Rng& rng) {
	std::vector<int> parent(static_cast<size_t>(m.grid.nodeCount()));
	std::iota(parent.begin(), parent.end(), 0);
	auto find = [&](int c) {
		while (parent[static_cast<size_t>(c)] != c) {
			parent[static_cast<size_t>(c)] = parent[static_cast<size_t>(parent[static_cast<size_t>(c)])];
			c = parent[static_cast<size_t>(c)];
		}
		return c;
	};
	// Walls between neighbouring rooms: (wall x, wall y)
	std::vector<std::pair<int, int>> walls;
	for (int y = 1; y <= m.lastY; y += 2) {
		for (int x = 1; x <= m.lastX; x += 2) {
			if (x + 2 <= m.lastX) {
				walls.emplace_back(x + 1, y);
			}
			if (y + 2 <= m.lastY) {
				walls.emplace_back(x, y + 1);
			}
		}
	}
	rng.shuffle(std::span(walls));
	// The sets as drawn: members by set (a set is named after its first room), and each cell's set.
	// Joining recolours the smaller set.
	std::vector<std::vector<int>> members(static_cast<size_t>(m.grid.nodeCount()));
	std::vector<int> setOf(static_cast<size_t>(m.grid.nodeCount()), -1);
	for (int y = 1; y <= m.lastY; y += 2) {
		for (int x = 1; x <= m.lastX; x += 2) {
			members[static_cast<size_t>(m.cell(x, y))] = {m.cell(x, y)};
			setOf[static_cast<size_t>(m.cell(x, y))] = m.cell(x, y);
		}
	}
	for (auto [wx, wy] : walls) {
		// The wall separates two rooms either horizontally (odd y) or vertically (odd x)
		int a = wx % 2 == 0 ? m.cell(wx - 1, wy) : m.cell(wx, wy - 1);
		int b = wx % 2 == 0 ? m.cell(wx + 1, wy) : m.cell(wx, wy + 1);
		int ra = find(a);
		int rb = find(b);
		m.t.beginStep();
		if (ra == rb) {
			co_yield m.t.mark(m.cell(wx, wy), NodeMark::Scanned, 6);
			continue;
		}
		parent[static_cast<size_t>(ra)] = rb;
		YIELD_SET(m.set(wx, wy, 1, 4));
		int big = setOf[static_cast<size_t>(a)];
		int small = setOf[static_cast<size_t>(b)];
		if (members[static_cast<size_t>(small)].size() > members[static_cast<size_t>(big)].size()) {
			std::swap(big, small);
		}
		auto& into = members[static_cast<size_t>(big)];
		if (into.size() == 1) {
			co_yield m.t.group(into[0], big, 5); // a single room gets its colour now
		}
		std::vector<int> moved = std::exchange(members[static_cast<size_t>(small)], {});
		moved.push_back(m.cell(wx, wy)); // the passage belongs to the joined set too
		for (int cell : moved) {
			setOf[static_cast<size_t>(cell)] = big;
			into.push_back(cell);
			co_yield m.t.group(cell, big, 5);
		}
	}
}

// The inside is open already (prepareMaze); walls go up
Generator<Event> division(MazeFrame& m, Rng& rng) {
	// Chambers given by their first and last room coordinates (all odd)
	struct Chamber {
		int x0, y0, x1, y1;
	};
	std::vector<Chamber> chambers{{1, 1, m.lastX, m.lastY}};
	while (!chambers.empty()) {
		Chamber c = chambers.back();
		chambers.pop_back();
		int roomsWide = (c.x1 - c.x0) / 2 + 1;
		int roomsHigh = (c.y1 - c.y0) / 2 + 1;
		if (roomsWide < 2 && roomsHigh < 2) {
			continue;
		}
		m.t.beginStep();
		bool horizontal = roomsHigh > roomsWide || (roomsHigh == roomsWide && rng.chance(0.5));
		if (horizontal) {
			int wallY = c.y0 + 1 + 2 * rng.uniform(0, roomsHigh - 2);
			int gapX = c.x0 + 2 * rng.uniform(0, roomsWide - 1);
			for (int x = c.x0; x <= c.x1; x++) {
				YIELD_SET(m.set(x, wallY, x == gapX ? 1 : Grid::WALL, x == gapX ? 6 : 5));
			}
			chambers.push_back({c.x0, c.y0, c.x1, wallY - 1});
			chambers.push_back({c.x0, wallY + 1, c.x1, c.y1});
		} else {
			int wallX = c.x0 + 1 + 2 * rng.uniform(0, roomsWide - 2);
			int gapY = c.y0 + 2 * rng.uniform(0, roomsHigh - 1);
			for (int y = c.y0; y <= c.y1; y++) {
				YIELD_SET(m.set(wallX, y, y == gapY ? 1 : Grid::WALL, y == gapY ? 6 : 5));
			}
			chambers.push_back({c.x0, c.y0, wallX - 1, c.y1});
			chambers.push_back({wallX + 1, c.y0, c.x1, c.y1});
		}
	}
	// Even/even corners inside are walls already; the corners on the outer frame too
}

// Opens the wall between rooms (ax, ay) and (bx, by), then room (bx, by)
Generator<Event> connect(MazeFrame& m, int ax, int ay, int bx, int by, int line) {
	YIELD_SET(m.set((ax + bx) / 2, (ay + by) / 2, 1, line));
	YIELD_SET(m.set(bx, by, 1, line));
}

// Wilson: from each room outside the maze, a random walk until it hits the maze; the walk with its
// loops erased is added. Every spanning tree is equally likely (a uniform spanning tree).
Generator<Event> wilson(MazeFrame& m, Rng& rng) {
	std::vector<bool> inMaze(static_cast<size_t>(m.grid.nodeCount()), false);
	std::vector<int> next(static_cast<size_t>(m.grid.nodeCount()), -1); // the walk's last exit
	std::vector<std::pair<int, int>> rooms;
	for (int y = 1; y <= m.lastY; y += 2) {
		for (int x = 1; x <= m.lastX; x += 2) {
			rooms.emplace_back(x, y);
		}
	}
	auto [fx, fy] = randomOf(rooms, rng);
	m.t.beginStep();
	YIELD_SET(m.set(fx, fy, 1, 0));
	co_yield m.t.mark(m.cell(fx, fy), NodeMark::Visited, 0);
	inMaze[static_cast<size_t>(m.cell(fx, fy))] = true;
	for (auto [sx, sy] : rooms) {
		if (inMaze[static_cast<size_t>(m.cell(sx, sy))]) {
			continue;
		}
		// Walk; remembering only the last exit from each room erases the loops. The walk as drawn
		// (Frontier marks) drops a loop as soon as it closes, which leaves the same loop-erased walk.
		m.t.beginStep();
		std::vector<int> walk{m.cell(sx, sy)};
		co_yield m.t.mark(m.cell(sx, sy), NodeMark::Frontier, 1);
		int x = sx;
		int y = sy;
		while (!inMaze[static_cast<size_t>(m.cell(x, y))]) {
			auto [nx, ny] = randomOf(roomNeighbours(m, x, y), rng);
			next[static_cast<size_t>(m.cell(x, y))] = m.cell(nx, ny);
			x = nx;
			y = ny;
			int cell = m.cell(x, y);
			if (inMaze[static_cast<size_t>(cell)]) {
				break;
			}
			auto loop = std::ranges::find(walk, cell);
			if (loop == walk.end()) {
				walk.push_back(cell);
				co_yield m.t.mark(cell, NodeMark::Frontier, 2);
				continue;
			}
			while (walk.back() != cell) {
				co_yield m.t.mark(walk.back(), NodeMark::Unseen, 3);
				walk.pop_back();
			}
		}
		// Carve the loop-erased path
		x = sx;
		y = sy;
		YIELD_SET(m.set(x, y, 1, 4));
		while (!inMaze[static_cast<size_t>(m.cell(x, y))]) {
			inMaze[static_cast<size_t>(m.cell(x, y))] = true;
			co_yield m.t.mark(m.cell(x, y), NodeMark::Visited, 4);
			int to = next[static_cast<size_t>(m.cell(x, y))];
			YIELD_FROM(connect(m, x, y, m.grid.xOf(to), m.grid.yOf(to), 4));
			x = m.grid.xOf(to);
			y = m.grid.yOf(to);
		}
	}
}

// Aldous-Broder: one random walk over the rooms; entering a room for the first time opens the wall
// it came through. Also a uniform spanning tree, but slow to finish the last rooms.
Generator<Event> aldousBroder(MazeFrame& m, Rng& rng) {
	int roomsLeft = ((m.lastX + 1) / 2) * ((m.lastY + 1) / 2) - 1;
	std::vector<bool> visited(static_cast<size_t>(m.grid.nodeCount()), false);
	int x = 1;
	int y = 1;
	m.t.beginStep();
	YIELD_SET(m.set(x, y, 1, 0));
	co_yield m.t.mark(m.cell(x, y), NodeMark::Visited, 0);
	visited[static_cast<size_t>(m.cell(x, y))] = true;
	while (roomsLeft > 0) {
		auto [nx, ny] = randomOf(roomNeighbours(m, x, y), rng);
		// The walker is where the last event is (the current step's cell)
		m.t.beginStep();
		co_yield m.t.mark(m.cell(nx, ny), NodeMark::Visited, 2);
		if (!visited[static_cast<size_t>(m.cell(nx, ny))]) {
			visited[static_cast<size_t>(m.cell(nx, ny))] = true;
			YIELD_FROM(connect(m, x, y, nx, ny, 3));
			roomsLeft--;
		}
		x = nx;
		y = ny;
	}
}

// Growing tree: grows from a list of active rooms, taking the newest one half of the time (long
// corridors, like the backtracker) and a random one otherwise (short branches, like Prim)
Generator<Event> growingTree(MazeFrame& m, Rng& rng) {
	std::vector<bool> carved(static_cast<size_t>(m.grid.nodeCount()), false);
	std::vector<std::pair<int, int>> active{{1, 1}};
	m.t.beginStep();
	YIELD_SET(m.set(1, 1, 1, 0));
	co_yield m.t.mark(m.cell(1, 1), NodeMark::Frontier, 0);
	carved[static_cast<size_t>(m.cell(1, 1))] = true;
	while (!active.empty()) {
		bool newest = rng.chance(0.5);
		size_t pick = newest ? active.size() - 1
		                     : static_cast<size_t>(rng.uniform(0, static_cast<int>(active.size()) - 1));
		auto [x, y] = active[pick];
		std::vector<std::pair<int, int>> options;
		for (auto room : roomNeighbours(m, x, y)) {
			if (!carved[static_cast<size_t>(m.cell(room.first, room.second))]) {
				options.push_back(room);
			}
		}
		m.t.beginStep();
		if (options.empty()) {
			active.erase(active.begin() + static_cast<std::ptrdiff_t>(pick));
			co_yield m.t.mark(m.cell(x, y), NodeMark::Visited, 4);
			continue;
		}
		auto [nx, ny] = randomOf(options, rng);
		YIELD_FROM(connect(m, x, y, nx, ny, 5));
		carved[static_cast<size_t>(m.cell(nx, ny))] = true;
		active.emplace_back(nx, ny);
		co_yield m.t.mark(m.cell(nx, ny), NodeMark::Frontier, 6);
	}
}

// Sidewinder: row by row; the top row is one corridor. Elsewhere runs of rooms are joined eastwards,
// and each run ends with a passage north from one random room of it.
Generator<Event> sidewinder(MazeFrame& m, Rng& rng) {
	m.t.beginStep();
	for (int x = 1; x <= m.lastX; x += 2) {
		YIELD_SET(m.set(x, 1, 1, 0));
		if (x > 1) {
			YIELD_SET(m.set(x - 1, 1, 1, 0));
		}
		co_yield m.t.mark(m.cell(x, 1), NodeMark::Visited, 0);
	}
	for (int y = 3; y <= m.lastY; y += 2) {
		m.t.beginStep();
		int runStart = 1;
		for (int x = 1; x <= m.lastX; x += 2) {
			YIELD_SET(m.set(x, y, 1, 2));
			co_yield m.t.mark(m.cell(x, y), NodeMark::Frontier, 2);
			bool closeRun = x == m.lastX || rng.chance(0.5);
			if (closeRun) {
				int count = (x - runStart) / 2 + 1;
				int north = runStart + 2 * rng.uniform(0, count - 1);
				YIELD_SET(m.set(north, y - 1, 1, 4));
				for (int r = runStart; r <= x; r += 2) {
					co_yield m.t.mark(m.cell(r, y), NodeMark::Visited, 5);
				}
				runStart = x + 2;
			} else {
				YIELD_SET(m.set(x + 1, y, 1, 6));
			}
		}
	}
}

// Binary tree: every room opens to the north or the west (whichever exist, at random). Simple and
// fast, but with a visible bias: long corridors along the top and left edges.
Generator<Event> binaryTree(MazeFrame& m, Rng& rng) {
	for (int y = 1; y <= m.lastY; y += 2) {
		for (int x = 1; x <= m.lastX; x += 2) {
			m.t.beginStep();
			YIELD_SET(m.set(x, y, 1, 1));
			bool north = y > 1;
			bool west = x > 1;
			if (north && (!west || rng.chance(0.5))) {
				YIELD_SET(m.set(x, y - 1, 1, 2));
			} else if (west) {
				YIELD_SET(m.set(x - 1, y, 1, 2));
			}
		}
	}
}

// Eller: one row at a time, keeping only that row's sets. Neighbours in different sets join at
// random; every set carves down at least once, so no set is cut off; the last row joins all sets.
Generator<Event> eller(MazeFrame& m, Rng& rng) {
	int columns = (m.lastX + 1) / 2;
	std::vector<int> setOf(static_cast<size_t>(columns), -1); // by column, -1 = not joined from above
	int nextSet = 0;
	auto roomX = [](int column) { return 1 + 2 * column; };
	for (int y = 1; y <= m.lastY; y += 2) {
		bool last = y == m.lastY;
		m.t.beginStep();
		for (int i = 0; i < columns; i++) {
			YIELD_SET(m.set(roomX(i), y, 1, 1));
			if (setOf[static_cast<size_t>(i)] < 0) {
				setOf[static_cast<size_t>(i)] = nextSet++;
				co_yield m.t.group(m.cell(roomX(i), y), setOf[static_cast<size_t>(i)], 2);
			}
		}
		for (int i = 0; i + 1 < columns; i++) {
			int keep = setOf[static_cast<size_t>(i)];
			int gone = setOf[static_cast<size_t>(i) + 1];
			if (keep == gone || !(last || rng.chance(0.5))) {
				continue;
			}
			for (int j = 0; j < columns; j++) {
				if (setOf[static_cast<size_t>(j)] == gone) {
					setOf[static_cast<size_t>(j)] = keep;
					co_yield m.t.group(m.cell(roomX(j), y), keep, 4);
				}
			}
			YIELD_SET(m.set(roomX(i) + 1, y, 1, 5));
		}
		if (last) {
			break;
		}
		// Each set, in the order it first appears in the row: one random room carves down, the others
		// each by a coin flip
		std::vector<int> below(static_cast<size_t>(columns), -1);
		std::vector<bool> done(static_cast<size_t>(columns), false);
		for (int i = 0; i < columns; i++) {
			if (done[static_cast<size_t>(i)]) {
				continue;
			}
			int set = setOf[static_cast<size_t>(i)];
			std::vector<int> members;
			for (int j = i; j < columns; j++) {
				if (setOf[static_cast<size_t>(j)] == set) {
					members.push_back(j);
					done[static_cast<size_t>(j)] = true;
				}
			}
			int forced = members[static_cast<size_t>(rng.uniform(0, static_cast<int>(members.size()) - 1))];
			for (int j : members) {
				if (j == forced || rng.chance(0.5)) {
					YIELD_SET(m.set(roomX(j), y + 1, 1, 7));
					YIELD_SET(m.set(roomX(j), y + 2, 1, 7));
					below[static_cast<size_t>(j)] = set;
					co_yield m.t.group(m.cell(roomX(j), y + 2), set, 8);
				}
			}
		}
		for (int i = 0; i < columns; i++) {
			co_yield m.t.group(m.cell(roomX(i), y), -1, 9);
		}
		setOf = std::move(below);
	}
}

Generator<Event> randomWalls(MazeTracer& t, Grid& grid, Rng& rng) {
	for (int cell = 0; cell < grid.nodeCount(); cell++) {
		if (grid.xOf(cell) == 0) {
			t.beginStep();
		}
		if (rng.chance(0.3)) {
			YIELD_SET(t.set(grid, cell, Grid::WALL, 2)); // ignored for start and goal
		}
	}
}

Generator<Event> randomWeights(MazeTracer& t, Grid& grid, Rng& rng) {
	// Round "hills" of heavier terrain
	int hills = 6 + grid.nodeCount() / 60;
	for (int k = 0; k < hills; k++) {
		t.beginStep();
		int cx = rng.uniform(0, grid.width() - 1);
		int cy = rng.uniform(0, grid.height() - 1);
		int radius = rng.uniform(2, 5);
		int weight = rng.uniform(3, Grid::MAX_WEIGHT);
		for (int y = cy - radius; y <= cy + radius; y++) {
			for (int x = cx - radius; x <= cx + radius; x++) {
				int d2 = (x - cx) * (x - cx) + (y - cy) * (y - cy);
				if (grid.inside(x, y) && d2 <= radius * radius) {
					int cell = grid.index(x, y);
					// Lighter towards the edge of the hill
					int w = std::max(2, weight - d2 * (weight - 1) / (radius * radius + 1));
					YIELD_SET(t.set(grid, cell, std::max(grid.weight(cell), w), 4));
				}
			}
		}
	}
}

} // namespace

const MazeInfo& mazeInfo(MazeKind kind) {
	static const std::vector<MazeInfo> infos = buildInfos();
	return *std::ranges::find(infos, kind, &MazeInfo::kind);
}

void prepareMaze(Grid& grid, MazeKind kind) {
	if (kind == MazeKind::RandomWalls) {
		grid.clearWalls();
		return;
	}
	if (kind == MazeKind::RandomWeights) {
		grid.clearWalls();
		grid.clearWeights();
		return;
	}
	auto bounds = mazeBounds(grid);
	if (!bounds) {
		grid.clearWalls(); // too small for a maze
		return;
	}
	auto [lastX, lastY] = *bounds;
	grid.clearWeights();
	grid.setStartAndGoal(grid.index(1, 1), grid.index(lastX, lastY));
	// Walls everywhere except the start and goal (setWeight never walls them)
	for (int cell = 0; cell < grid.nodeCount(); cell++) {
		grid.setWeight(cell, Grid::WALL);
	}
	if (kind == MazeKind::RandomizedKruskal) {
		for (int y = 1; y <= lastY; y += 2) {
			for (int x = 1; x <= lastX; x += 2) {
				grid.setWeight(grid.index(x, y), 1);
			}
		}
	} else if (kind == MazeKind::RecursiveDivision) {
		for (int y = 1; y <= lastY; y++) {
			for (int x = 1; x <= lastX; x++) {
				grid.setWeight(grid.index(x, y), 1);
			}
		}
	}
}

Generator<Event> mazeRun(MazeTracer& t, Grid& grid, MazeKind kind, std::uint64_t seed) {
	Rng rng(seed);
	if (kind == MazeKind::RandomWalls) {
		YIELD_FROM(randomWalls(t, grid, rng));
		co_return;
	}
	if (kind == MazeKind::RandomWeights) {
		YIELD_FROM(randomWeights(t, grid, rng));
		co_return;
	}
	auto bounds = mazeBounds(grid);
	if (!bounds) {
		co_return;
	}
	MazeFrame frame{t, grid, bounds->lastX, bounds->lastY};
	switch (kind) {
	case MazeKind::RecursiveBacktracker:
		YIELD_FROM(backtracker(frame, rng));
		break;
	case MazeKind::RandomizedPrim:
		YIELD_FROM(prim(frame, rng));
		break;
	case MazeKind::RandomizedKruskal:
		YIELD_FROM(kruskal(frame, rng));
		break;
	case MazeKind::Wilson:
		YIELD_FROM(wilson(frame, rng));
		break;
	case MazeKind::AldousBroder:
		YIELD_FROM(aldousBroder(frame, rng));
		break;
	case MazeKind::GrowingTree:
		YIELD_FROM(growingTree(frame, rng));
		break;
	case MazeKind::Sidewinder:
		YIELD_FROM(sidewinder(frame, rng));
		break;
	case MazeKind::BinaryTree:
		YIELD_FROM(binaryTree(frame, rng));
		break;
	case MazeKind::Eller:
		YIELD_FROM(eller(frame, rng));
		break;
	default:
		YIELD_FROM(division(frame, rng));
		break;
	}
}

void generateMaze(Grid& grid, MazeKind kind, std::uint64_t seed) {
	prepareMaze(grid, kind);
	MazeTracer tracer(grid);
	for ([[maybe_unused]] const Event& event : mazeRun(tracer, grid, kind, seed)) {
	}
}
