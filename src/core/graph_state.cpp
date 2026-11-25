#include "core/graph_state.hpp"

namespace {

bool countsAsVisited(NodeMark mark) {
	return mark == NodeMark::Visited || mark == NodeMark::VisitedB;
}

NodeMark oldMarkOf(const Event& event) {
	return static_cast<NodeMark>(event.flags & 0x0F);
}

NodeMark newMarkOf(const Event& event) {
	return static_cast<NodeMark>(event.flags >> 4);
}

} // namespace

GraphState GraphState::initial(int nodes) {
	GraphState state;
	auto n = static_cast<size_t>(nodes);
	state.marks.assign(n, NodeMark::Unseen);
	state.distance.assign(n, INF_DISTANCE);
	state.parent.assign(n, -1);
	return state;
}

void apply(GraphState& state, const Event& event) {
	auto node = static_cast<size_t>(event.a);
	switch (event.type) {
	case EventType::Reach:
		state.marks[node] = newMarkOf(event);
		state.distance[node] = event.value;
		state.parent[node] = event.b;
		state.reached++;
		break;
	case EventType::Mark: {
		auto mark = static_cast<NodeMark>(event.value);
		state.marks[node] = mark;
		state.visited += countsAsVisited(mark);
		break;
	}
	default:
		break;
	}
}

void undo(GraphState& state, const Event& event) {
	auto node = static_cast<size_t>(event.a);
	switch (event.type) {
	case EventType::Reach:
		state.marks[node] = oldMarkOf(event);
		state.distance[node] = event.old;
		state.parent[node] = event.c;
		state.reached--;
		break;
	case EventType::Mark:
		state.marks[node] = static_cast<NodeMark>(event.old);
		state.visited -= countsAsVisited(static_cast<NodeMark>(event.value));
		break;
	default:
		break;
	}
}
