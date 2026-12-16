#pragma once

// Maze generation as a run that the player steps through, like an algorithm. generateMaze() (see
// grid.hpp) prepares the grid and runs the generator to its end, so a watched build and an instant
// one give the same grid.
//
// A generation run's events, all on cells of the grid:
//   CellWeight  a cell is carved, walled or weighted (value = new weight, 0 = wall; old = previous)
//   Mark        Frontier = active (on the backtracker's stack, in Prim's frontier, on Wilson's walk,
//               in a sidewinder run), Visited = done, Scanned = a wall Kruskal looked at and kept
//   NodeGroup   the set a cell belongs to (Kruskal, Eller), drawn as a colour; -1 = none
#include "core/event.hpp"
#include "core/generator.hpp"
#include "core/graph_state.hpp"
#include "core/grid.hpp"

#include <cstdint>
#include <optional>
#include <string_view>
#include <vector>

// The data of a generation run: like GraphTracer, each method applies its event to the tracer's own
// state (GraphState with the cells' weights) and returns it for the generator to co_yield
class MazeTracer {
public:
	// Starts from the grid's weights (prepare the grid first)
	explicit MazeTracer(const Grid& grid);

	const GraphState& state() const { return state_; }
	NodeMark markOf(int cell) const { return state_.marks[static_cast<size_t>(cell)]; }
	int groupOf(int cell) const { return state_.group[static_cast<size_t>(cell)]; }

	// Sets the cell's weight in the grid. Nothing when the weight stays (also when the start or goal
	// would become a wall: they never do).
	std::optional<Event> set(Grid& grid, int cell, int weight, int line);
	Event mark(int cell, NodeMark mark, int line);
	Event group(int cell, int group, int line);
	// The next event starts a larger step (a room, a row, a walk); see Event::begins
	void beginStep() { beginNext_ = true; }

private:
	Event record(Event event);

	GraphState state_;
	bool beginNext_ = false;
};

// What the app shows about a maze generator
struct MazeInfo {
	MazeKind kind;
	std::string_view id; // "maze_eller", ... (exported file names)
	std::string_view description;
	std::vector<std::string_view> pseudocode;
	// Per pseudocode line: what an event on that line does, before the cell ("Carve", "Walk to", ...)
	std::vector<std::string_view> captions;
	std::string_view time; // R = rooms, n = cells
	std::string_view space;
	std::string_view stepUnit; // what one coarse step is ("room", "row", "walk", ...)
};

const MazeInfo& mazeInfo(MazeKind kind);

// Gets the grid ready for the generator, without randomness: start and goal in the corners, and the
// canvas it starts from (all walls for the carving mazes, open rooms for Kruskal, an open inside for
// recursive division, no walls for random walls, no walls or weights for random weights). A grid too
// small for a maze only loses its walls.
void prepareMaze(Grid& grid, MazeKind kind);

// The generation of a prepared grid as events; it changes `grid` as it goes (every change is a
// CellWeight event) and makes the same random choices in the same order as the C++ and web versions
// always did, so the finished grid stays the same.
Generator<Event> mazeRun(MazeTracer& t, Grid& grid, MazeKind kind, std::uint64_t seed);
