#pragma once

#include "core/event.hpp"
#include "core/graph_state.hpp"

#include <string>
#include <utility>
#include <vector>

// The search data of a graph algorithm (marks, distances, parents). Like SortTracer, every method
// changes the tracer's own copy and returns the event for the algorithm to co_yield:
//
//     co_yield t.reach(v, u, t.distanceOf(u) + cost, LINE_RELAX);
//
// When the algorithm finds a path it stores it with setPath(), so the tests can check it.
class GraphTracer {
public:
	explicit GraphTracer(int nodes);

	int nodeCount() const { return static_cast<int>(marks_.size()); }
	NodeMark markOf(int node) const { return marks_[static_cast<size_t>(node)]; }
	long long distanceOf(int node) const { return distance_[static_cast<size_t>(node)]; }
	int parentOf(int node) const { return parent_[static_cast<size_t>(node)]; }

	// The node was found (again) with a distance and a parent, and gets the given mark
	Event reach(int node, int parent, long long distance, int line, NodeMark mark = NodeMark::Frontier);
	Event mark(int node, NodeMark mark, int line);
	Event message(std::string text, int line = -1);

	// The nodes from start to goal; empty = no path found
	void setPath(std::vector<int> nodes) { path_ = std::move(nodes); }
	const std::vector<int>& path() const { return path_; }
	const std::vector<std::string>& messages() const { return messages_; }

private:
	std::vector<NodeMark> marks_;
	std::vector<long long> distance_;
	std::vector<int> parent_;
	std::vector<int> path_;
	std::vector<std::string> messages_;
};
