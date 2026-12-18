// Binary search trees: plain (insert, find, delete with its three cases), AVL (heights and the four
// rotation cases) and red-black (recolouring and rotations on insert and delete)
#include "common.hpp"

#include <algorithm>
#include <format>
#include <vector>

namespace structures {

namespace {

using enum StructLinkKind;

// The pseudocode lines a tree's shared steps point to (each tree words them differently)
struct TreeLines {
	int descend;       // compare on the way down to insert
	int already;       // the key is there already
	int create;        // new node and its parent link
	int attachRoot;    // the new node is the root
	int attachLeft;    // ... or its parent's left child
	int attachRight;   // ... or right child
	int findWalk;      // compare while finding
	int findResult;    // found or not
	int deleteFind;    // compare while finding the node to delete, and "not there"
	int noLeft;        // delete: no left child (or no children)
	int noRight;       // delete: no right child
	int twoChildren;   // delete: two children
	int successor;     // walking to the successor
	int successorMove; // the successor leaves its spot
	int replace;       // the successor takes the node's place
	int free;          // the node is freed
	int transplantRoot;
	int transplantLeft;
	int transplantRight;
	int transplantParent;
	bool keepColour; // red-black: the successor takes the removed node's colour
};

struct RotateLines {
	int pivotLeft;  // a left rotation starts
	int pivotRight; // a right rotation starts
	int inner;      // x's link to y's inner subtree
	int innerParent;
	int up;      // y takes x's place below x's parent
	int down;    // x becomes y's child
	int heights; // -1 = no heights
};

constexpr TreeLines BST_LINES{.descend = 3,
                              .already = 3,
                              .create = 5,
                              .attachRoot = 6,
                              .attachLeft = 7,
                              .attachRight = 8,
                              .findWalk = 11,
                              .findResult = 13,
                              .deleteFind = 15,
                              .noLeft = 16,
                              .noRight = 17,
                              .twoChildren = 18,
                              .successor = 19,
                              .successorMove = 21,
                              .replace = 22,
                              .free = 23,
                              .transplantRoot = 25,
                              .transplantLeft = 26,
                              .transplantRight = 27,
                              .transplantParent = 28,
                              .keepColour = false};

constexpr TreeLines AVL_LINES{.descend = 1,
                              .already = 1,
                              .create = 2,
                              .attachRoot = 2,
                              .attachLeft = 2,
                              .attachRight = 2,
                              .findWalk = 27,
                              .findResult = 27,
                              .deleteFind = 5,
                              .noLeft = 6,
                              .noRight = 6,
                              .twoChildren = 6,
                              .successor = 6,
                              .successorMove = 6,
                              .replace = 6,
                              .free = 6,
                              .transplantRoot = 6,
                              .transplantLeft = 6,
                              .transplantRight = 6,
                              .transplantParent = 6,
                              .keepColour = false};

constexpr RotateLines AVL_ROTATE{
    .pivotLeft = 19, .pivotRight = 25, .inner = 20, .innerParent = 21, .up = 22, .down = 23, .heights = 24};

constexpr TreeLines RB_LINES{.descend = 1,
                             .already = 1,
                             .create = 1,
                             .attachRoot = 1,
                             .attachLeft = 1,
                             .attachRight = 1,
                             .findWalk = 38,
                             .findResult = 38,
                             .deleteFind = 14,
                             .noLeft = 15,
                             .noRight = 15,
                             .twoChildren = 15,
                             .successor = 15,
                             .successorMove = 17,
                             .replace = 17,
                             .free = 17,
                             .transplantRoot = 17,
                             .transplantLeft = 17,
                             .transplantRight = 17,
                             .transplantParent = 17,
                             .keepColour = true};

constexpr RotateLines RB_ROTATE{
    .pivotLeft = 32, .pivotRight = 36, .inner = 33, .innerParent = 33, .up = 34, .down = 35, .heights = -1};

struct SearchResult {
	int found = -1; // the node with the key, -1 = none
	int last = -1;  // the last node compared (the parent of a new leaf)
};

// Walks down from the root, comparing the key with each node on the way
Generator<Event> search(StructureTracer& t, long long key, int line, SearchResult& out) {
	out = {};
	int x = t.root();
	while (x >= 0) {
		co_yield t.compareNode(key, x, line);
		if (key == t.key(x)) {
			out.found = x;
			co_return;
		}
		out.last = x;
		x = key < t.key(x) ? t.left(x) : t.right(x);
	}
}

// Adds key as a new leaf; created = its id, or -1 when the key is there already
Generator<Event> insertLeaf(StructureTracer& t, long long key, const TreeLines& lines, int& created) {
	created = -1;
	SearchResult s;
	YIELD_FROM(search(t, key, lines.descend, s));
	if (s.found >= 0) {
		co_yield t.message(std::format("{} is already in the tree", key), lines.already);
		co_return;
	}
	int z = t.nodeCount();
	co_yield t.newNode(key, lines.create);
	if (s.last < 0) {
		co_yield t.setRoot(z, lines.attachRoot);
	} else {
		co_yield t.setLink(z, Parent, s.last, lines.create);
		if (key < t.key(s.last)) {
			co_yield t.setLink(s.last, Left, z, lines.attachLeft);
		} else {
			co_yield t.setLink(s.last, Right, z, lines.attachRight);
		}
	}
	created = z;
}

Generator<Event> find(StructureTracer& t, long long key, const TreeLines& lines) {
	SearchResult s;
	YIELD_FROM(search(t, key, lines.findWalk, s));
	if (s.found >= 0) {
		co_yield t.mark(s.found, StructMarkKind::Found, lines.findResult);
	} else {
		co_yield t.message(std::format("{} is not in the tree", key), lines.findResult);
	}
}

// Puts v (a subtree, or -1) where u is below u's parent
Generator<Event> transplant(StructureTracer& t, int u, int v, const TreeLines& lines) {
	int p = t.parent(u);
	if (p < 0) {
		co_yield t.setRoot(v, lines.transplantRoot);
	} else if (t.left(p) == u) {
		co_yield t.setLink(p, Left, v, lines.transplantLeft);
	} else {
		co_yield t.setLink(p, Right, v, lines.transplantRight);
	}
	if (v >= 0) {
		co_yield t.setLink(v, Parent, p, lines.transplantParent);
	}
}

struct Removal {
	int x = -1;       // the subtree that moved into the removed node's spot (may be -1)
	int xParent = -1; // its parent after the removal
	int removedColour = BLACK;
	int start = -1; // the lowest node whose subtree changed (AVL retraces from here)
};

// Takes node z out of the tree (the three cases), then frees it
Generator<Event> removeNode(StructureTracer& t, int z, const TreeLines& lines, Removal& out) {
	out = {};
	out.removedColour = t.colour(z);
	long long key = t.key(z);
	if (t.left(z) < 0 || t.right(z) < 0) {
		bool leaf = t.left(z) < 0 && t.right(z) < 0;
		int child = t.left(z) < 0 ? t.right(z) : t.left(z);
		int line = t.left(z) < 0 ? lines.noLeft : lines.noRight;
		co_yield t.message(leaf ? std::format("{} has no children: just take it out", key)
		                        : std::format("{} has one child: the child takes its place", key),
		                   line);
		out.x = child;
		out.xParent = t.parent(z);
		out.start = t.parent(z);
		YIELD_FROM(transplant(t, z, child, lines));
	} else {
		co_yield t.message(
		    std::format("{} has two children: the smallest key on its right side takes its place", key),
		    lines.twoChildren);
		int y = t.right(z);
		co_yield t.mark(y, StructMarkKind::Path, lines.successor);
		while (t.left(y) >= 0) {
			y = t.left(y);
			co_yield t.mark(y, StructMarkKind::Path, lines.successor);
		}
		co_yield t.mark(y, StructMarkKind::Focus, lines.successor);
		out.removedColour = t.colour(y);
		out.x = t.right(y);
		if (t.parent(y) == z) {
			out.xParent = y;
			out.start = y;
		} else {
			out.xParent = t.parent(y);
			out.start = t.parent(y);
			YIELD_FROM(transplant(t, y, t.right(y), lines));
			co_yield t.setLink(y, Right, t.right(z), lines.successorMove);
			co_yield t.setLink(t.right(y), Parent, y, lines.successorMove);
		}
		YIELD_FROM(transplant(t, z, y, lines));
		co_yield t.setLink(y, Left, t.left(z), lines.replace);
		co_yield t.setLink(t.left(y), Parent, y, lines.replace);
		if (lines.keepColour && t.colour(y) != t.colour(z)) {
			co_yield t.setInfo(y, COLOUR_LABEL, t.colour(z), lines.replace);
		}
	}
	co_yield t.freeNode(z, lines.free);
}

// The node's height from its children's, if it changed
Generator<Event> updateHeight(StructureTracer& t, int x, int line) {
	int h = 1 + std::max(t.height(t.left(x)), t.height(t.right(x)));
	if (h != t.height(x)) {
		co_yield t.setInfo(x, HEIGHT_LABEL, h, line);
	}
}

// Left rotation at x: its right child y comes up and x becomes y's left child (right: the mirror)
Generator<Event> rotate(StructureTracer& t, int x, bool leftRotation, const RotateLines& lines) {
	StructLinkKind inner = leftRotation ? Left : Right;
	StructLinkKind outer = leftRotation ? Right : Left;
	int y = t.link(x, outer);
	co_yield t.mark(x, StructMarkKind::Pivot, leftRotation ? lines.pivotLeft : lines.pivotRight);
	int b = t.link(y, inner);
	co_yield t.setLink(x, outer, b, lines.inner);
	if (b >= 0) {
		co_yield t.setLink(b, Parent, x, lines.innerParent);
	}
	int p = t.parent(x);
	co_yield t.setLink(y, Parent, p, lines.up);
	if (p < 0) {
		co_yield t.setRoot(y, lines.up);
	} else if (t.left(p) == x) {
		co_yield t.setLink(p, Left, y, lines.up);
	} else {
		co_yield t.setLink(p, Right, y, lines.up);
	}
	co_yield t.setLink(y, inner, x, lines.down);
	co_yield t.setLink(x, Parent, y, lines.down);
	if (lines.heights >= 0) {
		YIELD_FROM(updateHeight(t, x, lines.heights));
		YIELD_FROM(updateHeight(t, y, lines.heights));
	}
}

// Plain search tree ------------------------------------------------------------------------------

Generator<Event> deleteKey(StructureTracer& t, long long key, const TreeLines& lines, Removal& removal,
                           bool& removed) {
	removed = false;
	SearchResult s;
	YIELD_FROM(search(t, key, lines.deleteFind, s));
	if (s.found < 0) {
		co_yield t.message(std::format("{} is not in the tree", key), lines.deleteFind);
		co_return;
	}
	co_yield t.mark(s.found, StructMarkKind::Found, lines.deleteFind);
	YIELD_FROM(removeNode(t, s.found, lines, removal));
	removed = true;
}

Generator<Event> bstRun(StructureTracer& t, const std::vector<Operation>& operations) {
	for (const Operation& op : operations) {
		if (op.kind == StructOpKind::Insert) {
			co_yield t.op(op.kind, op.a, -1, 0);
			int created = -1;
			YIELD_FROM(insertLeaf(t, op.a, BST_LINES, created));
		} else if (op.kind == StructOpKind::Find) {
			co_yield t.op(op.kind, op.a, -1, 9);
			YIELD_FROM(find(t, op.a, BST_LINES));
		} else if (op.kind == StructOpKind::Delete) {
			co_yield t.op(op.kind, op.a, -1, 14);
			Removal removal;
			bool removed = false;
			YIELD_FROM(deleteKey(t, op.a, BST_LINES, removal, removed));
		}
	}
}

// AVL --------------------------------------------------------------------------------------------

// From x up to the root: update each height and rotate where the two sides differ by more than one
Generator<Event> avlRebalance(StructureTracer& t, int x) {
	while (x >= 0) {
		co_yield t.mark(x, StructMarkKind::Focus, 9);
		YIELD_FROM(updateHeight(t, x, 10));
		int balance = t.height(t.left(x)) - t.height(t.right(x));
		int top = x;
		if (balance > 1) {
			int l = t.left(x);
			if (t.height(t.left(l)) - t.height(t.right(l)) < 0) {
				co_yield t.message(std::format("Left-right case at {}: rotate {} left, then {} right",
				                               t.key(x), t.key(l), t.key(x)),
				                   13);
				YIELD_FROM(rotate(t, l, true, AVL_ROTATE));
			} else {
				co_yield t.message(std::format("Left-left case at {}: rotate it right", t.key(x)), 14);
			}
			YIELD_FROM(rotate(t, x, false, AVL_ROTATE));
			top = t.parent(x);
		} else if (balance < -1) {
			int r = t.right(x);
			if (t.height(t.left(r)) - t.height(t.right(r)) > 0) {
				co_yield t.message(std::format("Right-left case at {}: rotate {} right, then {} left",
				                               t.key(x), t.key(r), t.key(x)),
				                   16);
				YIELD_FROM(rotate(t, r, false, AVL_ROTATE));
			} else {
				co_yield t.message(std::format("Right-right case at {}: rotate it left", t.key(x)), 17);
			}
			YIELD_FROM(rotate(t, x, true, AVL_ROTATE));
			top = t.parent(x);
		}
		x = t.parent(top);
	}
}

Generator<Event> avlRun(StructureTracer& t, const std::vector<Operation>& operations) {
	for (const Operation& op : operations) {
		if (op.kind == StructOpKind::Insert) {
			co_yield t.op(op.kind, op.a, -1, 0);
			int created = -1;
			YIELD_FROM(insertLeaf(t, op.a, AVL_LINES, created));
			if (created >= 0) {
				YIELD_FROM(avlRebalance(t, t.parent(created)));
			}
		} else if (op.kind == StructOpKind::Find) {
			co_yield t.op(op.kind, op.a, -1, 26);
			YIELD_FROM(find(t, op.a, AVL_LINES));
		} else if (op.kind == StructOpKind::Delete) {
			co_yield t.op(op.kind, op.a, -1, 4);
			Removal removal;
			bool removed = false;
			YIELD_FROM(deleteKey(t, op.a, AVL_LINES, removal, removed));
			if (removed) {
				YIELD_FROM(avlRebalance(t, removal.start));
			}
		}
	}
}

// Red-black --------------------------------------------------------------------------------------

Generator<Event> recolour(StructureTracer& t, int node, int colour, int line) {
	if (node >= 0 && t.colour(node) != colour) {
		co_yield t.setInfo(node, COLOUR_LABEL, colour, line);
	}
}

// Restores the red-black rules after a red leaf z was added
Generator<Event> rbInsertFix(StructureTracer& t, int z) {
	while (t.colour(t.parent(z)) == RED) {
		int p = t.parent(z);
		int g = t.parent(p); // p is red, so it is not the root
		bool parentIsLeft = t.left(g) == p;
		int uncle = parentIsLeft ? t.right(g) : t.left(g);
		co_yield t.mark(z, StructMarkKind::Focus, 2);
		if (t.colour(uncle) == RED) {
			co_yield t.message(std::format("Case 1: the uncle {} is red: recolour {}, {} and {}",
			                               t.key(uncle), t.key(p), t.key(uncle), t.key(g)),
			                   4);
			YIELD_FROM(recolour(t, p, BLACK, 5));
			YIELD_FROM(recolour(t, uncle, BLACK, 5));
			YIELD_FROM(recolour(t, g, RED, 5));
			z = g;
			continue;
		}
		bool inner = parentIsLeft ? z == t.right(p) : z == t.left(p);
		if (inner) {
			co_yield t.message(std::format("Case 2: {} is an inner grandchild: rotate at {} to make it outer",
			                               t.key(z), t.key(p)),
			                   8);
			YIELD_FROM(rotate(t, p, parentIsLeft, RB_ROTATE));
			z = p;
			p = t.parent(z);
		}
		co_yield t.message(std::format("Case 3: the uncle is black: recolour {} and {}, rotate at {}",
		                               t.key(p), t.key(g), t.key(g)),
		                   10);
		YIELD_FROM(recolour(t, p, BLACK, 10));
		YIELD_FROM(recolour(t, g, RED, 10));
		YIELD_FROM(rotate(t, g, !parentIsLeft, RB_ROTATE));
	}
	YIELD_FROM(recolour(t, t.root(), BLACK, 12));
}

// Restores the red-black rules after a black node was removed: x (maybe -1, below xParent) misses one
// black on its paths
Generator<Event> rbDeleteFix(StructureTracer& t, int x, int xParent) {
	while (x != t.root() && t.colour(x) == BLACK) {
		bool xIsLeft = x == t.left(xParent);
		int w = xIsLeft ? t.right(xParent) : t.left(xParent);
		co_yield t.mark(xParent, StructMarkKind::Focus, 20);
		if (t.colour(w) == RED) {
			co_yield t.message(
			    std::format("Case 1: the sibling {} is red: rotate it above {}", t.key(w), t.key(xParent)),
			    22);
			YIELD_FROM(recolour(t, w, BLACK, 23));
			YIELD_FROM(recolour(t, xParent, RED, 23));
			YIELD_FROM(rotate(t, xParent, xIsLeft, RB_ROTATE));
			w = xIsLeft ? t.right(xParent) : t.left(xParent);
		}
		int nearChild = xIsLeft ? t.left(w) : t.right(w);
		int farChild = xIsLeft ? t.right(w) : t.left(w);
		if (t.colour(nearChild) == BLACK && t.colour(farChild) == BLACK) {
			co_yield t.message(
			    std::format("Case 2: both children of the sibling {} are black: it turns red", t.key(w)), 24);
			YIELD_FROM(recolour(t, w, RED, 25));
			x = xParent;
			xParent = t.parent(x);
			continue;
		}
		if (t.colour(farChild) == BLACK) {
			co_yield t.message(
			    std::format("Case 3: the sibling {} has a red near child: rotate it outward", t.key(w)), 27);
			YIELD_FROM(recolour(t, nearChild, BLACK, 28));
			YIELD_FROM(recolour(t, w, RED, 28));
			YIELD_FROM(rotate(t, w, !xIsLeft, RB_ROTATE));
			w = xIsLeft ? t.right(xParent) : t.left(xParent);
			farChild = xIsLeft ? t.right(w) : t.left(w);
		}
		co_yield t.message(std::format("Case 4: the sibling {} has a red far child: recolour, rotate at {}",
		                               t.key(w), t.key(xParent)),
		                   29);
		YIELD_FROM(recolour(t, w, t.colour(xParent), 29));
		YIELD_FROM(recolour(t, xParent, BLACK, 29));
		YIELD_FROM(recolour(t, farChild, BLACK, 29));
		YIELD_FROM(rotate(t, xParent, xIsLeft, RB_ROTATE));
		x = t.root();
		xParent = -1;
	}
	YIELD_FROM(recolour(t, x, BLACK, 31));
}

Generator<Event> redBlackRun(StructureTracer& t, const std::vector<Operation>& operations) {
	for (const Operation& op : operations) {
		if (op.kind == StructOpKind::Insert) {
			co_yield t.op(op.kind, op.a, -1, 0);
			int created = -1;
			YIELD_FROM(insertLeaf(t, op.a, RB_LINES, created));
			if (created >= 0) {
				YIELD_FROM(rbInsertFix(t, created));
			}
		} else if (op.kind == StructOpKind::Find) {
			co_yield t.op(op.kind, op.a, -1, 37);
			YIELD_FROM(find(t, op.a, RB_LINES));
		} else if (op.kind == StructOpKind::Delete) {
			co_yield t.op(op.kind, op.a, -1, 13);
			Removal removal;
			bool removed = false;
			YIELD_FROM(deleteKey(t, op.a, RB_LINES, removal, removed));
			if (removed && removal.removedColour == BLACK) {
				co_yield t.message("A black node left its spot: fix the black heights", 18);
				YIELD_FROM(rbDeleteFix(t, removal.x, removal.xParent));
			}
		}
	}
}

} // namespace

std::vector<DataStructure> searchTreeStructures() {
	return {
	    {
	        .id = "bst",
	        .name = "Binary search tree",
	        .family = "Search trees",
	        .description =
	            "Every key in a node's left subtree is smaller and every key in its right subtree larger, so "
	            "a search walks one path down. Deleting a node with two children puts its successor (the "
	            "smallest key on its right) in its place. Nothing keeps it balanced: keys inserted in order "
	            "make a long path, and every operation then takes O(n).",
	        .pseudocode = {"insert(key):",
	                       "  p = nil; x = root",
	                       "  while x != nil:",
	                       "    if key == x.key: already there, stop",
	                       "    p = x; x = key < x.key ? x.left : x.right",
	                       "  z = new node(key); z.parent = p",
	                       "  if p == nil: root = z",
	                       "  else if key < p.key: p.left = z",
	                       "  else: p.right = z",
	                       "find(key):",
	                       "  x = root",
	                       "  while x != nil and key != x.key:",
	                       "    x = key < x.key ? x.left : x.right",
	                       "  return x  (nil: not there)",
	                       "delete(key):",
	                       "  z = find(key); if z == nil: stop",
	                       "  if z.left == nil: transplant(z, z.right)",
	                       "  else if z.right == nil: transplant(z, z.left)",
	                       "  else:",
	                       "    y = the smallest node under z.right",
	                       "    if y.parent != z:",
	                       "      transplant(y, y.right); y.right = z.right",
	                       "    transplant(z, y); y.left = z.left",
	                       "  free z",
	                       "transplant(u, v):",
	                       "  if u.parent == nil: root = v",
	                       "  else if u == u.parent.left: u.parent.left = v",
	                       "  else: u.parent.right = v",
	                       "  if v != nil: v.parent = u.parent"},
	        .time = "O(h): O(log n) to O(n)",
	        .space = "O(n)",
	        .kind = StructureKind::SearchTree,
	        .operations = "insert, delete, find",
	        .run = bstRun,
	    },
	    {
	        .id = "avl",
	        .name = "AVL tree",
	        .family = "Search trees",
	        .description =
	            "A search tree that keeps the heights of every node's two subtrees within one of each other. "
	            "After an insert or delete it walks back up, updating the heights (shown under the nodes, "
	            "with the balance left minus right); where a node is out of balance one or two rotations fix "
	            "it: the left-left, right-right, left-right and right-left cases. The height stays below "
	            "1.44 log n.",
	        .pseudocode = {"insert(key):",
	                       "  walk down from the root as in a search tree",
	                       "  add the new node z there (a leaf of height 1)",
	                       "  rebalanceUp(z.parent)",
	                       "delete(key):",
	                       "  find z with the key; stop if there is none",
	                       "  remove z as in a search tree (successor if two children)",
	                       "  rebalanceUp(the parent of the spot that changed)",
	                       "rebalanceUp(x):",
	                       "  while x != nil:",
	                       "    x.height = 1 + max(height(x.left), height(x.right))",
	                       "    b = height(x.left) - height(x.right)",
	                       "    if b > 1:  (left side too high)",
	                       "      if balance(x.left) < 0: rotateLeft(x.left)  (left-right)",
	                       "      rotateRight(x)  (left-left)",
	                       "    else if b < -1:  (right side too high)",
	                       "      if balance(x.right) > 0: rotateRight(x.right)  (right-left)",
	                       "      rotateLeft(x)  (right-right)",
	                       "    x = x.parent",
	                       "rotateLeft(x):",
	                       "  y = x.right; x.right = y.left",
	                       "  if y.left != nil: y.left.parent = x",
	                       "  y.parent = x.parent; y replaces x below it",
	                       "  y.left = x; x.parent = y",
	                       "  update the heights of x, then y",
	                       "rotateRight(x): the mirror image of rotateLeft",
	                       "find(key):",
	                       "  walk down: left if smaller, right if larger"},
	        .time = "O(log n)",
	        .space = "O(n)",
	        .kind = StructureKind::Avl,
	        .operations = "insert, delete, find",
	        .run = avlRun,
	    },
	    {
	        .id = "red_black",
	        .name = "Red-black tree",
	        .family = "Search trees",
	        .description =
	            "A search tree whose nodes are red or black: the root is black, a red node has no red child, "
	            "and every path from a node down to an empty spot passes the same number of black nodes. A "
	            "new node is red; recolouring and at most two rotations restore the rules. A delete that "
	            "takes out a black node leaves one path short of a black, fixed by the four delete cases. "
	            "The height stays below 2 log(n + 1).",
	        .pseudocode = {"insert(key):",
	                       "  add z as in a search tree; z is red",
	                       "  while z.parent is red:",
	                       "    p = z.parent; g = p.parent; u = the uncle (p's sibling)",
	                       "    if u is red:  (case 1)",
	                       "      p and u become black, g red",
	                       "      z = g",
	                       "    else:",
	                       "      if z is an inner grandchild:  (case 2)",
	                       "        rotate at p away from z's side; z = p",
	                       "      p becomes black, g red  (case 3)",
	                       "      rotate at g toward the uncle",
	                       "  the root becomes black",
	                       "delete(key):",
	                       "  find z with the key; stop if there is none",
	                       "  y = z, or z's successor if z has two children",
	                       "  x = the child that takes y's place (may be nil)",
	                       "  remove y; y takes z's place and colour",
	                       "  if y was black: fixDelete(x)",
	                       "fixDelete(x):",
	                       "  while x != root and x is black:",
	                       "    w = x's sibling",
	                       "    if w is red:  (case 1)",
	                       "      w black, x.parent red; rotate at x.parent toward x",
	                       "    if both children of w are black:  (case 2)",
	                       "      w becomes red; x = x.parent",
	                       "    else:",
	                       "      if w's far child is black:  (case 3)",
	                       "        near child black, w red; rotate at w away from x",
	                       "      w gets x.parent's colour; x.parent, far child black  (case 4)",
	                       "      rotate at x.parent toward x; x = root",
	                       "  x becomes black",
	                       "rotateLeft(x):",
	                       "  y = x.right; x.right = y.left; y.left.parent = x",
	                       "  y.parent = x.parent; y replaces x below it",
	                       "  y.left = x; x.parent = y",
	                       "rotateRight(x): the mirror image of rotateLeft",
	                       "find(key):",
	                       "  walk down: left if smaller, right if larger"},
	        .time = "O(log n)",
	        .space = "O(n)",
	        .kind = StructureKind::RedBlack,
	        .operations = "insert, delete, find",
	        .run = redBlackRun,
	    },
	};
}

} // namespace structures
