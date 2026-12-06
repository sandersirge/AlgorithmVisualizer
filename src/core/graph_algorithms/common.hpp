#pragma once

// Helpers shared by the graph algorithm files (not part of the public headers)
#include "core/graph_algorithms.hpp"

#include <utility>
#include <vector>

namespace graphs {

std::vector<GraphAlgorithm> allPairsAlgorithms();      // Floyd-Warshall, Johnson
std::vector<GraphAlgorithm> spanningTreeAlgorithms();  // Prim, Kruskal, Boruvka
std::vector<GraphAlgorithm> directedGraphAlgorithms(); // topological sort, Tarjan SCC

// Union-find over the nodes that also keeps the members of each set, so a merge can recolour them
class Components {
public:
	explicit Components(int nodes);
	int find(int node);
	// Merges the sets of a and b; returns the root that remains and puts the nodes that changed set
	// into `moved`. (An out-parameter, not a returned pair: the callers are coroutines, and GCC does not
	// always destroy a structured binding's hidden object in a coroutine frame, which leaked the vector.)
	int merge(int a, int b, std::vector<int>& moved);
	int count() const { return count_; }

private:
	std::vector<int> parent_;
	std::vector<std::vector<int>> members_;
	int count_;
};

} // namespace graphs
