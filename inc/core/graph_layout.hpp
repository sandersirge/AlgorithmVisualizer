#pragma once

#include "core/graph.hpp"

#include <cstdint>
#include <vector>

// Rounds of the force-directed layout
inline constexpr int LAYOUT_ROUNDS = 300;

// A Fruchterman-Reingold layout from the current positions: every pair of nodes pushes apart, every
// edge pulls its ends together, a weak pull keeps separate parts near the middle, and the steps shrink
// each round. The result is scaled to fill the view. Only + - * / and sqrt on doubles, rounded each
// round, so the web version (web/src/app/core/graph-layout.ts) gives the same positions.
std::vector<GraphNode> forceLayout(const Graph& graph);

// Moves every node to its position in `positions` (one per node)
void moveNodes(Graph& graph, const std::vector<GraphNode>& positions);

// Random positions from the seed, then the force-directed layout: for graphs that come without
// positions (an imported edge list)
void scatterAndLayout(Graph& graph, std::uint64_t seed);
