// Hash tables: separate chaining (a linked list per bucket) and open addressing with linear probing
// (deletes leave tombstones). Both grow and rehash when they get too full. The hash of a key is the
// key modulo the table size.
#include "common.hpp"

#include <format>
#include <vector>

namespace structures {

namespace {

using enum StructLinkKind;

constexpr int TABLE = 0; // buckets (chaining: the first node's id) or slots (probing: keys)

// Chaining --------------------------------------------------------------------------------------

// The nodes of every chain, bucket by bucket, front to back
std::vector<int> allChained(const StructureTracer& t) {
	std::vector<int> nodes;
	for (int b = 0; b < t.arraySize(TABLE); b++) {
		for (int x = static_cast<int>(t.cell(TABLE, b)); x >= 0; x = t.left(x)) {
			nodes.push_back(x);
		}
	}
	return nodes;
}

Generator<Event> chainRehash(StructureTracer& t) {
	int m = t.arraySize(TABLE);
	int grown = 2 * m + 1;
	std::vector<int> nodes = allChained(t);
	for (int b = 0; b < m; b++) {
		if (t.cell(TABLE, b) != EMPTY_CELL) {
			co_yield t.setCell(TABLE, b, EMPTY_CELL, 20);
		}
	}
	co_yield t.resize(TABLE, grown, EMPTY_CELL, 20);
	for (int x : nodes) {
		int b = static_cast<int>(t.key(x) % grown);
		int head = static_cast<int>(t.cell(TABLE, b));
		if (t.left(x) != head) {
			co_yield t.setLink(x, Left, head, 21);
		}
		co_yield t.setCell(TABLE, b, x, 21);
	}
}

Generator<Event> chainInsert(StructureTracer& t, long long key) {
	int m = t.arraySize(TABLE);
	int b = static_cast<int>(key % m);
	co_yield t.markCell(TABLE, b, StructMarkKind::Focus, 1);
	for (int x = static_cast<int>(t.cell(TABLE, b)); x >= 0; x = t.left(x)) {
		co_yield t.compareNode(key, x, 3);
		if (t.key(x) == key) {
			co_yield t.message(std::format("{} is already in the table", key), 3);
			co_return;
		}
	}
	int z = t.nodeCount();
	int head = static_cast<int>(t.cell(TABLE, b));
	co_yield t.newNode(key, 4);
	if (head >= 0) {
		co_yield t.setLink(z, Left, head, 4);
	}
	co_yield t.setCell(TABLE, b, z, 4);
	int n = t.state().liveNodes();
	if (n > m) {
		co_yield t.message(
		    std::format("{} keys in {} buckets: the load factor is above 1, rehash into {} buckets", n, m,
		                2 * m + 1),
		    5);
		YIELD_FROM(chainRehash(t));
	}
}

Generator<Event> chainFind(StructureTracer& t, long long key) {
	int b = static_cast<int>(key % t.arraySize(TABLE));
	co_yield t.markCell(TABLE, b, StructMarkKind::Focus, 7);
	for (int x = static_cast<int>(t.cell(TABLE, b)); x >= 0; x = t.left(x)) {
		co_yield t.compareNode(key, x, 9);
		if (t.key(x) == key) {
			co_yield t.mark(x, StructMarkKind::Found, 9);
			co_return;
		}
	}
	co_yield t.message(std::format("{} is not in the table", key), 10);
}

Generator<Event> chainDelete(StructureTracer& t, long long key) {
	int b = static_cast<int>(key % t.arraySize(TABLE));
	co_yield t.markCell(TABLE, b, StructMarkKind::Focus, 12);
	int prev = -1;
	for (int x = static_cast<int>(t.cell(TABLE, b)); x >= 0; x = t.left(x)) {
		co_yield t.compareNode(key, x, 14);
		if (t.key(x) == key) {
			co_yield t.mark(x, StructMarkKind::Found, 14);
			if (prev < 0) {
				co_yield t.setCell(TABLE, b, t.left(x), 15);
			} else {
				co_yield t.setLink(prev, Left, t.left(x), 15);
			}
			co_yield t.freeNode(x, 16);
			co_return;
		}
		prev = x;
	}
	co_yield t.message(std::format("{} is not in the table", key), 18);
}

Generator<Event> chainingRun(StructureTracer& t, const std::vector<Operation>& operations) {
	co_yield t.op(StructOpKind::Create, CHAINING_BUCKETS, -1, 19);
	co_yield t.resize(TABLE, CHAINING_BUCKETS, EMPTY_CELL, 20);
	for (const Operation& op : operations) {
		if (op.kind == StructOpKind::Insert) {
			co_yield t.op(op.kind, op.a, -1, 0);
			YIELD_FROM(chainInsert(t, op.a));
		} else if (op.kind == StructOpKind::Find) {
			co_yield t.op(op.kind, op.a, -1, 6);
			YIELD_FROM(chainFind(t, op.a));
		} else if (op.kind == StructOpKind::Delete) {
			co_yield t.op(op.kind, op.a, -1, 11);
			YIELD_FROM(chainDelete(t, op.a));
		}
	}
}

// Linear probing ---------------------------------------------------------------------------------

int countCells(const StructureTracer& t, bool tombstones) {
	int count = 0;
	for (int i = 0; i < t.arraySize(TABLE); i++) {
		long long v = t.cell(TABLE, i);
		count += tombstones ? v == TOMBSTONE : v >= 0;
	}
	return count;
}

Generator<Event> probeRehash(StructureTracer& t) {
	int m = t.arraySize(TABLE);
	int grown = 2 * m + 1;
	std::vector<long long> keys;
	for (int i = 0; i < m; i++) {
		if (t.cell(TABLE, i) >= 0) {
			keys.push_back(t.cell(TABLE, i));
		}
	}
	for (int i = 0; i < m; i++) {
		if (t.cell(TABLE, i) != EMPTY_CELL) {
			co_yield t.setCell(TABLE, i, EMPTY_CELL, 19);
		}
	}
	co_yield t.resize(TABLE, grown, EMPTY_CELL, 19);
	for (long long key : keys) {
		int i = static_cast<int>(key % grown);
		while (t.cell(TABLE, i) != EMPTY_CELL) {
			co_yield t.markCell(TABLE, i, StructMarkKind::Path, 20);
			i = (i + 1) % grown;
		}
		co_yield t.setCell(TABLE, i, key, 20);
	}
}

Generator<Event> probeInsert(StructureTracer& t, long long key) {
	int m = t.arraySize(TABLE);
	int i = static_cast<int>(key % m);
	int tombstone = -1;
	co_yield t.markCell(TABLE, i, StructMarkKind::Focus, 1);
	for (int probes = 0; probes < m && t.cell(TABLE, i) != EMPTY_CELL; probes++) {
		if (t.cell(TABLE, i) == TOMBSTONE) {
			co_yield t.markCell(TABLE, i, StructMarkKind::Path, 4);
			if (tombstone < 0) {
				tombstone = i;
			}
		} else {
			co_yield t.compareCell(key, TABLE, i, 3);
			if (t.cell(TABLE, i) == key) {
				co_yield t.message(std::format("{} is already in the table", key), 3);
				co_return;
			}
		}
		i = (i + 1) % m;
	}
	if (tombstone >= 0) {
		co_yield t.message(std::format("Reuse the tombstone in slot {}", tombstone), 6);
		i = tombstone;
	}
	co_yield t.setCell(TABLE, i, key, 7);
	int n = countCells(t, false);
	int tombstones = countCells(t, true);
	if ((n + tombstones) * 10 > 7 * m) {
		co_yield t.message(std::format("{} keys and {} tombstones fill more than 70% of {} slots: rehash "
		                               "into {} slots",
		                               n, tombstones, m, 2 * m + 1),
		                   8);
		YIELD_FROM(probeRehash(t));
	}
}

// Find (delete = false) or delete: probe from the key's home slot until the key or an empty slot
Generator<Event> probeFind(StructureTracer& t, long long key, bool erase) {
	int m = t.arraySize(TABLE);
	int i = static_cast<int>(key % m);
	co_yield t.markCell(TABLE, i, StructMarkKind::Focus, erase ? 16 : 10);
	for (int probes = 0; probes < m && t.cell(TABLE, i) != EMPTY_CELL; probes++) {
		if (t.cell(TABLE, i) == TOMBSTONE) {
			co_yield t.markCell(TABLE, i, StructMarkKind::Path, erase ? 16 : 13);
		} else {
			co_yield t.compareCell(key, TABLE, i, erase ? 16 : 12);
			if (t.cell(TABLE, i) == key) {
				co_yield t.markCell(TABLE, i, StructMarkKind::Found, erase ? 16 : 12);
				if (erase) {
					co_yield t.setCell(TABLE, i, TOMBSTONE, 17);
				}
				co_return;
			}
		}
		i = (i + 1) % m;
	}
	co_yield t.message(std::format("{} is not in the table", key), erase ? 16 : 14);
}

Generator<Event> probingRun(StructureTracer& t, const std::vector<Operation>& operations) {
	co_yield t.op(StructOpKind::Create, PROBING_SLOTS, -1, 18);
	co_yield t.resize(TABLE, PROBING_SLOTS, EMPTY_CELL, 19);
	for (const Operation& op : operations) {
		if (op.kind == StructOpKind::Insert) {
			co_yield t.op(op.kind, op.a, -1, 0);
			YIELD_FROM(probeInsert(t, op.a));
		} else if (op.kind == StructOpKind::Find) {
			co_yield t.op(op.kind, op.a, -1, 9);
			YIELD_FROM(probeFind(t, op.a, false));
		} else if (op.kind == StructOpKind::Delete) {
			co_yield t.op(op.kind, op.a, -1, 15);
			YIELD_FROM(probeFind(t, op.a, true));
		}
	}
}

} // namespace

std::vector<DataStructure> hashStructures() {
	return {
	    {
	        .id = "hash_chaining",
	        .name = "Hash table (chaining)",
	        .family = "Hash tables",
	        .description =
	            "Each key goes to bucket key mod m, and every bucket holds a linked list (a chain) of its "
	            "keys, newest first. Keys that land in the same bucket just share its chain. When the load "
	            "factor (keys per bucket) goes above 1, the table grows to 2m + 1 buckets and every node "
	            "moves to its new bucket.",
	        .pseudocode = {"insert(key):",
	                       "  b = key mod m",
	                       "  for each node x in bucket b:",
	                       "    if x.key == key: already there, stop",
	                       "  z = new node(key); z.next = bucket[b]; bucket[b] = z",
	                       "  n = n + 1; if n / m > 1: rehash(2m + 1)",
	                       "find(key):",
	                       "  b = key mod m",
	                       "  for each node x in bucket b:",
	                       "    if x.key == key: found",
	                       "  not found",
	                       "delete(key):",
	                       "  b = key mod m; prev = nil",
	                       "  for each node x in bucket b:",
	                       "    if x.key == key:",
	                       "      unlink x: prev.next (or bucket[b]) = x.next",
	                       "      free x; stop",
	                       "    prev = x",
	                       "  not found",
	                       "rehash(m'):",
	                       "  take all nodes out; make m' empty buckets",
	                       "  for each node x: put it first in bucket[x.key mod m']"},
	        .time = "O(1) on average",
	        .space = "O(n + m)",
	        .kind = StructureKind::HashChaining,
	        .operations = "insert, delete, find",
	        .run = chainingRun,
	    },
	    {
	        .id = "hash_probing",
	        .name = "Hash table (linear probing)",
	        .family = "Hash tables",
	        .description =
	            "Open addressing: the keys live in the slots themselves. A key starts at slot key mod m and "
	            "moves on one slot at a time until it finds itself or an empty slot. A delete leaves a "
	            "tombstone so later searches still probe past it; an insert can reuse one. When keys and "
	            "tombstones fill more than 70% of the slots, the table grows to 2m + 1 slots.",
	        .pseudocode = {"insert(key):",
	                       "  i = key mod m; t = none",
	                       "  while slot[i] is not empty:",
	                       "    if slot[i] == key: already there, stop",
	                       "    if slot[i] is a tombstone and t is none: t = i",
	                       "    i = (i + 1) mod m",
	                       "  if t is set: i = t  (reuse the tombstone)",
	                       "  slot[i] = key; n = n + 1",
	                       "  if (n + tombstones) / m > 0.7: rehash(2m + 1)",
	                       "find(key):",
	                       "  i = key mod m",
	                       "  while slot[i] is not empty:",
	                       "    if slot[i] == key: found",
	                       "    i = (i + 1) mod m",
	                       "  not found",
	                       "delete(key):",
	                       "  find the slot i of key as in find",
	                       "  slot[i] = tombstone  (probes go on past it)",
	                       "rehash(m'):",
	                       "  take all keys out; make m' empty slots",
	                       "  put each key in the first empty slot from key mod m'"},
	        .time = "O(1) on average",
	        .space = "O(m)",
	        .kind = StructureKind::HashProbing,
	        .operations = "insert, delete, find",
	        .run = probingRun,
	    },
	};
}

} // namespace structures
