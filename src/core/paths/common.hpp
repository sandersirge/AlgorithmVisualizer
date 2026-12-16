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

std::vector<PathAlgorithm> uninformedSearches();     // BFS, DFS, bidirectional BFS, Dijkstra
std::vector<PathAlgorithm> informedSearches();       // greedy best-first, A*, IDA*
std::vector<PathAlgorithm> gridSearches();           // jump point search
std::vector<PathAlgorithm> negativeWeightSearches(); // Bellman-Ford
std::vector<PathAlgorithm> incrementalSearches();    // LPA*, D* Lite

} // namespace paths
