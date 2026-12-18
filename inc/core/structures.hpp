#pragma once

#include "core/event.hpp"
#include "core/generator.hpp"
#include "core/structure_state.hpp"

#include <cstdint>
#include <span>
#include <string>
#include <string_view>
#include <vector>

// The data structures tab: each structure runs a list of operations (insert these keys, delete some,
// find one, ...) and yields the events of every step. A run's input is that operation list, made from
// a seed or typed by the user (parseOperations).

enum class StructureKind : std::uint8_t {
	Heap,
	SearchTree,
	Avl,
	RedBlack,
	HashChaining,
	HashProbing,
	UnionFind,
};

// One operation of a run. Build takes keys; Union takes a and b; Create takes a (union-find: sets)
struct Operation {
	StructOpKind kind = StructOpKind::Insert;
	int a = 0;
	int b = -1;
	std::vector<int> keys = {};

	bool operator==(const Operation&) const = default;
};

struct DataStructure {
	std::string_view id;
	std::string_view name;
	std::string_view family;
	std::string_view description;
	// All operations' pseudocode in one list, each starting with its signature line
	std::vector<std::string_view> pseudocode;
	std::string_view time;
	std::string_view space;
	StructureKind kind = StructureKind::SearchTree;
	// What the user can type, e.g. "insert, delete, find"
	std::string_view operations;
	Generator<Event> (*run)(StructureTracer&, const std::vector<Operation>&) = nullptr;
};

std::span<const DataStructure> dataStructures();
const DataStructure* findDataStructure(std::string_view id);

inline constexpr int MAX_KEY = 999;       // typed keys
inline constexpr int MAX_RANDOM_KEY = 99; // random keys: two digits fit in a node
inline constexpr int MAX_ELEMENTS = 32;   // union-find: elements 0..31
inline constexpr int MIN_SIZE = 2;        // the size setting: keys inserted / union-find elements
inline constexpr int MAX_SIZE = 24;
inline constexpr int MAX_OPERATIONS = 200; // typed operations beyond this are dropped
inline constexpr int CHAINING_BUCKETS = 5; // the hash tables' first sizes
inline constexpr int PROBING_SLOTS = 7;

// The operations a seed makes for a structure: insert `size` random keys, then find and delete some
// (heap: build, insert, extract; union-find: make `size` sets, union random pairs, find some)
std::vector<Operation> randomOperations(StructureKind kind, int size, std::uint64_t seed);

// Operations typed by the user: "insert 5, delete 3, find 7", "5 3 8" (inserts; union-find: pairs
// to union), "build 9 4 7, extract". A word sets the operation for the numbers after it. Union-find
// lists get a Create first that makes the sets up to the largest element.
struct ParsedOperations {
	std::vector<Operation> operations;
	std::string error; // nothing usable; empty when fine
	std::string note;  // something was changed or dropped (shown under the input)
};
ParsedOperations parseOperations(std::string_view text, StructureKind kind);

// "insert 5", "extract-min", "union 3 7", "build 4 8 1", "make 12 sets"
std::string operationText(const Operation& operation, StructureKind kind);
// All but Create, comma-separated: parseOperations reads it back
std::string operationsText(const std::vector<Operation>& operations, StructureKind kind);
