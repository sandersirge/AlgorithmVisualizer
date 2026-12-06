#include "core/graph_tracer.hpp"

#include <utility>

GraphTracer::GraphTracer(int nodes, int edges, bool matrix)
    : state_(GraphState::initial(nodes, edges, matrix)) {
}

Event GraphTracer::record(Event event) {
	apply(state_, event);
	event.begins = std::exchange(beginNext_, false);
	return event;
}

Event GraphTracer::reach(int node, int parent, long long distance, int line, NodeMark mark) {
	auto i = static_cast<size_t>(node);
	auto marks =
	    static_cast<std::uint8_t>(static_cast<unsigned>(state_.marks[i]) | static_cast<unsigned>(mark) << 4);
	return record({.type = EventType::Reach,
	               .flags = marks,
	               .a = node,
	               .b = parent,
	               .line = line,
	               .value = distance,
	               .old = state_.distance[i],
	               .c = state_.parent[i]});
}

Event GraphTracer::mark(int node, NodeMark mark, int line) {
	return record({.type = EventType::Mark,
	               .a = node,
	               .line = line,
	               .value = static_cast<long long>(mark),
	               .old = static_cast<long long>(state_.marks[static_cast<size_t>(node)])});
}

Event GraphTracer::markEdge(int edge, EdgeMark mark, int line) {
	return record({.type = EventType::EdgeMark,
	               .a = edge,
	               .line = line,
	               .value = static_cast<long long>(mark),
	               .old = static_cast<long long>(state_.edgeMarks[static_cast<size_t>(edge)])});
}

Event GraphTracer::setMatrix(int row, int column, long long value, int next, int line) {
	int oldNext = state_.nextAt(row, column);
	return record({.type = EventType::MatrixSet,
	               .flags = static_cast<std::uint8_t>(oldNext + 1),
	               .a = row,
	               .b = column,
	               .line = line,
	               .value = value,
	               .old = state_.matrixAt(row, column),
	               .c = next});
}

Event GraphTracer::label(int node, long long value, int line) {
	return record({.type = EventType::NodeLabel,
	               .a = node,
	               .line = line,
	               .value = value,
	               .old = state_.label[static_cast<size_t>(node)]});
}

Event GraphTracer::group(int node, int group, int line) {
	return record({.type = EventType::NodeGroup,
	               .a = node,
	               .line = line,
	               .value = group,
	               .old = state_.group[static_cast<size_t>(node)]});
}

Event GraphTracer::message(std::string text, int line) {
	messages_.push_back(std::move(text));
	return record({.type = EventType::Message, .a = static_cast<int>(messages_.size()) - 1, .line = line});
}
