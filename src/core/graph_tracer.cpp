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
	               .line = toLine(line),
	               .a = node,
	               .b = parent,
	               .c = state_.parent[i],
	               .value = distance,
	               .old = state_.distance[i]});
}

Event GraphTracer::mark(int node, NodeMark mark, int line) {
	return record({.type = EventType::Mark,
	               .line = toLine(line),
	               .a = node,
	               .value = static_cast<long long>(mark),
	               .old = static_cast<long long>(state_.marks[static_cast<size_t>(node)])});
}

Event GraphTracer::markEdge(int edge, EdgeMark mark, int line) {
	return record({.type = EventType::EdgeMark,
	               .line = toLine(line),
	               .a = edge,
	               .value = static_cast<long long>(mark),
	               .old = static_cast<long long>(state_.edgeMarks[static_cast<size_t>(edge)])});
}

Event GraphTracer::setMatrix(int row, int column, long long value, int next, int line) {
	int oldNext = state_.nextAt(row, column);
	return record({.type = EventType::MatrixSet,
	               .flags = static_cast<std::uint8_t>(oldNext + 1),
	               .line = toLine(line),
	               .a = row,
	               .b = column,
	               .c = next,
	               .value = value,
	               .old = state_.matrixAt(row, column)});
}

Event GraphTracer::label(int node, long long value, int line) {
	return record({.type = EventType::NodeLabel,
	               .line = toLine(line),
	               .a = node,
	               .value = value,
	               .old = state_.label[static_cast<size_t>(node)]});
}

Event GraphTracer::edgeLabel(int edge, long long value, int line) {
	return record({.type = EventType::EdgeLabel,
	               .line = toLine(line),
	               .a = edge,
	               .value = value,
	               .old = state_.edgeLabel[static_cast<size_t>(edge)]});
}

Event GraphTracer::group(int node, int group, int line) {
	return record({.type = EventType::NodeGroup,
	               .line = toLine(line),
	               .a = node,
	               .value = group,
	               .old = state_.group[static_cast<size_t>(node)]});
}

Event GraphTracer::message(std::string text, int line) {
	messages_.push_back(std::move(text));
	return record(
	    {.type = EventType::Message, .line = toLine(line), .a = static_cast<int>(messages_.size()) - 1});
}

Event GraphTracer::call(int kind, int a, int b, int c, int line) {
	return record(callEvent({.kind = kind, .args = {a, b, c}}, line));
}

Event GraphTracer::ret(int line) {
	return record(returnEvent(state_.frames.back(), line));
}
