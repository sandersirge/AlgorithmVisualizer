#pragma once

// Helpers shared by the graph algorithm files (not part of the public headers)
#include "core/graph_algorithms.hpp"

#include <utility>
#include <vector>

namespace graphs {

// The families, one per source file, in registry order
std::vector<GraphAlgorithm> allPairsAlgorithms();      // all_pairs.cpp: Floyd-Warshall, Johnson
std::vector<GraphAlgorithm> spanningTreeAlgorithms();  // spanning_trees.cpp: Prim, Kruskal, Boruvka
std::vector<GraphAlgorithm> directedGraphAlgorithms(); // directed.cpp: topological sort, Tarjan SCC
std::vector<GraphAlgorithm> connectivityAlgorithms();  // connectivity.cpp: Kosaraju, cut vertices, bridges
std::vector<GraphAlgorithm> eulerAlgorithms();         // euler.cpp: Hierholzer
std::vector<GraphAlgorithm> colouringAlgorithms();     // colouring.cpp: greedy, DSatur, bipartiteness check
std::vector<GraphAlgorithm> tspAlgorithms();           // tsp.cpp: nearest neighbour, 2-opt
std::vector<GraphAlgorithm> flowAlgorithms();          // flow.cpp: Edmonds-Karp, Dinic, Hopcroft-Karp

// The edges at a node in both directions, in edge order: for algorithms that treat every edge as
// undirected (on a directed graph, A -> B and B -> A are then two parallel edges)
void incidentArcs(const Graph& g, int node, std::vector<Arc>& out);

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
