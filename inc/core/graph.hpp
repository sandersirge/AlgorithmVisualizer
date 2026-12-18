#pragma once

#include "core/search_space.hpp"

#include <cstdint>
#include <string>
#include <string_view>
#include <vector>

struct GraphNode {
	float x; // position in [0, 1] x [0, 1] (the view scales it to the drawing area)
	float y;
	bool operator==(const GraphNode&) const = default;
};

struct GraphEdge {
	int from;
	int to;
	long long weight;
	bool operator==(const GraphEdge&) const = default;
};

// A graph of up to 200 nodes (named A..Z, then AA, AB, ... as spreadsheet columns) with weighted edges,
// directed or undirected. Implements SearchSpace so the path searches of the grid also run on it.
class Graph : public SearchSpace {
public:
	// At most 254: the all-pairs events keep a next hop + 1 in a byte (Event::flags)
	static constexpr int MAX_NODES = 200;

	const std::vector<GraphNode>& nodes() const { return nodes_; }
	const std::vector<GraphEdge>& edges() const { return edges_; }
	int edgeCount() const { return static_cast<int>(edges_.size()); }
	static std::string nodeName(int node);
	// The node of a name (any letter case), or -1: the inverse of nodeName
	static int nodeIndex(std::string_view name);

	bool directed() const { return directed_; }
	void setDirected(bool directed) { directed_ = directed; }

	// Returns the new node, or -1 when the graph is full
	int addNode(float x, float y);
	void moveNode(int node, float x, float y);
	// Removes the node and its edges; later nodes move down by one
	void removeNode(int node);
	// Adds an edge, or changes the weight of an existing edge between the same nodes. Returns its id.
	// Edges from a node to itself are ignored (-1).
	int addEdge(int from, int to, long long weight);
	void setWeight(int edge, long long weight);
	void removeEdge(int edge);
	// The edge from -> to (either direction when undirected), or -1
	int findEdge(int from, int to) const;
	bool hasNegativeWeight() const;
	// Euclidean length of an edge in "distance units" (100 = the width of the view)
	double length(int from, int to) const;

	int start() const { return start_; }
	int goal() const { return goal_; }
	void setStart(int node) { start_ = node; }
	void setGoal(int node) { goal_ = node; }

	// Same nodes (and positions), edges, direction, start and goal
	bool operator==(const Graph& other) const {
		return nodes_ == other.nodes_ && edges_ == other.edges_ && directed_ == other.directed_ &&
		       start_ == other.start_ && goal_ == other.goal_;
	}

	// SearchSpace
	int nodeCount() const override { return static_cast<int>(nodes_.size()); }
	void neighbors(int u, std::vector<Arc>& out) const override;
	void predecessors(int u, std::vector<Arc>& out) const override;
	// floor(straight-line distance * the smallest weight per length of any edge): never more than
	// the real cost, and consistent. 0 when there are negative weights.
	long long heuristic(int u, int goal) const override;

private:
	std::vector<GraphNode> nodes_;
	std::vector<GraphEdge> edges_;
	bool directed_ = false;
	int start_ = 0;
	int goal_ = 0;
};

// Ready-made graphs
enum class GraphPreset {
	Random,        // nodes connected to their nearest neighbours, weights about their length
	Mesh,          // a jittered grid of nodes with random weights
	Dag,           // layers from left to right, edges only to the right (directed)
	NegativeEdges, // directed, some negative weights but no negative cycle
	NegativeCycle, // like NegativeEdges plus one cycle of negative total weight
	TwoParts,      // two separate components
	FlowNetwork,   // directed, layers from the source (left) to the sink (right), weights = capacities
	Bipartite,     // undirected, two columns with edges only between them
	Euler,         // a random closed walk (every edge once): every degree even, or in = out when directed
	// Appended later (the order above keeps the parity fixture's preset numbers)
	LargeRandom, // like Random, with at least LARGE_RANDOM_NODES nodes
	GridMesh,    // a square lattice without jitter, edges to the right and down, random weights
};

// The fewest nodes of the LargeRandom preset
inline constexpr int LARGE_RANDOM_NODES = 60;

inline constexpr GraphPreset ALL_PRESETS[] = {
    GraphPreset::Random,        GraphPreset::Mesh,          GraphPreset::Dag,
    GraphPreset::NegativeEdges, GraphPreset::NegativeCycle, GraphPreset::TwoParts,
    GraphPreset::FlowNetwork,   GraphPreset::Bipartite,     GraphPreset::Euler,
    GraphPreset::LargeRandom,   GraphPreset::GridMesh};

std::string_view presetName(GraphPreset preset);
// directed is used where the preset does not decide it (Dag, the negative presets and the flow network
// are directed, Bipartite is undirected)
Graph makeGraph(GraphPreset preset, int nodes, bool directed, std::uint64_t seed);
