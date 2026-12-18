#pragma once

#include "core/call_stack.hpp"
#include "core/event.hpp"

#include <array>
#include <cstdint>
#include <string>
#include <utility>
#include <vector>

// What the data structures tab draws: nodes with a key, links and labels (search trees, hash chains),
// up to two arrays (a heap, hash slots or buckets, union-find parents and ranks), and the operations
// run so far. Like the other states, the player builds it by applying events and goes back by undoing
// them (see the Struct* events in core/event.hpp).

// What an operation does (StructOp's a)
enum class StructOpKind : std::uint8_t {
	Insert,
	Delete,
	Find,
	ExtractMin, // heap: take out the smallest key
	Build,      // heap: append keys and restore the heap order bottom-up (value = how many)
	Union,      // union-find: union(value, b)
	Create,     // the empty structure is made (hash table: value = buckets; union-find: value = sets)
};

// Which link of a node StructLink sets (hash chains use Left as "next")
enum class StructLinkKind : std::uint8_t { Left, Right, Parent };

// How an item is highlighted during the current operation (StructMark, StructCompare)
enum class StructMarkKind : std::uint8_t {
	None,
	Path,  // looked at on the way (compared, probed, walked past)
	Found, // the item the operation is after
	Focus, // being worked on (the new node, the ancestor being checked)
	Pivot, // a rotation turns around this node
};

inline constexpr long long EMPTY_CELL = -1; // an unused cell (hash slot, bucket without a chain)
inline constexpr long long TOMBSTONE = -2;  // open addressing: a deleted key's slot
inline constexpr int BLACK = 0;             // red-black colours (StructInfo label 1)
inline constexpr int RED = 1;
inline constexpr int HEIGHT_LABEL = 0;
inline constexpr int COLOUR_LABEL = 1;

struct StructNode {
	long long key = 0;
	std::array<int, 3> link{-1, -1, -1}; // by StructLinkKind
	int height = 1;
	int colour = RED;
	bool alive = true;
	int mark = 0; // packed: operation number * 8 + StructMarkKind (marks of earlier operations are gone)

	bool operator==(const StructNode&) const = default;
};

struct StructOperation {
	StructOpKind kind = StructOpKind::Insert;
	long long value = 0;
	int b = -1;

	bool operator==(const StructOperation&) const = default;
};

struct StructureState {
	std::vector<StructNode> nodes; // by id; removed nodes stay (not alive) so ids never change
	int root = -1;
	std::array<std::vector<long long>, 2> arrays;
	std::array<std::vector<int>, 2> cellMarks; // packed like StructNode::mark
	std::vector<StructOperation> ops;          // the operations started so far
	std::vector<Frame> frames;                 // unused (no call stack), the tabs expect it

	long long comparisons = 0;
	long long writes = 0;    // key, link, label and cell changes
	long long rotations = 0; // Pivot marks

	// The highlight of a node or cell in the current operation
	StructMarkKind markOf(int node) const;
	StructMarkKind cellMarkOf(int array, int cell) const;
	int liveNodes() const;
	const StructNode& node(int id) const { return nodes[static_cast<size_t>(id)]; }
	long long cell(int array, int index) const {
		return arrays[static_cast<size_t>(array)][static_cast<size_t>(index)];
	}
	int arraySize(int array) const { return static_cast<int>(arrays[static_cast<size_t>(array)].size()); }

	bool operator==(const StructureState&) const = default;
};

void apply(StructureState& state, const Event& event);
void undo(StructureState& state, const Event& event);

// Where the tree views put an item: x in slots of one node width (from 0), depth in levels. id is a
// node id (search trees) or a cell index (heap, union-find); parent = -1 at a root.
struct TreeSpot {
	int id = -1;
	int parent = -1;
	double x = 0;
	int depth = 0;
};
// A search tree from its root: x = in-order position
std::vector<TreeSpot> binaryTreeLayout(const StructureState& state);
// The heap in array 0 as a complete binary tree (children of i: 2i + 1, 2i + 2), x in order
std::vector<TreeSpot> heapLayout(const StructureState& state);
// The union-find forest of the parent array 0: leaves side by side, a parent above the middle of its
// children; trees by root index
std::vector<TreeSpot> forestLayout(const StructureState& state);

// Builds the events of a data structure run. Like GraphTracer, every method applies its event to the
// tracer's own state (so the run can read the structure as it is) and returns it to be co_yielded.
class StructureTracer {
public:
	const StructureState& state() const { return state_; }
	int root() const { return state_.root; }
	long long key(int node) const { return state_.node(node).key; }
	int link(int node, StructLinkKind kind) const {
		return node < 0 ? -1 : state_.node(node).link[static_cast<size_t>(kind)];
	}
	int left(int node) const { return link(node, StructLinkKind::Left); }
	int right(int node) const { return link(node, StructLinkKind::Right); }
	int parent(int node) const { return link(node, StructLinkKind::Parent); }
	// Height 0 and black for the empty subtree (-1)
	int height(int node) const { return node < 0 ? 0 : state_.node(node).height; }
	int colour(int node) const { return node < 0 ? BLACK : state_.node(node).colour; }
	long long cell(int array, int index) const { return state_.cell(array, index); }
	int arraySize(int array) const { return state_.arraySize(array); }
	int nodeCount() const { return static_cast<int>(state_.nodes.size()); }

	// A new operation starts (always the start of a coarse step)
	Event op(StructOpKind kind, long long value, int b, int line);
	// The node gets the next id, nodeCount() before the call
	Event newNode(long long key, int line);
	Event freeNode(int node, int line);
	Event setKey(int node, long long key, int line);
	Event setLink(int node, StructLinkKind kind, int target, int line);
	Event setRoot(int target, int line);
	Event setInfo(int node, int label, int value, int line);
	// from = the cell the value is copied from (-1 = none); swapHalf = 1 or 2 in a swap, else 0
	Event setCell(int array, int index, long long value, int line, int from = -1, int swapHalf = 0);
	Event resize(int array, int size, long long fill, int line);
	Event compareNode(long long key, int node, int line);
	Event compareCell(long long key, int array, int index, int line);
	Event mark(int node, StructMarkKind kind, int line);
	Event markCell(int array, int index, StructMarkKind kind, int line);
	Event message(std::string text, int line = -1);

	const std::vector<std::string>& messages() const { return messages_; }

private:
	Event record(Event event);

	StructureState state_;
	std::vector<std::string> messages_;
};
