#pragma once

#include <cstdint>

// One step of an algorithm. Algorithms are coroutines that co_yield events; the player applies
// them to a visual state one by one and can undo them again, so every event that changes the
// state also stores what it overwrote (the "old" field).
enum class EventType : std::uint8_t {
	// Sorting
	Compare,    // a and b were compared (see the Operand flags); value = sign of a - b (-1, 0, 1)
	Swap,       // values[a] <-> values[b]
	Set,        // values[a] = value (old = previous value; b = aux index it came from, or -1)
	AuxSet,     // aux[a] = value (old = previous value; b = values index it came from, or -1)
	CountSet,   // counts[a] = value (old = previous; b = element read or -1): counting, radix, bucket
	MarkSorted, // a is in its final place (old = previous mark)
	Pivot,      // the pivot is now index a (-1 = none; old = previous pivot)
	Range,      // the algorithm works on [a, b] (-1 = whole array; old = previous range, packed)
	// Graphs and grids (see GraphState)
	Reach,     // node a reached from parent b with distance value; flags = old mark | new mark << 4,
	           // old = previous distance, c = previous parent
	Mark,      // node a gets mark value (NodeMark); old = previous mark
	EdgeMark,  // edge a gets mark value (EdgeMark); old = previous mark
	MatrixSet, // distance matrix [a][b] = value, next hop [a][b] = c; old = previous value,
	           // flags = previous next hop + 1 (all-pairs algorithms; a byte: graphs have at most 200 nodes)
	NodeLabel, // node a shows the number value (in-degree, low-link, potential); old = previous
	NodeGroup, // node a belongs to group value (component colour); old = previous group
	// Any algorithm
	Call,    // a recursive call starts: push frame {kind = value, args = a, b, c} (see call_stack.hpp)
	Return,  // the top frame returns: pop it (the event repeats the frame, for undo)
	Message, // a = index into the tracer's message list (shown in the info panel)
	// Graphs, appended later
	EdgeLabel, // edge a shows the number value (the flow through it); old = previous
	// Maze generation, appended later
	CellWeight, // grid cell a gets weight value (0 = wall); old = previous weight (see core/mazes.hpp)
	// Data structures, appended later (see core/structure_state.hpp)
	StructOp,      // an operation starts: a = StructOpKind, value = key (or count), b = second argument
	StructNew,     // node a (always the next id) is created with key value, height 1, red
	StructFree,    // node a is removed (nothing links to it any more); value = its key
	StructKey,     // node a's key = value; old = previous
	StructLink,    // node a's link b (StructLinkKind) = c; a = -1: the root; old = previous
	StructInfo,    // node a's label b (0 height, 1 colour) = value; old = previous
	StructCell,    // cell a of array b = value; old = previous; c = the cell the value came from or -1;
	               // flags = 1 / 2 for the first / second half of a swap
	StructResize,  // array a has value cells now (new cells = c); old = previous size
	StructCompare, // key value compared with node a (b = -1) or cell a of array b; old = sign of value
	               // minus the key there; c = the item's previous mark (a compare marks it Path)
	StructMark,    // node a (b = -1) or cell a of array b gets mark value (StructMark); old = previous
};

// Flags for Compare: which array each side refers to (sorting)
namespace operand {
inline constexpr std::uint8_t AUX_A = 1;   // a is an index into aux, not values
inline constexpr std::uint8_t AUX_B = 2;   // b is an index into aux
inline constexpr std::uint8_t CONST_B = 4; // b is not an index: the compared value is in "old"
} // namespace operand

// 32 bytes, laid out so no padding is needed: a run of two million steps takes 64 MB of history.
struct Event {
	EventType type = EventType::Message;
	std::uint8_t flags = 0;
	// The first event of a larger step (a pass, a merge, a partition, a node expansion): the player's
	// coarse steps go from one of these to the next. Set by the tracers' beginStep().
	bool begins = false;
	std::int8_t line = -1; // pseudocode line to highlight (0-based), -1 = none; see toLine()
	int a = -1;
	int b = -1;
	int c = -1; // a third index when a and b are not enough (Reach: the previous parent)
	long long value = 0;
	long long old = 0;
};
static_assert(sizeof(Event) == 32, "Event should stay 32 bytes (the player keeps millions of them)");

// A pseudocode line index as stored in an Event (pseudocode has far fewer than 128 lines)
constexpr std::int8_t toLine(int line) {
	return static_cast<std::int8_t>(line);
}

// Two ints in one long long (for undoing a Range event)
constexpr long long packPair(int first, int second) {
	return static_cast<long long>((static_cast<unsigned long long>(static_cast<unsigned>(first)) << 32) |
	                              static_cast<unsigned>(second));
}
constexpr int pairFirst(long long packed) {
	return static_cast<int>(static_cast<unsigned>(static_cast<unsigned long long>(packed) >> 32));
}
constexpr int pairSecond(long long packed) {
	return static_cast<int>(static_cast<unsigned>(static_cast<unsigned long long>(packed) & 0xffffffffULL));
}
