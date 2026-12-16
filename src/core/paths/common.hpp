#pragma once

// Helpers shared by the path search files (not part of the public headers)
#include "core/paths.hpp"

#include <vector>

namespace paths {

// Follows the parents from node back to the start: returns start .. node
std::vector<int> chainTo(const GraphTracer& t, int node);
// Marks the nodes as the path (in order) and stores them in the tracer
Generator<Event> markPath(GraphTracer& t, std::vector<int> nodes, int line);
// Ends a search that found nothing
Generator<Event> noPath(GraphTracer& t, int line);

// floor(sqrt(n)), exact for the integers the grids use
long long floorSqrt(long long n);

// The path searches (pathAlgorithms), one family per file, in registry order
std::vector<PathAlgorithm> uninformedSearches();     // BFS, DFS, bidirectional BFS, Dijkstra
std::vector<PathAlgorithm> informedSearches();       // greedy best-first, A*, IDA*, bidirectional A*
std::vector<PathAlgorithm> gridSearches();           // jump point search
std::vector<PathAlgorithm> anyAngleSearches();       // any_angle.cpp: Theta*
std::vector<PathAlgorithm> negativeWeightSearches(); // Bellman-Ford
std::vector<PathAlgorithm> incrementalSearches();    // LPA*, D* Lite
std::vector<PathAlgorithm> mazeSolvers();            // maze_solvers.cpp: dead-end filling

// The grid tab's extras (gridAlgorithms): not complete searches, or not searches at all
std::vector<PathAlgorithm> beamSearches();        // informed.cpp: beam search
std::vector<PathAlgorithm> wallFollowers();       // maze_solvers.cpp: left and right hand
std::vector<PathAlgorithm> cellGraphAlgorithms(); // cell_graph.cpp: spanning trees, components

} // namespace paths
