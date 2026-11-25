#include "core/graph_tracer.hpp"

#include <utility>

GraphTracer::GraphTracer(int nodes) {
	GraphState state = GraphState::initial(nodes);
	marks_ = std::move(state.marks);
	distance_ = std::move(state.distance);
	parent_ = std::move(state.parent);
}

Event GraphTracer::reach(int node, int parent, long long distance, int line, NodeMark mark) {
	auto i = static_cast<size_t>(node);
	auto marks =
	    static_cast<std::uint8_t>(static_cast<unsigned>(marks_[i]) | static_cast<unsigned>(mark) << 4);
	Event event{.type = EventType::Reach,
	            .flags = marks,
	            .a = node,
	            .b = parent,
	            .line = line,
	            .value = distance,
	            .old = distance_[i],
	            .c = parent_[i]};
	marks_[i] = mark;
	distance_[i] = distance;
	parent_[i] = parent;
	return event;
}

Event GraphTracer::mark(int node, NodeMark mark, int line) {
	auto old = std::exchange(marks_[static_cast<size_t>(node)], mark);
	return {.type = EventType::Mark,
	        .a = node,
	        .line = line,
	        .value = static_cast<long long>(mark),
	        .old = static_cast<long long>(old)};
}

Event GraphTracer::message(std::string text, int line) {
	messages_.push_back(std::move(text));
	return {.type = EventType::Message, .a = static_cast<int>(messages_.size()) - 1, .line = line};
}
