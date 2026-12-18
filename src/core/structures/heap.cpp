// A binary min-heap in an array: insert (sift up), extract-min (sift down) and build-heap
#include "common.hpp"

#include <format>
#include <vector>

namespace structures {

namespace {

constexpr int HEAP = 0; // the array

// Moves the key at i down while a child is smaller (lines 10-13)
Generator<Event> siftDown(StructureTracer& t, int i) {
	int n = t.arraySize(HEAP);
	while (2 * i + 1 < n) {
		int c = 2 * i + 1;
		if (c + 1 < n) {
			co_yield t.compareCell(t.cell(HEAP, c + 1), HEAP, c, 11);
			if (t.cell(HEAP, c + 1) < t.cell(HEAP, c)) {
				c++;
			}
		}
		co_yield t.compareCell(t.cell(HEAP, c), HEAP, i, 12);
		if (t.cell(HEAP, c) >= t.cell(HEAP, i)) {
			break;
		}
		long long atI = t.cell(HEAP, i);
		co_yield t.setCell(HEAP, i, t.cell(HEAP, c), 13, c, 1);
		co_yield t.setCell(HEAP, c, atI, 13, i, 2);
		i = c;
	}
}

Generator<Event> insert(StructureTracer& t, int key) {
	int n = t.arraySize(HEAP);
	co_yield t.resize(HEAP, n + 1, EMPTY_CELL, 1);
	co_yield t.setCell(HEAP, n, key, 1);
	int i = n;
	while (i > 0) {
		int p = (i - 1) / 2;
		co_yield t.compareCell(t.cell(HEAP, i), HEAP, p, 3);
		if (t.cell(HEAP, i) >= t.cell(HEAP, p)) {
			break;
		}
		long long atI = t.cell(HEAP, i);
		co_yield t.setCell(HEAP, i, t.cell(HEAP, p), 4, p, 1);
		co_yield t.setCell(HEAP, p, atI, 4, i, 2);
		i = p;
	}
}

Generator<Event> extractMin(StructureTracer& t) {
	int n = t.arraySize(HEAP);
	if (n == 0) {
		co_yield t.message("The heap is empty: nothing to take out", 6);
		co_return;
	}
	long long min = t.cell(HEAP, 0);
	co_yield t.message(std::format("The smallest key is a[0] = {}", min), 6);
	if (n > 1) {
		co_yield t.setCell(HEAP, 0, t.cell(HEAP, n - 1), 7, n - 1);
	}
	co_yield t.setCell(HEAP, n - 1, EMPTY_CELL, 7);
	co_yield t.resize(HEAP, n - 1, EMPTY_CELL, 7);
	YIELD_FROM(siftDown(t, 0));
	co_yield t.message(std::format("Took out {}", min), 8);
}

Generator<Event> build(StructureTracer& t, std::vector<int> keys) {
	int start = t.arraySize(HEAP);
	int n = start + static_cast<int>(keys.size());
	co_yield t.resize(HEAP, n, EMPTY_CELL, 15);
	for (int j = 0; j < static_cast<int>(keys.size()); j++) {
		co_yield t.setCell(HEAP, start + j, keys[static_cast<size_t>(j)], 15);
	}
	for (int i = n / 2 - 1; i >= 0; i--) {
		co_yield t.markCell(HEAP, i, StructMarkKind::Focus, 16);
		YIELD_FROM(siftDown(t, i));
	}
}

Generator<Event> heapRun(StructureTracer& t, const std::vector<Operation>& operations) {
	for (const Operation& op : operations) {
		switch (op.kind) {
		case StructOpKind::Insert:
			co_yield t.op(op.kind, op.a, -1, 0);
			YIELD_FROM(insert(t, op.a));
			break;
		case StructOpKind::ExtractMin:
			co_yield t.op(op.kind, 0, -1, 5);
			YIELD_FROM(extractMin(t));
			break;
		case StructOpKind::Build:
			co_yield t.op(op.kind, static_cast<long long>(op.keys.size()), -1, 14);
			YIELD_FROM(build(t, op.keys));
			break;
		default:
			break; // not a heap operation (parseOperations does not make these)
		}
	}
}

} // namespace

std::vector<DataStructure> heapStructures() {
	return {{
	    .id = "binary_heap",
	    .name = "Binary heap",
	    .family = "Heaps",
	    .description = "A complete binary tree kept in an array: the children of a[i] are a[2i + 1] and "
	                   "a[2i + 2]. In a min-heap every key is at most its children's, so the smallest is "
	                   "always a[0]. A new key sifts up from the end; extract-min moves the last key to the "
	                   "top and sifts it down. Build-heap sifts down every inner node from the bottom up, "
	                   "which takes only linear time.",
	    .pseudocode = {"insert(key):", "  append key at the end of a", "  i = the last index",
	                   "  while i > 0 and a[i] < a[parent(i)]:",
	                   "    swap a[i] and a[parent(i)]; i = parent(i)", "extractMin():", "  min = a[0]",
	                   "  move the last key to a[0]; drop the last cell", "  siftDown(0); return min",
	                   "siftDown(i):", "  while i has a child:",
	                   "    c = the child of i with the smaller key", "    if a[c] >= a[i]: stop",
	                   "    swap a[i] and a[c]; i = c",
	                   "buildHeap(keys):", "  append the keys at the end of a",
	                   "  for i = n/2 - 1 down to 0:", "    siftDown(i)"},
	    .time = "O(log n); build O(n)",
	    .space = "O(n)",
	    .kind = StructureKind::Heap,
	    .operations = "insert, extract, build",
	    .run = heapRun,
	}};
}

} // namespace structures
