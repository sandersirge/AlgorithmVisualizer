#include "core/structure_state.hpp"

#include <algorithm>
#include <utility>

namespace {

constexpr int MARK_KINDS = 8;

int packedMark(const StructureState& state, StructMarkKind kind) {
	return static_cast<int>(state.ops.size()) * MARK_KINDS + static_cast<int>(kind);
}

StructMarkKind visible(const StructureState& state, int packed) {
	if (packed / MARK_KINDS != static_cast<int>(state.ops.size())) {
		return StructMarkKind::None;
	}
	return static_cast<StructMarkKind>(packed % MARK_KINDS);
}

// The mark of the item an event names: node a (b = -1) or cell a of array b
int& markRef(StructureState& state, const Event& event) {
	if (event.b < 0) {
		return state.nodes[static_cast<size_t>(event.a)].mark;
	}
	return state.cellMarks[static_cast<size_t>(event.b)][static_cast<size_t>(event.a)];
}

void resizeArray(StructureState& state, int array, long long size, long long fill) {
	auto a = static_cast<size_t>(array);
	state.arrays[a].resize(static_cast<size_t>(size), fill);
	state.cellMarks[a].resize(static_cast<size_t>(size), 0);
}

} // namespace

StructMarkKind StructureState::markOf(int node) const {
	return visible(*this, nodes[static_cast<size_t>(node)].mark);
}

StructMarkKind StructureState::cellMarkOf(int array, int cell) const {
	return visible(*this, cellMarks[static_cast<size_t>(array)][static_cast<size_t>(cell)]);
}

int StructureState::liveNodes() const {
	return static_cast<int>(std::ranges::count_if(nodes, [](const StructNode& n) { return n.alive; }));
}

void apply(StructureState& state, const Event& event) {
	switch (event.type) {
	case EventType::StructOp:
		state.ops.push_back({static_cast<StructOpKind>(event.a), event.value, event.b});
		break;
	case EventType::StructNew: {
		StructNode node;
		node.key = event.value;
		state.nodes.push_back(node);
		break;
	}
	case EventType::StructFree:
		state.nodes[static_cast<size_t>(event.a)].alive = false;
		break;
	case EventType::StructKey:
		state.nodes[static_cast<size_t>(event.a)].key = event.value;
		state.writes++;
		break;
	case EventType::StructLink:
		if (event.a < 0) {
			state.root = event.c;
		} else {
			state.nodes[static_cast<size_t>(event.a)].link[static_cast<size_t>(event.b)] = event.c;
		}
		state.writes++;
		break;
	case EventType::StructInfo: {
		StructNode& node = state.nodes[static_cast<size_t>(event.a)];
		(event.b == HEIGHT_LABEL ? node.height : node.colour) = static_cast<int>(event.value);
		state.writes++;
		break;
	}
	case EventType::StructCell:
		state.arrays[static_cast<size_t>(event.b)][static_cast<size_t>(event.a)] = event.value;
		state.writes++;
		break;
	case EventType::StructResize:
		resizeArray(state, event.a, event.value, event.c);
		break;
	case EventType::StructCompare: {
		int& mark = markRef(state, event);
		if (visible(state, mark) == StructMarkKind::None) {
			mark = packedMark(state, StructMarkKind::Path);
		}
		state.comparisons++;
		break;
	}
	case EventType::StructMark: {
		auto kind = static_cast<StructMarkKind>(event.value);
		markRef(state, event) = packedMark(state, kind);
		state.rotations += kind == StructMarkKind::Pivot;
		break;
	}
	default:
		break;
	}
}

void undo(StructureState& state, const Event& event) {
	switch (event.type) {
	case EventType::StructOp:
		state.ops.pop_back();
		break;
	case EventType::StructNew:
		state.nodes.pop_back();
		break;
	case EventType::StructFree:
		state.nodes[static_cast<size_t>(event.a)].alive = true;
		break;
	case EventType::StructKey:
		state.nodes[static_cast<size_t>(event.a)].key = event.old;
		state.writes--;
		break;
	case EventType::StructLink:
		if (event.a < 0) {
			state.root = static_cast<int>(event.old);
		} else {
			state.nodes[static_cast<size_t>(event.a)].link[static_cast<size_t>(event.b)] =
			    static_cast<int>(event.old);
		}
		state.writes--;
		break;
	case EventType::StructInfo: {
		StructNode& node = state.nodes[static_cast<size_t>(event.a)];
		(event.b == HEIGHT_LABEL ? node.height : node.colour) = static_cast<int>(event.old);
		state.writes--;
		break;
	}
	case EventType::StructCell:
		state.arrays[static_cast<size_t>(event.b)][static_cast<size_t>(event.a)] = event.old;
		state.writes--;
		break;
	case EventType::StructResize:
		// Cells that come back were empty when the array shrank (the runs clear them first)
		resizeArray(state, event.a, event.old, EMPTY_CELL);
		break;
	case EventType::StructCompare:
		markRef(state, event) = event.c;
		state.comparisons--;
		break;
	case EventType::StructMark:
		markRef(state, event) = static_cast<int>(event.old);
		state.rotations -= static_cast<StructMarkKind>(event.value) == StructMarkKind::Pivot;
		break;
	default:
		break;
	}
}

// Layouts ----------------------------------------------------------------------------------------

std::vector<TreeSpot> binaryTreeLayout(const StructureState& state) {
	std::vector<TreeSpot> spots;
	std::size_t n = state.nodes.size();
	std::vector<bool> placed(n, false);
	// In-order walk from a root with an explicit stack of (node, depth, parent)
	auto walk = [&](int root) {
		struct Item {
			int node;
			int depth;
			int parent;
		};
		std::vector<Item> stack;
		Item next{root, 0, -1};
		while ((next.node >= 0 || !stack.empty()) && spots.size() < n) {
			while (next.node >= 0 && !placed[static_cast<size_t>(next.node)]) {
				placed[static_cast<size_t>(next.node)] = true; // also guards against a broken tree
				stack.push_back(next);
				next = {state.node(next.node).link[0], next.depth + 1, next.node};
			}
			if (stack.empty()) {
				break;
			}
			Item top = stack.back();
			stack.pop_back();
			spots.push_back({top.node, top.parent, static_cast<double>(spots.size()), top.depth});
			next = {state.node(top.node).link[1], top.depth + 1, top.node};
		}
	};
	if (state.root >= 0) {
		walk(state.root);
	}
	// Live nodes cut off in the middle of a step (a rotation, a delete) stand to the right as their own
	// trees, so they do not vanish and come back
	std::vector<bool> isChild(n, false);
	for (const StructNode& node : state.nodes) {
		for (int child : {node.link[0], node.link[1]}) {
			if (node.alive && child >= 0) {
				isChild[static_cast<size_t>(child)] = true;
			}
		}
	}
	for (std::size_t id = 0; id < n; id++) {
		if (state.nodes[id].alive && !placed[id] && !isChild[id]) {
			walk(static_cast<int>(id));
		}
	}
	return spots;
}

std::vector<TreeSpot> heapLayout(const StructureState& state) {
	int n = state.arraySize(0);
	std::vector<TreeSpot> spots;
	std::vector<std::pair<int, int>> stack;
	int i = n > 0 ? 0 : -1;
	int depth = 0;
	while (i >= 0 || !stack.empty()) {
		while (i >= 0) {
			stack.emplace_back(i, depth);
			i = 2 * i + 1 < n ? 2 * i + 1 : -1;
			depth++;
		}
		auto [top, level] = stack.back();
		stack.pop_back();
		spots.push_back({top, top == 0 ? -1 : (top - 1) / 2, static_cast<double>(spots.size()), level});
		i = 2 * top + 2 < n ? 2 * top + 2 : -1;
		depth = level + 1;
	}
	return spots;
}

std::vector<TreeSpot> forestLayout(const StructureState& state) {
	const std::vector<long long>& parent = state.arrays[0];
	int n = static_cast<int>(parent.size());
	std::vector<std::vector<int>> children(static_cast<size_t>(n));
	std::vector<int> roots;
	for (int i = 0; i < n; i++) {
		long long p = parent[static_cast<size_t>(i)];
		if (p == i) {
			roots.push_back(i);
		} else if (p >= 0 && p < n) {
			children[static_cast<size_t>(p)].push_back(i);
		}
	}
	std::vector<TreeSpot> spots;
	double nextLeaf = 0;
	// Post-order with an explicit stack: (item, depth, children done)
	struct Item {
		int id;
		int depth;
		std::size_t next;
	};
	std::vector<double> x(static_cast<size_t>(n), 0);
	for (int root : roots) {
		std::vector<Item> stack{{root, 0, 0}};
		while (!stack.empty() && spots.size() <= static_cast<std::size_t>(n)) {
			Item& top = stack.back();
			const std::vector<int>& kids = children[static_cast<size_t>(top.id)];
			if (top.next < kids.size() && static_cast<int>(stack.size()) <= n) {
				int child = kids[top.next++];
				stack.push_back({child, top.depth + 1, 0});
				continue;
			}
			double at =
			    kids.empty()
			        ? nextLeaf++
			        : (x[static_cast<size_t>(kids.front())] + x[static_cast<size_t>(kids.back())]) / 2;
			x[static_cast<size_t>(top.id)] = at;
			spots.push_back({top.id,
			                 top.id == root ? -1 : static_cast<int>(parent[static_cast<size_t>(top.id)]), at,
			                 top.depth});
			stack.pop_back();
		}
	}
	return spots;
}

// Tracer -----------------------------------------------------------------------------------------

Event StructureTracer::record(Event event) {
	apply(state_, event);
	return event;
}

Event StructureTracer::op(StructOpKind kind, long long value, int b, int line) {
	return record({.type = EventType::StructOp,
	               .begins = true,
	               .line = toLine(line),
	               .a = static_cast<int>(kind),
	               .b = b,
	               .value = value});
}

Event StructureTracer::newNode(long long key, int line) {
	return record({.type = EventType::StructNew, .line = toLine(line), .a = nodeCount(), .value = key});
}

Event StructureTracer::freeNode(int node, int line) {
	return record({.type = EventType::StructFree, .line = toLine(line), .a = node, .value = key(node)});
}

Event StructureTracer::setKey(int node, long long key, int line) {
	return record({.type = EventType::StructKey,
	               .line = toLine(line),
	               .a = node,
	               .value = key,
	               .old = state_.node(node).key});
}

Event StructureTracer::setLink(int node, StructLinkKind kind, int target, int line) {
	return record({.type = EventType::StructLink,
	               .line = toLine(line),
	               .a = node,
	               .b = static_cast<int>(kind),
	               .c = target,
	               .old = link(node, kind)});
}

Event StructureTracer::setRoot(int target, int line) {
	return record(
	    {.type = EventType::StructLink, .line = toLine(line), .a = -1, .b = 0, .c = target, .old = root()});
}

Event StructureTracer::setInfo(int node, int label, int value, int line) {
	const StructNode& n = state_.node(node);
	return record({.type = EventType::StructInfo,
	               .line = toLine(line),
	               .a = node,
	               .b = label,
	               .value = value,
	               .old = label == HEIGHT_LABEL ? n.height : n.colour});
}

Event StructureTracer::setCell(int array, int index, long long value, int line, int from, int swapHalf) {
	return record({.type = EventType::StructCell,
	               .flags = static_cast<std::uint8_t>(swapHalf),
	               .line = toLine(line),
	               .a = index,
	               .b = array,
	               .c = from,
	               .value = value,
	               .old = cell(array, index)});
}

Event StructureTracer::resize(int array, int size, long long fill, int line) {
	return record({.type = EventType::StructResize,
	               .line = toLine(line),
	               .a = array,
	               .c = static_cast<int>(fill),
	               .value = size,
	               .old = arraySize(array)});
}

Event StructureTracer::compareNode(long long key, int node, int line) {
	long long there = this->key(node);
	return record({.type = EventType::StructCompare,
	               .line = toLine(line),
	               .a = node,
	               .b = -1,
	               .c = state_.node(node).mark,
	               .value = key,
	               .old = (key > there) - (key < there)});
}

Event StructureTracer::compareCell(long long key, int array, int index, int line) {
	long long there = cell(array, index);
	return record({.type = EventType::StructCompare,
	               .line = toLine(line),
	               .a = index,
	               .b = array,
	               .c = state_.cellMarks[static_cast<size_t>(array)][static_cast<size_t>(index)],
	               .value = key,
	               .old = (key > there) - (key < there)});
}

Event StructureTracer::mark(int node, StructMarkKind kind, int line) {
	return record({.type = EventType::StructMark,
	               .line = toLine(line),
	               .a = node,
	               .b = -1,
	               .value = static_cast<long long>(kind),
	               .old = state_.node(node).mark});
}

Event StructureTracer::markCell(int array, int index, StructMarkKind kind, int line) {
	return record({.type = EventType::StructMark,
	               .line = toLine(line),
	               .a = index,
	               .b = array,
	               .value = static_cast<long long>(kind),
	               .old = state_.cellMarks[static_cast<size_t>(array)][static_cast<size_t>(index)]});
}

Event StructureTracer::message(std::string text, int line) {
	messages_.push_back(std::move(text));
	return record(
	    {.type = EventType::Message, .line = toLine(line), .a = static_cast<int>(messages_.size()) - 1});
}
