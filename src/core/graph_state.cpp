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

size_t cellIndex(const GraphState& state, const Event& event) {
	return static_cast<size_t>(event.a) * static_cast<size_t>(state.matrixSize) +
	       static_cast<size_t>(event.b);
}

} // namespace

GraphState GraphState::initial(int nodes, int edges, bool matrix) {
	GraphState state;
	auto n = static_cast<size_t>(nodes);
	state.marks.assign(n, NodeMark::Unseen);
	state.distance.assign(n, INF_DISTANCE);
	state.parent.assign(n, -1);
	state.label.assign(n, NO_LABEL);
	state.group.assign(n, -1);
	state.edgeMarks.assign(static_cast<size_t>(edges), EdgeMark::None);
	state.edgeLabel.assign(static_cast<size_t>(edges), NO_LABEL);
	if (matrix) {
		state.matrixSize = nodes;
		state.matrix.assign(n * n, INF_DISTANCE);
		state.next.assign(n * n, -1);
	}
	return state;
}

void apply(GraphState& state, const Event& event) {
	auto i = static_cast<size_t>(event.a);
	switch (event.type) {
	case EventType::Reach:
		state.marks[i] = newMarkOf(event);
		state.distance[i] = event.value;
		state.parent[i] = event.b;
		state.reached++;
		break;
	case EventType::Mark: {
		auto mark = static_cast<NodeMark>(event.value);
		state.marks[i] = mark;
		state.visited += countsAsVisited(mark);
		break;
	}
	case EventType::EdgeMark:
		state.edgeMarks[i] = static_cast<EdgeMark>(event.value);
		state.accepted += static_cast<EdgeMark>(event.value) == EdgeMark::Tree;
		break;
	case EventType::MatrixSet:
		state.matrix[cellIndex(state, event)] = event.value;
		state.next[cellIndex(state, event)] = event.c;
		state.matrixWrites++;
		break;
	case EventType::NodeLabel:
		state.label[i] = event.value;
		break;
	case EventType::EdgeLabel:
		state.edgeLabel[i] = event.value;
		break;
	case EventType::NodeGroup:
		state.group[i] = static_cast<int>(event.value);
		break;
	case EventType::CellWeight:
		state.cells[i] = static_cast<std::uint8_t>(event.value);
		break;
	case EventType::Call:
	case EventType::Return:
		applyFrame(state.frames, state.calls, event);
		break;
	default:
		break;
	}
}

void undo(GraphState& state, const Event& event) {
	auto i = static_cast<size_t>(event.a);
	switch (event.type) {
	case EventType::Reach:
		state.marks[i] = oldMarkOf(event);
		state.distance[i] = event.old;
		state.parent[i] = event.c;
		state.reached--;
		break;
	case EventType::Mark:
		state.marks[i] = static_cast<NodeMark>(event.old);
		state.visited -= countsAsVisited(static_cast<NodeMark>(event.value));
		break;
	case EventType::EdgeMark:
		state.edgeMarks[i] = static_cast<EdgeMark>(event.old);
		state.accepted -= static_cast<EdgeMark>(event.value) == EdgeMark::Tree;
		break;
	case EventType::MatrixSet:
		state.matrix[cellIndex(state, event)] = event.old;
		state.next[cellIndex(state, event)] = static_cast<int>(event.flags) - 1;
		state.matrixWrites--;
		break;
	case EventType::NodeLabel:
		state.label[i] = event.old;
		break;
	case EventType::EdgeLabel:
		state.edgeLabel[i] = event.old;
		break;
	case EventType::NodeGroup:
		state.group[i] = static_cast<int>(event.old);
		break;
	case EventType::CellWeight:
		state.cells[i] = static_cast<std::uint8_t>(event.old);
		break;
	case EventType::Call:
	case EventType::Return:
		undoFrame(state.frames, state.calls, event);
		break;
	default:
		break;
	}
}

std::vector<int> matrixPath(const GraphState& state, int from, int to) {
	int n = state.matrixSize;
	if (from < 0 || to < 0 || from >= n || to >= n || state.matrixAt(from, to) >= INF_DISTANCE) {
		return {};
	}
	std::vector<int> path{from};
	for (int at = from; at != to;) {
		at = state.nextAt(at, to);
		if (at < 0 || static_cast<int>(path.size()) > n) {
			return {}; // no hop recorded, or the hops go round in a circle
		}
		path.push_back(at);
	}
	return path;
}
