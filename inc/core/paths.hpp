#pragma once

#include "core/call_stack.hpp"
#include "core/event.hpp"
#include "core/generator.hpp"
#include "core/graph_tracer.hpp"
#include "core/search_space.hpp"

#include <span>
#include <string_view>
#include <vector>

class Grid;

// What kind of path an algorithm guarantees
enum class Optimality {
	Cost, // the cheapest path (weights count)
	Hops, // the path with the fewest steps (weights are ignored)
	None, // some path, not necessarily a short one
};

// Everything the app shows about a path search algorithm, and the algorithm itself
struct PathAlgorithm {
	std::string_view id;
	std::string_view name;
	std::string_view family;
	std::string_view description;
	std::vector<std::string_view> pseudocode;
	std::string_view time; // complexity, V = nodes, E = edges
	std::string_view space;
	Optimality optimality = Optimality::None;
	bool usesHeuristic = false;
	bool gridOnly = false;        // needs SearchProblem::grid (jump point search)
	bool ignoresWeights = false;  // treats every move as cost 1 step (BFS, JPS)
	bool negativeWeights = false; // correct with negative edge weights (Bellman-Ford)
	// Repairs its result when cell costs change during the run (SearchProblem::changes): LPA*, D* Lite
	bool dynamic = false;
	// Walks an agent along the path, replanning when its way gets blocked (D* Lite). The agent's cell
	// is node group 1, the cells it walked group 0.
	bool walks = false;
	// Weighted A*: reads the weight w of f = g + w h (SearchProblem::weightTenths)
	bool usesWeight = false;
	// Theta*: consecutive path cells need not be neighbours, only see each other (lineOfSight); the
	// path is drawn as straight segments and costs segmentCost per segment
	bool anyAngle = false;
	// Runs on the grid's cell graph (GridGraph, core/grid_graph.hpp) and marks its edges (spanning
	// trees, components): the tracer needs GridGraph::edgeCount() edges, and there is no path
	bool cellGraph = false;
	// What one coarse step is ("expansion", "round", ...): the run marks where each starts
	// (Event::begins). Empty = no coarse steps.
	std::string_view stepUnit = {};
	// The recursive functions whose calls the run pushes and pops (Frame::kind indexes this list);
	// empty = no call stack panel
	std::vector<CallSignature> calls = {};
	Generator<Event> (*run)(GraphTracer&, const SearchProblem&) = nullptr;
};

// The single-pair path searches (grid and graph views). All of them find a path whenever there is
// one, so they can race each other.
std::span<const PathAlgorithm> pathAlgorithms();
const PathAlgorithm* findPath(std::string_view id);

// Everything the grid tab offers: the path searches plus grid-only algorithms that are not complete
// searches (beam search, the wall followers) and graph algorithms on the grid's cells, each joining
// its family (new families at the end)
std::span<const PathAlgorithm> gridAlgorithms();
const PathAlgorithm* findGridAlgorithm(std::string_view id);

// ---- Heuristics (SearchProblem::heuristic) -------------------------------------------------------

inline constexpr Heuristic ALL_HEURISTICS[] = {Heuristic::Default,   Heuristic::Manhattan,
                                               Heuristic::Euclidean, Heuristic::Chebyshev,
                                               Heuristic::Octile,    Heuristic::Zero};
std::string_view heuristicName(Heuristic heuristic);
// For settings and the command line: "default", "manhattan", "euclidean", "chebyshev", "octile", "zero"
std::string_view heuristicId(Heuristic heuristic);
bool heuristicFromId(std::string_view id, Heuristic& out);
// The estimate from u to target the problem asks for, in move costs (10 per straight step):
//   Manhattan  10 (dx + dy)               admissible only without diagonal moves
//   Euclidean  floor(sqrt(98 (dx^2 + dy^2))), the straight line at 9.9 per cell so a diagonal step (14)
//              never costs less: admissible
//   Chebyshev  10 max(dx, dy)             admissible
//   Octile     10 max + 4 min             admissible (exact on an open grid with diagonal moves)
//   Zero       0                          A* becomes Dijkstra
// All of them are consistent where admissible (cells weigh at least 1).
long long estimate(const SearchProblem& p, int u, int target);

// ---- Any-angle paths (Theta*) ----------------------------------------------------------------------

// The straight segment between the centres of cells a and b crosses only open cells. Where it passes
// exactly through a corner, both cells beside the corner must be open (no corner cutting).
bool lineOfSight(const Grid& grid, int a, int b);
// The cost of moving straight from a to b: the length min(ceil(10 * euclidean), octile), never more
// than the grid moves, times the largest weight of the cells crossed after a. For neighbours this is
// the cost of the move.
long long segmentCost(const Grid& grid, int a, int b);
// Sum of segmentCost along the path, or -1 when a segment has no line of sight
long long anyAnglePathCost(const Grid& grid, const std::vector<int>& path);
