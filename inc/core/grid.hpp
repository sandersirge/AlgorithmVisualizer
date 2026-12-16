#pragma once

#include "core/search_space.hpp"

#include <cstdint>
#include <span>
#include <string_view>
#include <vector>

// Move costs are integers: 10 for a straight step and 14 (~10 * sqrt 2) for a diagonal step,
// times the weight of the cell entered. The app shows costs divided by 10.
inline constexpr long long STRAIGHT_COST = 10;
inline constexpr long long DIAGONAL_COST = 14;

// A grid of cells for path searches: walls, cells with a weight 1..9, a start and a goal
class Grid : public SearchSpace {
public:
	static constexpr std::uint8_t WALL = 0;
	static constexpr std::uint8_t MAX_WEIGHT = 9;

	Grid(int width, int height);

	int width() const { return width_; }
	int height() const { return height_; }
	int index(int x, int y) const { return y * width_ + x; }
	int xOf(int cell) const { return cell % width_; }
	int yOf(int cell) const { return cell / width_; }
	bool inside(int x, int y) const { return x >= 0 && y >= 0 && x < width_ && y < height_; }
	// Inside and not a wall
	bool open(int x, int y) const {
		return inside(x, y) && weights_[static_cast<size_t>(index(x, y))] != WALL;
	}
	bool isWall(int cell) const { return weights_[static_cast<size_t>(cell)] == WALL; }
	int weight(int cell) const { return weights_[static_cast<size_t>(cell)]; }
	// Sets a cell's weight (WALL = 0). The start and goal cells cannot become walls.
	void setWeight(int cell, int weight);
	// True when every open cell has weight 1
	bool uniform() const;

	int start() const { return start_; }
	int goal() const { return goal_; }
	// Moves the start/goal (the cell is opened if it was a wall; start and goal never coincide)
	void setStart(int cell);
	void setGoal(int cell);
	void setStartAndGoal(int start, int goal);

	bool diagonal() const { return diagonal_; }
	// Diagonal steps are allowed only when both straight cells beside them are open (no corner cutting)
	void setDiagonal(bool diagonal) { diagonal_ = diagonal; }

	void clearWalls();
	void clearWeights();

	// Same size, cells, start, goal and diagonal setting
	bool operator==(const Grid& other) const;
	// SearchSpace
	int nodeCount() const override { return width_ * height_; }
	void neighbors(int u, std::vector<Arc>& out) const override;
	// The cells that can move to u, with the cost of that move (entering u): searches from the goal
	void predecessors(int u, std::vector<Arc>& out) const override;
	// Octile distance with diagonal moves, Manhattan distance without (both times the minimum weight 1)
	long long heuristic(int u, int goal) const override;
	// The cost of a straight or diagonal line from a to b over cells of weight 1
	long long lineCost(int a, int b) const;

private:
	int width_;
	int height_;
	std::vector<std::uint8_t> weights_;
	int start_;
	int goal_;
	bool diagonal_ = true;
};

// Ways to fill a grid
enum class MazeKind {
	RecursiveBacktracker,
	RandomizedPrim,
	RandomizedKruskal,
	RecursiveDivision,
	Wilson,
	AldousBroder,
	GrowingTree,
	Sidewinder,
	BinaryTree,
	RandomWalls,
	RandomWeights,
	Eller, // appended: the indexes above are saved in settings and used by the parity fixture
};

inline constexpr MazeKind ALL_MAZES[] = {
    MazeKind::RecursiveBacktracker, MazeKind::RandomizedPrim, MazeKind::RandomizedKruskal,
    MazeKind::RecursiveDivision,    MazeKind::Wilson,         MazeKind::AldousBroder,
    MazeKind::GrowingTree,          MazeKind::Sidewinder,     MazeKind::BinaryTree,
    MazeKind::RandomWalls,          MazeKind::RandomWeights,  MazeKind::Eller};

std::string_view mazeName(MazeKind kind);
// True for the perfect mazes (every two open cells are connected by exactly one path)
bool mazeIsPerfect(MazeKind kind);
// Replaces the walls (and for RandomWeights the weights). Mazes put the start in the top left and
// the goal in the bottom right corner; RandomWalls and RandomWeights keep them. Runs the generator of
// core/mazes.hpp to its end (src/core/mazes.cpp has the mazes).
void generateMaze(Grid& grid, MazeKind kind, std::uint64_t seed);
