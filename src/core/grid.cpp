#include "core/grid.hpp"

#include "core/random.hpp"

#include <algorithm>
#include <cstddef>
#include <cstdlib>
#include <numeric>
#include <utility>
#include <vector>

Grid::Grid(int width, int height)
    : width_(std::max(2, width)), height_(std::max(2, height)),
      weights_(static_cast<size_t>(width_) * static_cast<size_t>(height_), 1),
      start_(index(width_ / 4, height_ / 2)), goal_(index(width_ - 1 - width_ / 4, height_ / 2)) {
}

void Grid::setWeight(int cell, int weight) {
	if (weight == WALL && (cell == start_ || cell == goal_)) {
		return;
	}
	weights_[static_cast<size_t>(cell)] = static_cast<std::uint8_t>(std::clamp(weight, 0, int{MAX_WEIGHT}));
}

bool Grid::uniform() const {
	return std::ranges::all_of(weights_, [](std::uint8_t w) { return w == WALL || w == 1; });
}

void Grid::setStart(int cell) {
	if (cell == goal_) {
		return;
	}
	start_ = cell;
	if (isWall(cell)) {
		weights_[static_cast<size_t>(cell)] = 1;
	}
}

void Grid::setGoal(int cell) {
	if (cell == start_) {
		return;
	}
	goal_ = cell;
	if (isWall(cell)) {
		weights_[static_cast<size_t>(cell)] = 1;
	}
}

void Grid::setStartAndGoal(int start, int goal) {
	if (start == goal) {
		return;
	}
	start_ = start;
	goal_ = goal;
	for (int cell : {start, goal}) {
		if (isWall(cell)) {
			weights_[static_cast<size_t>(cell)] = 1;
		}
	}
}

void Grid::clearWalls() {
	for (auto& w : weights_) {
		if (w == WALL) {
			w = 1;
		}
	}
}

void Grid::clearWeights() {
	for (auto& w : weights_) {
		if (w != WALL) {
			w = 1;
		}
	}
}

bool Grid::operator==(const Grid& other) const {
	return width_ == other.width_ && height_ == other.height_ && weights_ == other.weights_ &&
	       start_ == other.start_ && goal_ == other.goal_ && diagonal_ == other.diagonal_;
}

void Grid::neighbors(int u, std::vector<Arc>& out) const {
	out.clear();
	if (isWall(u)) {
		return;
	}
	int x = xOf(u);
	int y = yOf(u);
	static constexpr int STRAIGHT[4][2] = {{0, -1}, {1, 0}, {0, 1}, {-1, 0}};
	static constexpr int DIAGONAL[4][2] = {{1, -1}, {1, 1}, {-1, 1}, {-1, -1}};
	for (const auto& d : STRAIGHT) {
		if (open(x + d[0], y + d[1])) {
			int v = index(x + d[0], y + d[1]);
			out.push_back({v, STRAIGHT_COST * weight(v)});
		}
	}
	if (!diagonal_) {
		return;
	}
	for (const auto& d : DIAGONAL) {
		if (open(x + d[0], y + d[1]) && open(x + d[0], y) && open(x, y + d[1])) {
			int v = index(x + d[0], y + d[1]);
			out.push_back({v, DIAGONAL_COST * weight(v)});
		}
	}
}

void Grid::predecessors(int u, std::vector<Arc>& out) const {
	// Moves are allowed both ways, so the predecessors are the neighbours; only the cost differs
	neighbors(u, out);
	for (Arc& arc : out) {
		arc.cost = arc.cost / weight(arc.to) * weight(u);
	}
}

long long Grid::lineCost(int a, int b) const {
	long long dx = std::abs(xOf(a) - xOf(b));
	long long dy = std::abs(yOf(a) - yOf(b));
	return STRAIGHT_COST * std::max(dx, dy) + (DIAGONAL_COST - STRAIGHT_COST) * std::min(dx, dy);
}

long long Grid::heuristic(int u, int goal) const {
	if (diagonal_) {
		return lineCost(u, goal);
	}
	return STRAIGHT_COST * (std::abs(xOf(u) - xOf(goal)) + std::abs(yOf(u) - yOf(goal)));
}

// ---- Mazes ---------------------------------------------------------------------------------------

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
	}
	return "?";
}

bool mazeIsPerfect(MazeKind kind) {
	return kind != MazeKind::RandomWalls && kind != MazeKind::RandomWeights;
}

namespace {

// Perfect mazes use the cells with odd coordinates as rooms; the cells between them are walls or
// passages. lastX/lastY are the largest odd coordinates that fit.
struct MazeFrame {
	Grid& grid;
	int lastX;
	int lastY;

	void set(int x, int y, int weight) { grid.setWeight(grid.index(x, y), weight); }
	bool isRoom(int x, int y) const { return x >= 1 && y >= 1 && x <= lastX && y <= lastY; }
};

// Walls everywhere except the start and goal (setWeight never walls them)
void fillWalls(Grid& grid) {
	for (int cell = 0; cell < grid.nodeCount(); cell++) {
		grid.setWeight(cell, Grid::WALL);
	}
}

void backtracker(MazeFrame& m, Rng& rng) {
	std::vector<std::pair<int, int>> stack{{1, 1}};
	m.set(1, 1, 1);
	std::vector<bool> carved(static_cast<size_t>(m.grid.nodeCount()), false);
	carved[static_cast<size_t>(m.grid.index(1, 1))] = true;
	static constexpr int STEPS[4][2] = {{2, 0}, {-2, 0}, {0, 2}, {0, -2}};
	while (!stack.empty()) {
		auto [x, y] = stack.back();
		std::vector<std::pair<int, int>> options;
		for (const auto& s : STEPS) {
			int nx = x + s[0];
			int ny = y + s[1];
			if (m.isRoom(nx, ny) && !carved[static_cast<size_t>(m.grid.index(nx, ny))]) {
				options.emplace_back(nx, ny);
			}
		}
		if (options.empty()) {
			stack.pop_back();
			continue;
		}
		auto [nx, ny] = options[static_cast<size_t>(rng.uniform(0, static_cast<int>(options.size()) - 1))];
		m.set((x + nx) / 2, (y + ny) / 2, 1);
		m.set(nx, ny, 1);
		carved[static_cast<size_t>(m.grid.index(nx, ny))] = true;
		stack.emplace_back(nx, ny);
	}
}

void prim(MazeFrame& m, Rng& rng) {
	std::vector<bool> carved(static_cast<size_t>(m.grid.nodeCount()), false);
	// (room, the carved room it would connect to)
	std::vector<std::pair<std::pair<int, int>, std::pair<int, int>>> frontier;
	static constexpr int STEPS[4][2] = {{2, 0}, {-2, 0}, {0, 2}, {0, -2}};
	auto carve = [&](int x, int y) {
		m.set(x, y, 1);
		carved[static_cast<size_t>(m.grid.index(x, y))] = true;
		for (const auto& s : STEPS) {
			if (m.isRoom(x + s[0], y + s[1]) &&
			    !carved[static_cast<size_t>(m.grid.index(x + s[0], y + s[1]))]) {
				frontier.push_back({{x + s[0], y + s[1]}, {x, y}});
			}
		}
	};
	carve(1, 1);
	while (!frontier.empty()) {
		auto pick = static_cast<size_t>(rng.uniform(0, static_cast<int>(frontier.size()) - 1));
		auto [room, from] = frontier[pick];
		frontier[pick] = frontier.back();
		frontier.pop_back();
		if (carved[static_cast<size_t>(m.grid.index(room.first, room.second))]) {
			continue;
		}
		m.set((room.first + from.first) / 2, (room.second + from.second) / 2, 1);
		carve(room.first, room.second);
	}
}

void kruskal(MazeFrame& m, Rng& rng) {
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
			m.set(x, y, 1);
			if (x + 2 <= m.lastX) {
				walls.emplace_back(x + 1, y);
			}
			if (y + 2 <= m.lastY) {
				walls.emplace_back(x, y + 1);
			}
		}
	}
	rng.shuffle(std::span(walls));
	for (auto [wx, wy] : walls) {
		// The wall separates two rooms either horizontally (odd y) or vertically (odd x)
		int a = wx % 2 == 0 ? m.grid.index(wx - 1, wy) : m.grid.index(wx, wy - 1);
		int b = wx % 2 == 0 ? m.grid.index(wx + 1, wy) : m.grid.index(wx, wy + 1);
		int ra = find(a);
		int rb = find(b);
		if (ra != rb) {
			parent[static_cast<size_t>(ra)] = rb;
			m.set(wx, wy, 1);
		}
	}
}

void division(MazeFrame& m, Rng& rng) {
	for (int y = 0; y < m.grid.height(); y++) {
		for (int x = 0; x < m.grid.width(); x++) {
			bool border = x == 0 || y == 0 || x > m.lastX || y > m.lastY;
			m.set(x, y, border ? Grid::WALL : 1);
		}
	}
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
		bool horizontal = roomsHigh > roomsWide || (roomsHigh == roomsWide && rng.chance(0.5));
		if (horizontal) {
			int wallY = c.y0 + 1 + 2 * rng.uniform(0, roomsHigh - 2);
			int gapX = c.x0 + 2 * rng.uniform(0, roomsWide - 1);
			for (int x = c.x0; x <= c.x1; x++) {
				m.set(x, wallY, x == gapX ? 1 : Grid::WALL);
			}
			chambers.push_back({c.x0, c.y0, c.x1, wallY - 1});
			chambers.push_back({c.x0, wallY + 1, c.x1, c.y1});
		} else {
			int wallX = c.x0 + 1 + 2 * rng.uniform(0, roomsWide - 2);
			int gapY = c.y0 + 2 * rng.uniform(0, roomsHigh - 1);
			for (int y = c.y0; y <= c.y1; y++) {
				m.set(wallX, y, y == gapY ? 1 : Grid::WALL);
			}
			chambers.push_back({c.x0, c.y0, wallX - 1, c.y1});
			chambers.push_back({wallX + 1, c.y0, c.x1, c.y1});
		}
	}
	// Even/even corners inside are walls already; the corners on the outer frame too
}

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

// Opens room (bx, by) and the wall between it and room (ax, ay)
void connect(MazeFrame& m, int ax, int ay, int bx, int by) {
	m.set((ax + bx) / 2, (ay + by) / 2, 1);
	m.set(bx, by, 1);
}

// Wilson: from each room outside the maze, a random walk until it hits the maze; the walk with its
// loops erased is added. Every spanning tree is equally likely (a uniform spanning tree).
void wilson(MazeFrame& m, Rng& rng) {
	std::vector<bool> inMaze(static_cast<size_t>(m.grid.nodeCount()), false);
	std::vector<int> next(static_cast<size_t>(m.grid.nodeCount()), -1); // the walk's last exit
	std::vector<std::pair<int, int>> rooms;
	for (int y = 1; y <= m.lastY; y += 2) {
		for (int x = 1; x <= m.lastX; x += 2) {
			rooms.emplace_back(x, y);
		}
	}
	auto [fx, fy] = randomOf(rooms, rng);
	m.set(fx, fy, 1);
	inMaze[static_cast<size_t>(m.grid.index(fx, fy))] = true;
	for (auto [sx, sy] : rooms) {
		if (inMaze[static_cast<size_t>(m.grid.index(sx, sy))]) {
			continue;
		}
		// Walk; remembering only the last exit from each room erases the loops
		int x = sx;
		int y = sy;
		while (!inMaze[static_cast<size_t>(m.grid.index(x, y))]) {
			auto [nx, ny] = randomOf(roomNeighbours(m, x, y), rng);
			next[static_cast<size_t>(m.grid.index(x, y))] = m.grid.index(nx, ny);
			x = nx;
			y = ny;
		}
		// Carve the loop-erased path
		x = sx;
		y = sy;
		m.set(x, y, 1);
		while (!inMaze[static_cast<size_t>(m.grid.index(x, y))]) {
			inMaze[static_cast<size_t>(m.grid.index(x, y))] = true;
			int to = next[static_cast<size_t>(m.grid.index(x, y))];
			connect(m, x, y, m.grid.xOf(to), m.grid.yOf(to));
			x = m.grid.xOf(to);
			y = m.grid.yOf(to);
		}
	}
}

// Aldous-Broder: one random walk over the rooms; entering a room for the first time opens the wall
// it came through. Also a uniform spanning tree, but slow to finish the last rooms.
void aldousBroder(MazeFrame& m, Rng& rng) {
	int roomsLeft = ((m.lastX + 1) / 2) * ((m.lastY + 1) / 2) - 1;
	std::vector<bool> visited(static_cast<size_t>(m.grid.nodeCount()), false);
	int x = 1;
	int y = 1;
	m.set(x, y, 1);
	visited[static_cast<size_t>(m.grid.index(x, y))] = true;
	while (roomsLeft > 0) {
		auto [nx, ny] = randomOf(roomNeighbours(m, x, y), rng);
		if (!visited[static_cast<size_t>(m.grid.index(nx, ny))]) {
			visited[static_cast<size_t>(m.grid.index(nx, ny))] = true;
			connect(m, x, y, nx, ny);
			roomsLeft--;
		}
		x = nx;
		y = ny;
	}
}

// Growing tree: grows from a list of active rooms, taking the newest one half of the time (long
// corridors, like the backtracker) and a random one otherwise (short branches, like Prim)
void growingTree(MazeFrame& m, Rng& rng) {
	std::vector<bool> carved(static_cast<size_t>(m.grid.nodeCount()), false);
	std::vector<std::pair<int, int>> active{{1, 1}};
	m.set(1, 1, 1);
	carved[static_cast<size_t>(m.grid.index(1, 1))] = true;
	while (!active.empty()) {
		bool newest = rng.chance(0.5);
		size_t pick = newest ? active.size() - 1
		                     : static_cast<size_t>(rng.uniform(0, static_cast<int>(active.size()) - 1));
		auto [x, y] = active[pick];
		std::vector<std::pair<int, int>> options;
		for (auto room : roomNeighbours(m, x, y)) {
			if (!carved[static_cast<size_t>(m.grid.index(room.first, room.second))]) {
				options.push_back(room);
			}
		}
		if (options.empty()) {
			active.erase(active.begin() + static_cast<std::ptrdiff_t>(pick));
			continue;
		}
		auto [nx, ny] = randomOf(options, rng);
		connect(m, x, y, nx, ny);
		carved[static_cast<size_t>(m.grid.index(nx, ny))] = true;
		active.emplace_back(nx, ny);
	}
}

// Sidewinder: row by row; the top row is one corridor. Elsewhere runs of rooms are joined eastwards,
// and each run ends with a passage north from one random room of it.
void sidewinder(MazeFrame& m, Rng& rng) {
	for (int x = 1; x <= m.lastX; x += 2) {
		m.set(x, 1, 1);
		if (x > 1) {
			m.set(x - 1, 1, 1);
		}
	}
	for (int y = 3; y <= m.lastY; y += 2) {
		int runStart = 1;
		for (int x = 1; x <= m.lastX; x += 2) {
			m.set(x, y, 1);
			bool closeRun = x == m.lastX || rng.chance(0.5);
			if (closeRun) {
				int count = (x - runStart) / 2 + 1;
				int north = runStart + 2 * rng.uniform(0, count - 1);
				m.set(north, y - 1, 1);
				runStart = x + 2;
			} else {
				m.set(x + 1, y, 1);
			}
		}
	}
}

// Binary tree: every room opens to the north or the west (whichever exist, at random). Simple and
// fast, but with a visible bias: long corridors along the top and left edges.
void binaryTree(MazeFrame& m, Rng& rng) {
	for (int y = 1; y <= m.lastY; y += 2) {
		for (int x = 1; x <= m.lastX; x += 2) {
			m.set(x, y, 1);
			bool north = y > 1;
			bool west = x > 1;
			if (north && (!west || rng.chance(0.5))) {
				m.set(x, y - 1, 1);
			} else if (west) {
				m.set(x - 1, y, 1);
			}
		}
	}
}

void randomWalls(Grid& grid, Rng& rng) {
	grid.clearWalls();
	for (int cell = 0; cell < grid.nodeCount(); cell++) {
		if (rng.chance(0.3)) {
			grid.setWeight(cell, Grid::WALL); // ignored for start and goal
		}
	}
}

void randomWeights(Grid& grid, Rng& rng) {
	grid.clearWalls();
	grid.clearWeights();
	// Round "hills" of heavier terrain
	int hills = 6 + grid.nodeCount() / 60;
	for (int k = 0; k < hills; k++) {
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
					grid.setWeight(cell, std::max(grid.weight(cell), w));
				}
			}
		}
	}
}

} // namespace

void generateMaze(Grid& grid, MazeKind kind, std::uint64_t seed) {
	Rng rng(seed);
	if (kind == MazeKind::RandomWalls) {
		randomWalls(grid, rng);
		return;
	}
	if (kind == MazeKind::RandomWeights) {
		randomWeights(grid, rng);
		return;
	}
	int lastX = (grid.width() - 2) | 1;
	int lastY = (grid.height() - 2) | 1;
	if (lastX > grid.width() - 2) {
		lastX -= 2;
	}
	if (lastY > grid.height() - 2) {
		lastY -= 2;
	}
	if (lastX < 1 || lastY < 1 || (lastX == 1 && lastY == 1)) {
		grid.clearWalls(); // too small for a maze
		return;
	}
	grid.clearWeights();
	grid.setStartAndGoal(grid.index(1, 1), grid.index(lastX, lastY));
	fillWalls(grid);
	MazeFrame frame{grid, lastX, lastY};
	switch (kind) {
	case MazeKind::RecursiveBacktracker:
		backtracker(frame, rng);
		break;
	case MazeKind::RandomizedPrim:
		prim(frame, rng);
		break;
	case MazeKind::RandomizedKruskal:
		kruskal(frame, rng);
		break;
	case MazeKind::Wilson:
		wilson(frame, rng);
		break;
	case MazeKind::AldousBroder:
		aldousBroder(frame, rng);
		break;
	case MazeKind::GrowingTree:
		growingTree(frame, rng);
		break;
	case MazeKind::Sidewinder:
		sidewinder(frame, rng);
		break;
	case MazeKind::BinaryTree:
		binaryTree(frame, rng);
		break;
	default:
		division(frame, rng);
		break;
	}
}
