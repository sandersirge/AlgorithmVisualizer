#pragma once

#include "core/event.hpp"
#include "core/graph_state.hpp"

#include <string>
#include <utility>
#include <vector>

// The data of a graph algorithm. Like SortTracer, every method changes the tracer's own state and
// returns the event for the algorithm to co_yield:
//
//     co_yield t.reach(v, u, t.distanceOf(u) + cost, LINE_RELAX);
//
// The tracer keeps a GraphState and applies each event it creates, so after a run its state()
// equals what replaying all events gives. Results that are not drawn (the path, the topological
// order, whether a negative cycle was found) are stored for the tests.
class GraphTracer {
public:
	explicit GraphTracer(int nodes, int edges = 0, bool matrix = false);

	int nodeCount() const { return static_cast<int>(state_.marks.size()); }
	const GraphState& state() const { return state_; }
	NodeMark markOf(int node) const { return state_.marks[static_cast<size_t>(node)]; }
	long long distanceOf(int node) const { return state_.distance[static_cast<size_t>(node)]; }
	int parentOf(int node) const { return state_.parent[static_cast<size_t>(node)]; }
	long long labelOf(int node) const { return state_.label[static_cast<size_t>(node)]; }
	int groupOf(int node) const { return state_.group[static_cast<size_t>(node)]; }
	EdgeMark edgeMarkOf(int edge) const { return state_.edgeMarks[static_cast<size_t>(edge)]; }
	long long edgeLabelOf(int edge) const { return state_.edgeLabel[static_cast<size_t>(edge)]; }
	long long matrixAt(int row, int column) const { return state_.matrixAt(row, column); }

	// The node was found (again) with a distance and a parent, and gets the given mark
	Event reach(int node, int parent, long long distance, int line, NodeMark mark = NodeMark::Frontier);
	Event mark(int node, NodeMark mark, int line);
	Event markEdge(int edge, EdgeMark mark, int line);
	// Distance matrix entry and the first step (next hop) of the path it belongs to
	Event setMatrix(int row, int column, long long value, int next, int line);
	Event label(int node, long long value, int line);
	// The number shown on an edge (the flow through it)
	Event edgeLabel(int edge, long long value, int line);
	Event group(int node, int group, int line);
	Event message(std::string text, int line = -1);
	// Recursive calls for the call stack panel (see SortTracer::call); depth() = frames on the stack
	Event call(int kind, int a, int b = -1, int c = -1, int line = -1);
	Event ret(int line = -1);
	int depth() const { return static_cast<int>(state_.frames.size()); }

	// Results for the tests
	// The nodes from start to goal (path searches) or the order found (topological sort); empty = none
	void setPath(std::vector<int> nodes) { path_ = std::move(nodes); }
	const std::vector<int>& path() const { return path_; }
	void setNegativeCycle(bool found) { negativeCycle_ = found; }
	bool negativeCycle() const { return negativeCycle_; }
	const std::vector<std::string>& messages() const { return messages_; }

	// The next event starts a larger step (a node expansion, a round, ...); see Event::begins
	void beginStep() { beginNext_ = true; }

private:
	// Every event leaves through here: applies it to the state and attaches a pending beginStep()
	Event record(Event event);

	GraphState state_;
	bool beginNext_ = false;
	std::vector<int> path_;
	bool negativeCycle_ = false;
	std::vector<std::string> messages_;
};
