// The data structures tab: every structure runs random operation lists from many seeds, and after
// every operation the state keeps the structure's rules (heap order, search tree order, AVL heights and
// balance, the red-black rules, hash tables holding exactly the live keys, union-find sets) and holds
// the same keys as a reference (std::multiset, a naive partition). Replaying the events rebuilds the
// tracer's state and undoing them all gives the empty state again. The same cases as
// web/src/app/core/structures.spec.ts.
#include "check.hpp"
#include "core/random.hpp"
#include "core/structure_state.hpp"
#include "core/structures.hpp"

#include <algorithm>
#include <cstdlib>
#include <format>
#include <functional>
#include <set>
#include <string>
#include <utility>
#include <vector>

using test::check;

namespace {

// What the structure holds, by a reference implementation
struct Reference {
	std::multiset<long long> keys; // heap: a multiset; the others hold each key once
	std::vector<int> sets;         // union-find: a naive set label per element

	void run(const Operation& op, StructureKind kind) {
		switch (op.kind) {
		case StructOpKind::Insert:
			if (kind == StructureKind::Heap || !keys.contains(op.a)) {
				keys.insert(op.a);
			}
			break;
		case StructOpKind::Delete:
			keys.erase(op.a);
			break;
		case StructOpKind::ExtractMin:
			if (!keys.empty()) {
				keys.erase(keys.begin());
			}
			break;
		case StructOpKind::Build:
			keys.insert(op.keys.begin(), op.keys.end());
			break;
		case StructOpKind::Create:
			sets.clear();
			for (int i = 0; i < op.a; i++) {
				sets.push_back(i);
			}
			break;
		case StructOpKind::Union: {
			int from = sets[static_cast<size_t>(op.b)];
			int to = sets[static_cast<size_t>(op.a)];
			std::ranges::replace(sets, from, to);
			break;
		}
		default:
			break;
		}
	}
};

// Checks the structure's rules on a state and returns the keys it holds
std::multiset<long long> checkRules(const StructureState& s, StructureKind kind, const std::string& where) {
	std::multiset<long long> keys;
	bool ok = true;
	auto require = [&](bool condition, const std::string& what) {
		if (!condition && ok) {
			check(false, std::format("{}: {}", where, what));
			ok = false;
		}
	};
	switch (kind) {
	case StructureKind::Heap: {
		const auto& a = s.arrays[0];
		for (std::size_t i = 0; i < a.size(); i++) {
			require(a[i] >= 0, "heap cells hold keys");
			if (i > 0) {
				require(a[(i - 1) / 2] <= a[i], "heap order");
			}
			keys.insert(a[i]);
		}
		break;
	}
	case StructureKind::SearchTree:
	case StructureKind::Avl:
	case StructureKind::RedBlack: {
		if (s.root >= 0) {
			require(s.node(s.root).link[2] == -1, "the root has no parent");
			if (kind == StructureKind::RedBlack) {
				require(s.node(s.root).colour == BLACK, "the root is black");
			}
		}
		// Returns {height, black height}
		std::vector<long long> order;
		std::function<std::pair<int, int>(int, int)> walk = [&](int x, int parent) -> std::pair<int, int> {
			if (x < 0 || !ok || order.size() > s.nodes.size()) {
				return {0, 1};
			}
			const StructNode& n = s.node(x);
			require(n.alive, "tree nodes are alive");
			require(n.link[2] == parent, "parent links match");
			auto [lh, lb] = walk(n.link[0], x);
			order.push_back(n.key);
			auto [rh, rb] = walk(n.link[1], x);
			if (kind == StructureKind::Avl) {
				require(n.height == 1 + std::max(lh, rh), std::format("AVL height of {}", n.key));
				require(std::abs(lh - rh) <= 1, std::format("AVL balance at {}", n.key));
			}
			if (kind == StructureKind::RedBlack) {
				require(lb == rb, std::format("equal black heights below {}", n.key));
				for (int child : {n.link[0], n.link[1]}) {
					require(n.colour == BLACK || child < 0 || s.node(child).colour == BLACK,
					        "no red node has a red child");
				}
			}
			return {1 + std::max(lh, rh), lb + (n.colour == BLACK ? 1 : 0)};
		};
		walk(s.root, -1);
		for (std::size_t i = 1; i < order.size(); i++) {
			require(order[i - 1] < order[i], "search tree order");
		}
		keys.insert(order.begin(), order.end());
		require(order.size() == static_cast<std::size_t>(s.liveNodes()), "every live node is in the tree");
		break;
	}
	case StructureKind::HashChaining: {
		const auto& buckets = s.arrays[0];
		auto m = static_cast<long long>(buckets.size());
		std::size_t seen = 0;
		for (long long b = 0; b < m; b++) {
			for (long long x = buckets[static_cast<size_t>(b)]; x >= 0 && seen <= s.nodes.size();
			     x = s.node(static_cast<int>(x)).link[0]) {
				const StructNode& n = s.node(static_cast<int>(x));
				require(n.alive, "chained nodes are alive");
				require(n.key % m == b, std::format("{} is in its bucket", n.key));
				keys.insert(n.key);
				seen++;
			}
		}
		require(seen == static_cast<std::size_t>(s.liveNodes()), "every live node is in a chain");
		require(static_cast<long long>(seen) <= m, "load factor at most 1");
		break;
	}
	case StructureKind::HashProbing: {
		const auto& slots = s.arrays[0];
		auto m = static_cast<long long>(slots.size());
		long long used = 0;
		for (long long i = 0; i < m; i++) {
			long long key = slots[static_cast<size_t>(i)];
			used += key != EMPTY_CELL;
			if (key < 0) {
				continue;
			}
			keys.insert(key);
			// Reachable from its home slot without passing an empty slot
			for (long long j = key % m; j != i; j = (j + 1) % m) {
				require(slots[static_cast<size_t>(j)] != EMPTY_CELL, std::format("{} is reachable", key));
			}
		}
		require(used * 10 <= 7 * m, "keys and tombstones fill at most 70%");
		break;
	}
	case StructureKind::UnionFind:
		break;
	}
	return keys;
}

// The root of x in the parent array, without changing it
int rootOf(const StructureState& s, int x) {
	for (int steps = 0; s.cell(0, x) != x && steps <= s.arraySize(0); steps++) {
		x = static_cast<int>(s.cell(0, x));
	}
	return x;
}

void checkSets(const StructureState& s, const Reference& reference, const std::string& where) {
	int n = s.arraySize(0);
	bool same = n == static_cast<int>(reference.sets.size());
	for (int a = 0; a < n && same; a++) {
		same = s.cell(0, rootOf(s, a)) == rootOf(s, a);
		for (int b = 0; b < n && same; b++) {
			bool together = rootOf(s, a) == rootOf(s, b);
			same = together ==
			       (reference.sets[static_cast<size_t>(a)] == reference.sets[static_cast<size_t>(b)]);
		}
	}
	check(same, where + ": the same sets as the reference");
}

// Runs the operations, checking the rules and the contents before every operation and at the end;
// then replays and undoes all events
void checkRun(const DataStructure& structure, const std::vector<Operation>& ops, const std::string& where) {
	StructureTracer tracer;
	std::vector<Event> events;
	for (const Event& e : structure.run(tracer, ops)) {
		events.push_back(e);
	}
	StructureState state;
	Reference reference;
	std::size_t done = 0;
	bool linesOk = true;
	bool beginsOk = true;
	auto checkNow = [&](const std::string& at) {
		std::multiset<long long> keys = checkRules(state, structure.kind, at);
		if (structure.kind == StructureKind::UnionFind) {
			checkSets(state, reference, at);
		} else {
			check(keys == reference.keys, at + ": the same keys as the reference");
		}
	};
	for (const Event& e : events) {
		linesOk = linesOk && e.line >= -1 && e.line < static_cast<int>(structure.pseudocode.size());
		beginsOk = beginsOk && e.begins == (e.type == EventType::StructOp);
		if (e.type == EventType::StructOp) {
			checkNow(std::format("{} before operation {}", where, state.ops.size()));
			// The hash tables' own Create is not in the list
			auto kind = static_cast<StructOpKind>(e.a);
			if (kind != StructOpKind::Create || structure.kind == StructureKind::UnionFind) {
				check(done < ops.size() && ops[done].kind == kind, where + ": operations in order");
				if (done < ops.size()) {
					reference.run(ops[done], structure.kind);
				}
				done++;
			}
		}
		apply(state, e);
	}
	checkNow(where + " at the end");
	check(done == ops.size(), where + ": every operation ran");
	check(linesOk, where + ": pseudocode lines are valid");
	check(beginsOk, where + ": each operation starts a coarse step");
	check(state == tracer.state(), where + ": replaying the events gives the tracer's state");
	for (auto it = events.rbegin(); it != events.rend(); ++it) {
		undo(state, *it);
	}
	check(state == StructureState{}, where + ": undoing every event gives the empty state");
}

void testRandomRuns() {
	for (const DataStructure& structure : dataStructures()) {
		for (int size : {2, 5, 12, 24}) {
			for (std::uint64_t seed = 1; seed <= 40; seed++) {
				checkRun(structure, randomOperations(structure.kind, size, seed),
				         std::format("{} size {} seed {}", structure.id, size, seed));
			}
		}
	}
}

// Longer mixed lists over a small key range, so deletes and duplicates hit often
void testMixedRuns() {
	for (const DataStructure& structure : dataStructures()) {
		if (structure.kind == StructureKind::Heap || structure.kind == StructureKind::UnionFind) {
			continue;
		}
		for (std::uint64_t seed = 1; seed <= 30; seed++) {
			Rng rng(seed * 31 + 7);
			std::vector<Operation> ops;
			for (int i = 0; i < 80; i++) {
				int roll = rng.uniform(0, 9);
				int key = rng.uniform(1, 40);
				StructOpKind kind = roll < 5   ? StructOpKind::Insert
				                    : roll < 8 ? StructOpKind::Delete
				                               : StructOpKind::Find;
				ops.push_back({.kind = kind, .a = key});
			}
			checkRun(structure, ops, std::format("{} mixed seed {}", structure.id, seed));
		}
	}
}

StructureState stateAfter(std::string_view id, std::string_view text, std::vector<Event>* events = nullptr,
                          StructureTracer* tracerOut = nullptr) {
	const DataStructure* structure = findDataStructure(id);
	std::vector<Operation> ops = parseOperations(text, structure->kind).operations;
	StructureTracer tracer;
	StructureState state;
	for (const Event& e : structure->run(tracer, ops)) {
		apply(state, e);
		if (events) {
			events->push_back(e);
		}
	}
	if (tracerOut) {
		*tracerOut = tracer;
	}
	return state;
}

// The textbook cases take the expected rotations
void testRotations() {
	check(stateAfter("avl", "insert 3 2 1").rotations == 1, "AVL left-left: one rotation");
	check(stateAfter("avl", "insert 1 2 3").rotations == 1, "AVL right-right: one rotation");
	check(stateAfter("avl", "insert 3 1 2").rotations == 2, "AVL left-right: two rotations");
	check(stateAfter("avl", "insert 1 3 2").rotations == 2, "AVL right-left: two rotations");
	check(stateAfter("avl", "insert 2 1 3 4 delete 1").rotations == 1, "AVL: a delete rebalances");
	check(stateAfter("bst", "insert 1 2 3 4 5").rotations == 0, "a plain search tree never rotates");
	check(stateAfter("red_black", "insert 1 2 3").rotations == 1, "red-black: case 3 rotates once");
	check(stateAfter("red_black", "insert 3 1 2").rotations == 2, "red-black: case 2, then case 3");
	// 20 10 30, then 40: the uncle 10 is red, so case 1 only recolours (30, 10, 20; the root back to black;
	// the first insert made the root black)
	std::vector<Event> events;
	StructureState s = stateAfter("red_black", "insert 20 10 30 40", &events);
	auto recoloured =
	    std::ranges::count_if(events, [](const Event& e) { return e.type == EventType::StructInfo; });
	check(s.rotations == 0 && recoloured == 5, "red-black case 1: recolourings, no rotation");
}

void testHeapAndHash() {
	// Build-heap, then extract: the smallest keys come out in order
	std::vector<Event> events;
	StructureTracer tracer;
	StructureState s =
	    stateAfter("binary_heap", "build 5 3 8 1 9 2 7, extract extract extract", &events, &tracer);
	std::vector<std::string> taken;
	for (const Event& e : events) {
		if (e.type == EventType::Message &&
		    tracer.messages()[static_cast<size_t>(e.a)].starts_with("Took out")) {
			taken.push_back(tracer.messages()[static_cast<size_t>(e.a)]);
		}
	}
	check(taken == std::vector<std::string>{"Took out 1", "Took out 2", "Took out 3"},
	      "heap: extract-min gives 1, 2, 3");
	check(s.arraySize(0) == 4, "heap: four keys left");

	// Probing: 3 and 10 collide in 7 slots; deleting 3 leaves a tombstone that inserts reuse
	s = stateAfter("hash_probing", "insert 3 10, delete 3");
	check(s.cell(0, 3) == TOMBSTONE && s.cell(0, 4) == 10, "probing: a tombstone where 3 was");
	s = stateAfter("hash_probing", "insert 3 10, delete 3, insert 17");
	check(s.cell(0, 3) == 17, "probing: the insert reuses the tombstone");
	check(stateAfter("hash_probing", "insert 1 2 3 4").arraySize(0) == 7, "probing: 4 of 7 slots is fine");
	check(stateAfter("hash_probing", "insert 1 2 3 4 5").arraySize(0) == 15, "probing: 5 of 7 rehashes");
	// Five keys in five buckets stay; a sixth rehashes into 11
	check(stateAfter("hash_chaining", "insert 1 2 3 4 5").arraySize(0) == 5,
	      "chaining: load factor 1 is fine");
	check(stateAfter("hash_chaining", "insert 1 2 3 4 5 6").arraySize(0) == 11,
	      "chaining: the sixth rehashes");
	// Union-find: union by rank, and find points the whole path at the root
	s = stateAfter("union_find", "union 0 1, union 2 3, union 0 2, find 3");
	check(s.cell(0, 3) == 0 && s.cell(0, 2) == 0 && s.cell(1, 0) == 2, "union-find: ranks and compression");
}

void testParse() {
	auto text = [](std::string_view typed, StructureKind kind) {
		return operationsText(parseOperations(typed, kind).operations, kind);
	};
	check(text("insert 5, delete 3, find 7", StructureKind::SearchTree) == "insert 5, delete 3, find 7",
	      "parse: words and numbers");
	check(text("5 3 8", StructureKind::Avl) == "insert 5, insert 3, insert 8", "parse: plain numbers insert");
	check(text("Build 9 4 7, extract min, insert 3, delete min", StructureKind::Heap) ==
	          "build 9 4 7, extract, insert 3, extract",
	      "parse: heap words");
	check(parseOperations("delete 4", StructureKind::Heap).error ==
	          "A heap only takes out its smallest key: use extract.",
	      "parse: a heap deletes only its minimum");
	check(!parseOperations("find 4", StructureKind::Heap).error.empty(), "parse: a heap has no find");
	check(parseOperations("extract", StructureKind::HashChaining).error ==
	          "\"extract\" does not work here: use insert, delete or find.",
	      "parse: hash tables have no extract");
	check(parseOperations("insert 5 frobnicate 3", StructureKind::Avl).error ==
	          "Unknown word \"frobnicate\": use insert, delete or find.",
	      "parse: unknown words");
	check(parseOperations("", StructureKind::RedBlack).error ==
	          "Type operations, e.g. insert 50 30 70, delete 30, find 70",
	      "parse: nothing typed");
	ParsedOperations p = parseOperations("insert -4 1500", StructureKind::SearchTree);
	check(operationsText(p.operations, StructureKind::SearchTree) == "insert 4, insert 999" &&
	          p.note == "Minus signs were ignored. Keys above 999 became 999.",
	      "parse: minus signs and large keys");
	p = parseOperations("1 2 3 4 5, find 2", StructureKind::UnionFind);
	check(p.operations.size() == 4 && p.operations[0].kind == StructOpKind::Create && p.operations[0].a == 5,
	      "parse: union-find makes the sets first");
	check(operationsText(p.operations, StructureKind::UnionFind) == "union 1 2, union 3 4, find 2" &&
	          p.note == "Union takes two elements: a single one was ignored.",
	      "parse: union pairs");
	check(parseOperations("union 1 40", StructureKind::UnionFind).error == "Union-find elements are 0..31.",
	      "parse: union-find elements");
	// Random lists read back the same
	for (const DataStructure& structure : dataStructures()) {
		if (structure.kind != StructureKind::UnionFind) {
			std::vector<Operation> ops = randomOperations(structure.kind, 12, 9);
			ParsedOperations again = parseOperations(operationsText(ops, structure.kind), structure.kind);
			check(again.error.empty() && again.operations == ops,
			      std::format("{}: a random list reads back", structure.id));
		}
	}
}

void testLayouts() {
	StructureState s = stateAfter("bst", "insert 4 2 6 1 3");
	std::vector<TreeSpot> spots = binaryTreeLayout(s);
	std::vector<long long> keys;
	keys.reserve(spots.size());
	for (const TreeSpot& spot : spots) {
		keys.push_back(s.node(spot.id).key);
	}
	check(keys == std::vector<long long>{1, 2, 3, 4, 6}, "layout: in order");
	check(spots[3].depth == 0 && spots[0].depth == 2 && spots[4].x == 4, "layout: depths and slots");
	spots = heapLayout(stateAfter("binary_heap", "build 1 2 3 4 5 6"));
	check(spots.size() == 6 && spots[0].id == 3 && spots[3].id == 0 && spots[3].depth == 0, "layout: heap");
	spots = forestLayout(stateAfter("union_find", "union 0 1, union 2 3"));
	check(spots.size() == 4 && spots[0].id == 1 && spots[1].id == 0 && spots[1].x == 0 &&
	          spots[1].parent == -1 && spots[3].id == 2 && spots[3].x == 1,
	      "layout: forest");
}

} // namespace

int main() {
	check(dataStructures().size() == 7, "seven structures");
	testRandomRuns();
	testMixedRuns();
	testRotations();
	testHeapAndHash();
	testParse();
	testLayouts();
	return test::report("structures_test");
}
