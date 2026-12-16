// Maze generators as runs (core/mazes.hpp): the same grids as before they were coroutines, events that
// replay and undo, perfect mazes that are trees. web/src/app/core/maze.spec.ts checks the same.
#include "check.hpp"
#include "core/graph_state.hpp"
#include "core/grid.hpp"
#include "core/mazes.hpp"

#include <cstdint>
#include <deque>
#include <format>
#include <ranges>
#include <set>
#include <string>
#include <utility>
#include <vector>

using test::check;

namespace {

// FNV-1a over 32-bit words (as in maze.spec.ts)
struct Fnv {
	std::uint32_t value = 2166136261u;
	void add(std::uint32_t word) {
		for (int k = 0; k < 4; k++) {
			value ^= (word >> (8 * k)) & 0xffu;
			value *= 16777619u;
		}
	}
};

constexpr int HASH_SIZES[][2] = {{5, 5}, {6, 4}, {7, 5}, {15, 11}, {16, 12}, {24, 9}, {41, 37}};
constexpr std::uint64_t HASH_SEEDS[] = {1, 2, 5, 77};

// Every maze on HASH_SIZES x HASH_SEEDS, hashed: weights, start and goal
std::uint32_t mazeHash(MazeKind kind) {
	Fnv hash;
	for (const auto& size : HASH_SIZES) {
		for (std::uint64_t seed : HASH_SEEDS) {
			Grid grid(size[0], size[1]);
			generateMaze(grid, kind, seed);
			for (int cell = 0; cell < grid.nodeCount(); cell++) {
				hash.add(static_cast<std::uint32_t>(grid.weight(cell)));
			}
			hash.add(static_cast<std::uint32_t>(grid.start()));
			hash.add(static_cast<std::uint32_t>(grid.goal()));
		}
	}
	return hash.value;
}

// The grids generateMaze made before the generators became coroutines (and Eller's since it was
// added), in the order of ALL_MAZES. The same numbers are in maze.spec.ts.
constexpr std::uint32_t EXPECTED_HASHES[] = {0x5ee2ed7d, 0xccf12afd, 0x8b3f815d, 0xb0d6c6bd,
                                             0xf792d3fd, 0xc1c5279d, 0xd934f64d, 0xa7d0f91d,
                                             0x7612e7fd, 0x4d36f00d, 0x1ebf4df8, 0x2f49e37d};

void testSameGridsAsBefore() {
	static_assert(std::size(EXPECTED_HASHES) == std::size(ALL_MAZES));
	for (std::size_t k = 0; k < std::size(ALL_MAZES); k++) {
		std::uint32_t hash = mazeHash(ALL_MAZES[k]);
		check(hash == EXPECTED_HASHES[k], std::format("{}: grids hash to {:#010x}, expected {:#010x}",
		                                              mazeName(ALL_MAZES[k]), hash, EXPECTED_HASHES[k]));
	}
}

// Open cells all connected, and as many straight passages between them as open cells - 1
bool isTree(const Grid& grid) {
	int open = 0;
	int edges = 0;
	int first = -1;
	for (int cell = 0; cell < grid.nodeCount(); cell++) {
		if (grid.isWall(cell)) {
			continue;
		}
		open++;
		first = first < 0 ? cell : first;
		edges += grid.open(grid.xOf(cell) + 1, grid.yOf(cell)) ? 1 : 0;
		edges += grid.open(grid.xOf(cell), grid.yOf(cell) + 1) ? 1 : 0;
	}
	if (first < 0) {
		return false;
	}
	std::vector<bool> seen(static_cast<size_t>(grid.nodeCount()), false);
	std::deque<int> queue{first};
	seen[static_cast<size_t>(first)] = true;
	int reached = 0;
	while (!queue.empty()) {
		int cell = queue.front();
		queue.pop_front();
		reached++;
		for (auto [dx, dy] : {std::pair{1, 0}, std::pair{-1, 0}, std::pair{0, 1}, std::pair{0, -1}}) {
			int x = grid.xOf(cell) + dx;
			int y = grid.yOf(cell) + dy;
			if (grid.open(x, y) && !seen[static_cast<size_t>(grid.index(x, y))]) {
				seen[static_cast<size_t>(grid.index(x, y))] = true;
				queue.push_back(grid.index(x, y));
			}
		}
	}
	return reached == open && edges == open - 1;
}

// No room for two rooms (see mazeBounds in mazes.cpp)
bool tooSmall(const Grid& grid) {
	bool narrow = grid.width() <= 4;
	bool low = grid.height() <= 4;
	return grid.width() == 2 || grid.height() == 2 || (narrow && low);
}

constexpr int SIZES[][2] = {{2, 2}, {2, 9}, {3, 3},  {3, 9},   {9, 3},   {4, 4},
                            {5, 5}, {6, 7}, {12, 8}, {15, 11}, {20, 13}, {31, 21}};

void testRuns() {
	for (MazeKind kind : ALL_MAZES) {
		const MazeInfo& info = mazeInfo(kind);
		for (const auto& size : SIZES) {
			for (std::uint64_t seed : {1u, 4u, 9u}) {
				std::string name = std::format("{} {}x{} seed {}", mazeName(kind), size[0], size[1], seed);
				// A grid with some walls and weights to start from (random walls keep the weights)
				Grid start(size[0], size[1]);
				for (int cell = 0; cell < start.nodeCount(); cell += 3) {
					start.setWeight(cell, cell % 2 == 0 ? Grid::WALL : 4);
				}
				Grid expected = start;
				generateMaze(expected, kind, seed);

				Grid canvas = start;
				prepareMaze(canvas, kind);
				Grid built = canvas;
				MazeTracer tracer(built);
				const GraphState initial = tracer.state();
				std::vector<Event> events;
				for (const Event& event : mazeRun(tracer, built, kind, seed)) {
					events.push_back(event);
				}
				check(built == expected, name + ": the run builds generateMaze's grid");
				check(canvas.start() == expected.start() && canvas.goal() == expected.goal(),
				      name + ": prepareMaze places the start and goal");

				// Replaying the events gives the tracer's state and the finished grid's weights
				GraphState state = initial;
				bool known = true;
				bool lines = true;
				bool changes = true;
				bool endpoints = true;
				for (const Event& event : events) {
					known = known && (event.type == EventType::CellWeight || event.type == EventType::Mark ||
					                  event.type == EventType::NodeGroup);
					auto line = static_cast<size_t>(static_cast<int>(event.line));
					lines = lines && event.line >= 0 && line < info.pseudocode.size() &&
					        !info.captions[line].empty();
					if (event.type == EventType::CellWeight) {
						changes = changes && event.value != event.old &&
						          event.old == state.cells[static_cast<size_t>(event.a)];
						endpoints = endpoints && (event.value != Grid::WALL || (event.a != expected.start() &&
						                                                        event.a != expected.goal()));
					}
					apply(state, event);
				}
				check(known, name + ": only cell, mark and group events");
				check(lines, name + ": every event is on a pseudocode line with a caption");
				check(changes, name + ": every cell event changes the cell");
				check(endpoints, name + ": the start and goal never become walls");
				check(state == tracer.state(), name + ": replaying the events gives the tracer's state");
				bool same = true;
				for (int cell = 0; cell < expected.nodeCount(); cell++) {
					same = same && state.cells[static_cast<size_t>(cell)] == expected.weight(cell);
				}
				check(same, name + ": the replayed cells are the finished grid");
				for (const Event& event : events | std::views::reverse) {
					undo(state, event);
				}
				check(state == initial, name + ": undoing every event gives the empty canvas again");

				check(!expected.isWall(expected.start()) && !expected.isWall(expected.goal()),
				      name + ": start and goal are open");
				if (mazeIsPerfect(kind)) {
					if (tooSmall(expected)) {
						bool noWalls = true;
						for (int cell = 0; cell < expected.nodeCount(); cell++) {
							noWalls = noWalls && !expected.isWall(cell);
						}
						check(noWalls && events.empty(), name + ": too small for a maze, so no walls");
					} else {
						check(isTree(expected), name + ": a perfect maze (a tree)");
					}
				}
			}
		}
	}
}

void testInfos() {
	std::set<std::string_view> ids;
	for (MazeKind kind : ALL_MAZES) {
		const MazeInfo& info = mazeInfo(kind);
		std::string name(mazeName(kind));
		check(info.kind == kind, name + ": its info");
		check(info.id.starts_with("maze_") && ids.insert(info.id).second, name + ": a unique id");
		check(!info.description.empty() && !info.time.empty() && !info.space.empty() &&
		          !info.stepUnit.empty(),
		      name + ": description and complexity");
		check(!info.pseudocode.empty() && info.captions.size() == info.pseudocode.size(),
		      name + ": a caption per pseudocode line");
	}
	check(ALL_MAZES[std::size(ALL_MAZES) - 1] == MazeKind::Eller && mazeIsPerfect(MazeKind::Eller),
	      "Eller's is the last maze, and perfect");
}

void testEllerShapes() {
	// One column, one row, tall and wide grids: always a tree, the same for the same seed
	for (auto [w, h] :
	     {std::pair{3, 25}, std::pair{25, 3}, std::pair{4, 30}, std::pair{61, 5}, std::pair{45, 45}}) {
		for (std::uint64_t seed = 1; seed <= 20; seed++) {
			Grid a(w, h);
			Grid b(w, h);
			generateMaze(a, MazeKind::Eller, seed);
			generateMaze(b, MazeKind::Eller, seed);
			std::string name = std::format("Eller {}x{} seed {}", w, h, seed);
			check(isTree(a), name + ": a perfect maze");
			check(a == b, name + ": the same seed gives the same maze");
		}
	}
	Grid a(31, 21);
	Grid b(31, 21);
	generateMaze(a, MazeKind::Eller, 1);
	generateMaze(b, MazeKind::Eller, 2);
	check(!(a == b), "Eller: another seed gives another maze");
}

} // namespace

int main() {
	testSameGridsAsBefore();
	testRuns();
	testInfos();
	testEllerShapes();
	return test::report("maze_test");
}
