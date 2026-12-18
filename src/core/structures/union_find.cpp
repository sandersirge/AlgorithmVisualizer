// Union-find (disjoint sets): union by rank and find with path compression, on a parent array
#include "common.hpp"

#include <format>
#include <utility>
#include <vector>

namespace structures {

namespace {

constexpr int PARENT = 0;
constexpr int RANK = 1;

// Walks up to the root, then points every node on the way straight at it
Generator<Event> find(StructureTracer& t, int x, int& root) {
	int r = x;
	co_yield t.markCell(PARENT, r, StructMarkKind::Path, 3);
	while (t.cell(PARENT, r) != r) {
		r = static_cast<int>(t.cell(PARENT, r));
		co_yield t.markCell(PARENT, r, StructMarkKind::Path, 4);
	}
	co_yield t.markCell(PARENT, r, StructMarkKind::Found, 4);
	while (t.cell(PARENT, x) != r) {
		int next = static_cast<int>(t.cell(PARENT, x));
		co_yield t.setCell(PARENT, x, r, 6);
		x = next;
	}
	root = r;
}

Generator<Event> unionFindRun(StructureTracer& t, const std::vector<Operation>& operations) {
	for (const Operation& op : operations) {
		switch (op.kind) {
		case StructOpKind::Create:
			co_yield t.op(op.kind, op.a, -1, 0);
			co_yield t.resize(RANK, op.a, 0, 1);
			co_yield t.resize(PARENT, op.a, EMPTY_CELL, 1);
			for (int i = 0; i < op.a; i++) {
				co_yield t.setCell(PARENT, i, i, 1);
			}
			break;
		case StructOpKind::Find: {
			co_yield t.op(op.kind, op.a, -1, 2);
			int root = -1;
			YIELD_FROM(find(t, op.a, root));
			co_yield t.message(std::format("{} is in the set of {}", op.a, root), 7);
			break;
		}
		case StructOpKind::Union: {
			co_yield t.op(op.kind, op.a, op.b, 8);
			int rx = -1;
			int ry = -1;
			YIELD_FROM(find(t, op.a, rx));
			YIELD_FROM(find(t, op.b, ry));
			if (rx == ry) {
				co_yield t.message(std::format("{} and {} are already in the same set", op.a, op.b), 10);
				break;
			}
			co_yield t.compareCell(t.cell(RANK, rx), RANK, ry, 11);
			if (t.cell(RANK, rx) < t.cell(RANK, ry)) {
				std::swap(rx, ry);
			}
			co_yield t.setCell(PARENT, ry, rx, 12);
			if (t.cell(RANK, rx) == t.cell(RANK, ry)) {
				co_yield t.setCell(RANK, rx, t.cell(RANK, rx) + 1, 13);
			}
			break;
		}
		default:
			break;
		}
	}
}

} // namespace

std::vector<DataStructure> disjointSetStructures() {
	return {{
	    .id = "union_find",
	    .name = "Union-find",
	    .family = "Disjoint sets",
	    .description =
	        "Keeps elements in disjoint sets, each a tree whose root names the set (parent[root] = root). "
	        "Union hangs the root of the lower tree (by rank, an upper bound on its height) below the "
	        "other root. Find walks up to the root and then points every node on the way straight at it "
	        "(path compression). Together they make each operation take nearly constant time (the inverse "
	        "Ackermann function of n, at most 4 in practice).",
	    .pseudocode = {"makeSet(x):", "  parent[x] = x; rank[x] = 0", "find(x):", "  r = x",
	                   "  while parent[r] != r: r = parent[r]", "  while parent[x] != r:  (path compression)",
	                   "    next = parent[x]; parent[x] = r; x = next", "  return r", "union(x, y):",
	                   "  rx = find(x); ry = find(y)", "  if rx == ry: already in the same set, stop",
	                   "  if rank[rx] < rank[ry]: swap rx and ry", "  parent[ry] = rx",
	                   "  if rank[rx] == rank[ry]: rank[rx] = rank[rx] + 1"},
	    .time = "nearly O(1) amortized",
	    .space = "O(n)",
	    .kind = StructureKind::UnionFind,
	    .operations = "union, find",
	    .run = unionFindRun,
	}};
}

} // namespace structures
