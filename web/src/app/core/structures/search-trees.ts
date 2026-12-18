// Binary search trees: plain (insert, find, delete with its three cases), AVL (heights and the four
// rotation cases) and red-black (recolouring and rotations on insert and delete)
// (src/core/structures/search_trees.cpp)
import {
  BLACK,
  COLOUR_LABEL,
  HEIGHT_LABEL,
  RED,
  StructLinkKind,
  StructMarkKind,
  StructOpKind,
  StructureTracer,
} from '../structure-state';
import { DataStructure, Operation, Run, StructureKind } from './common';

const { Left, Right, Parent } = StructLinkKind;

/** The pseudocode lines a tree's shared steps point to (each tree words them differently) */
interface TreeLines {
  descend: number; // compare on the way down to insert
  already: number; // the key is there already
  create: number; // new node and its parent link
  attachRoot: number; // the new node is the root
  attachLeft: number; // ... or its parent's left child
  attachRight: number; // ... or right child
  findWalk: number; // compare while finding
  findResult: number; // found or not
  deleteFind: number; // compare while finding the node to delete, and "not there"
  noLeft: number; // delete: no left child (or no children)
  noRight: number; // delete: no right child
  twoChildren: number; // delete: two children
  successor: number; // walking to the successor
  successorMove: number; // the successor leaves its spot
  replace: number; // the successor takes the node's place
  free: number; // the node is freed
  transplantRoot: number;
  transplantLeft: number;
  transplantRight: number;
  transplantParent: number;
  keepColour: boolean; // red-black: the successor takes the removed node's colour
}

interface RotateLines {
  pivotLeft: number; // a left rotation starts
  pivotRight: number; // a right rotation starts
  inner: number; // x's link to y's inner subtree
  innerParent: number;
  up: number; // y takes x's place below x's parent
  down: number; // x becomes y's child
  heights: number; // -1 = no heights
}

const BST_LINES: TreeLines = {
  descend: 3,
  already: 3,
  create: 5,
  attachRoot: 6,
  attachLeft: 7,
  attachRight: 8,
  findWalk: 11,
  findResult: 13,
  deleteFind: 15,
  noLeft: 16,
  noRight: 17,
  twoChildren: 18,
  successor: 19,
  successorMove: 21,
  replace: 22,
  free: 23,
  transplantRoot: 25,
  transplantLeft: 26,
  transplantRight: 27,
  transplantParent: 28,
  keepColour: false,
};

const AVL_LINES: TreeLines = {
  descend: 1,
  already: 1,
  create: 2,
  attachRoot: 2,
  attachLeft: 2,
  attachRight: 2,
  findWalk: 27,
  findResult: 27,
  deleteFind: 5,
  noLeft: 6,
  noRight: 6,
  twoChildren: 6,
  successor: 6,
  successorMove: 6,
  replace: 6,
  free: 6,
  transplantRoot: 6,
  transplantLeft: 6,
  transplantRight: 6,
  transplantParent: 6,
  keepColour: false,
};

const AVL_ROTATE: RotateLines = {
  pivotLeft: 19,
  pivotRight: 25,
  inner: 20,
  innerParent: 21,
  up: 22,
  down: 23,
  heights: 24,
};

const RB_LINES: TreeLines = {
  descend: 1,
  already: 1,
  create: 1,
  attachRoot: 1,
  attachLeft: 1,
  attachRight: 1,
  findWalk: 38,
  findResult: 38,
  deleteFind: 14,
  noLeft: 15,
  noRight: 15,
  twoChildren: 15,
  successor: 15,
  successorMove: 17,
  replace: 17,
  free: 17,
  transplantRoot: 17,
  transplantLeft: 17,
  transplantRight: 17,
  transplantParent: 17,
  keepColour: true,
};

const RB_ROTATE: RotateLines = {
  pivotLeft: 32,
  pivotRight: 36,
  inner: 33,
  innerParent: 33,
  up: 34,
  down: 35,
  heights: -1,
};

interface SearchResult {
  found: number; // the node with the key, -1 = none
  last: number; // the last node compared (the parent of a new leaf)
}

/** Walks down from the root, comparing the key with each node on the way */
function* search(t: StructureTracer, key: number, line: number, out: SearchResult): Run {
  out.found = -1;
  out.last = -1;
  let x = t.root();
  while (x >= 0) {
    yield t.compareNode(key, x, line);
    if (key === t.key(x)) {
      out.found = x;
      return;
    }
    out.last = x;
    x = key < t.key(x) ? t.left(x) : t.right(x);
  }
}

/** Adds key as a new leaf; created.node = its id, or -1 when the key is there already */
function* insertLeaf(
  t: StructureTracer,
  key: number,
  lines: TreeLines,
  created: { node: number },
): Run {
  created.node = -1;
  const s: SearchResult = { found: -1, last: -1 };
  yield* search(t, key, lines.descend, s);
  if (s.found >= 0) {
    yield t.message(`${key} is already in the tree`, lines.already);
    return;
  }
  const z = t.nodeCount();
  yield t.newNode(key, lines.create);
  if (s.last < 0) {
    yield t.setRoot(z, lines.attachRoot);
  } else {
    yield t.setLink(z, Parent, s.last, lines.create);
    if (key < t.key(s.last)) yield t.setLink(s.last, Left, z, lines.attachLeft);
    else yield t.setLink(s.last, Right, z, lines.attachRight);
  }
  created.node = z;
}

function* find(t: StructureTracer, key: number, lines: TreeLines): Run {
  const s: SearchResult = { found: -1, last: -1 };
  yield* search(t, key, lines.findWalk, s);
  if (s.found >= 0) yield t.mark(s.found, StructMarkKind.Found, lines.findResult);
  else yield t.message(`${key} is not in the tree`, lines.findResult);
}

/** Puts v (a subtree, or -1) where u is below u's parent */
function* transplant(t: StructureTracer, u: number, v: number, lines: TreeLines): Run {
  const p = t.parent(u);
  if (p < 0) yield t.setRoot(v, lines.transplantRoot);
  else if (t.left(p) === u) yield t.setLink(p, Left, v, lines.transplantLeft);
  else yield t.setLink(p, Right, v, lines.transplantRight);
  if (v >= 0) yield t.setLink(v, Parent, p, lines.transplantParent);
}

interface Removal {
  x: number; // the subtree that moved into the removed node's spot (may be -1)
  xParent: number; // its parent after the removal
  removedColour: number;
  start: number; // the lowest node whose subtree changed (AVL retraces from here)
}

/** Takes node z out of the tree (the three cases), then frees it */
function* removeNode(t: StructureTracer, z: number, lines: TreeLines, out: Removal): Run {
  out.x = -1;
  out.xParent = -1;
  out.start = -1;
  out.removedColour = t.colour(z);
  const key = t.key(z);
  if (t.left(z) < 0 || t.right(z) < 0) {
    const leaf = t.left(z) < 0 && t.right(z) < 0;
    const child = t.left(z) < 0 ? t.right(z) : t.left(z);
    const line = t.left(z) < 0 ? lines.noLeft : lines.noRight;
    yield t.message(
      leaf
        ? `${key} has no children: just take it out`
        : `${key} has one child: the child takes its place`,
      line,
    );
    out.x = child;
    out.xParent = t.parent(z);
    out.start = t.parent(z);
    yield* transplant(t, z, child, lines);
  } else {
    yield t.message(
      `${key} has two children: the smallest key on its right side takes its place`,
      lines.twoChildren,
    );
    let y = t.right(z);
    yield t.mark(y, StructMarkKind.Path, lines.successor);
    while (t.left(y) >= 0) {
      y = t.left(y);
      yield t.mark(y, StructMarkKind.Path, lines.successor);
    }
    yield t.mark(y, StructMarkKind.Focus, lines.successor);
    out.removedColour = t.colour(y);
    out.x = t.right(y);
    if (t.parent(y) === z) {
      out.xParent = y;
      out.start = y;
    } else {
      out.xParent = t.parent(y);
      out.start = t.parent(y);
      yield* transplant(t, y, t.right(y), lines);
      yield t.setLink(y, Right, t.right(z), lines.successorMove);
      yield t.setLink(t.right(y), Parent, y, lines.successorMove);
    }
    yield* transplant(t, z, y, lines);
    yield t.setLink(y, Left, t.left(z), lines.replace);
    yield t.setLink(t.left(y), Parent, y, lines.replace);
    if (lines.keepColour && t.colour(y) !== t.colour(z)) {
      yield t.setInfo(y, COLOUR_LABEL, t.colour(z), lines.replace);
    }
  }
  yield t.freeNode(z, lines.free);
}

/** The node's height from its children's, if it changed */
function* updateHeight(t: StructureTracer, x: number, line: number): Run {
  const h = 1 + Math.max(t.height(t.left(x)), t.height(t.right(x)));
  if (h !== t.height(x)) yield t.setInfo(x, HEIGHT_LABEL, h, line);
}

/** Left rotation at x: its right child y comes up and x becomes y's left child (right: the mirror) */
function* rotate(t: StructureTracer, x: number, leftRotation: boolean, lines: RotateLines): Run {
  const inner = leftRotation ? Left : Right;
  const outer = leftRotation ? Right : Left;
  const y = t.link(x, outer);
  yield t.mark(x, StructMarkKind.Pivot, leftRotation ? lines.pivotLeft : lines.pivotRight);
  const b = t.link(y, inner);
  yield t.setLink(x, outer, b, lines.inner);
  if (b >= 0) yield t.setLink(b, Parent, x, lines.innerParent);
  const p = t.parent(x);
  yield t.setLink(y, Parent, p, lines.up);
  if (p < 0) yield t.setRoot(y, lines.up);
  else if (t.left(p) === x) yield t.setLink(p, Left, y, lines.up);
  else yield t.setLink(p, Right, y, lines.up);
  yield t.setLink(y, inner, x, lines.down);
  yield t.setLink(x, Parent, y, lines.down);
  if (lines.heights >= 0) {
    yield* updateHeight(t, x, lines.heights);
    yield* updateHeight(t, y, lines.heights);
  }
}

// Plain search tree ------------------------------------------------------------------------------

function* deleteKey(
  t: StructureTracer,
  key: number,
  lines: TreeLines,
  removal: Removal,
  result: { removed: boolean },
): Run {
  result.removed = false;
  const s: SearchResult = { found: -1, last: -1 };
  yield* search(t, key, lines.deleteFind, s);
  if (s.found < 0) {
    yield t.message(`${key} is not in the tree`, lines.deleteFind);
    return;
  }
  yield t.mark(s.found, StructMarkKind.Found, lines.deleteFind);
  yield* removeNode(t, s.found, lines, removal);
  result.removed = true;
}

const newRemoval = (): Removal => ({ x: -1, xParent: -1, removedColour: BLACK, start: -1 });

function* bstRun(t: StructureTracer, operations: readonly Operation[]): Run {
  for (const op of operations) {
    if (op.kind === StructOpKind.Insert) {
      yield t.op(op.kind, op.a, -1, 0);
      yield* insertLeaf(t, op.a, BST_LINES, { node: -1 });
    } else if (op.kind === StructOpKind.Find) {
      yield t.op(op.kind, op.a, -1, 9);
      yield* find(t, op.a, BST_LINES);
    } else if (op.kind === StructOpKind.Delete) {
      yield t.op(op.kind, op.a, -1, 14);
      yield* deleteKey(t, op.a, BST_LINES, newRemoval(), { removed: false });
    }
  }
}

// AVL --------------------------------------------------------------------------------------------

/** From x up to the root: update each height and rotate where the two sides differ by more than one */
function* avlRebalance(t: StructureTracer, x: number): Run {
  while (x >= 0) {
    yield t.mark(x, StructMarkKind.Focus, 9);
    yield* updateHeight(t, x, 10);
    const balance = t.height(t.left(x)) - t.height(t.right(x));
    let top = x;
    if (balance > 1) {
      const l = t.left(x);
      if (t.height(t.left(l)) - t.height(t.right(l)) < 0) {
        yield t.message(
          `Left-right case at ${t.key(x)}: rotate ${t.key(l)} left, then ${t.key(x)} right`,
          13,
        );
        yield* rotate(t, l, true, AVL_ROTATE);
      } else {
        yield t.message(`Left-left case at ${t.key(x)}: rotate it right`, 14);
      }
      yield* rotate(t, x, false, AVL_ROTATE);
      top = t.parent(x);
    } else if (balance < -1) {
      const r = t.right(x);
      if (t.height(t.left(r)) - t.height(t.right(r)) > 0) {
        yield t.message(
          `Right-left case at ${t.key(x)}: rotate ${t.key(r)} right, then ${t.key(x)} left`,
          16,
        );
        yield* rotate(t, r, false, AVL_ROTATE);
      } else {
        yield t.message(`Right-right case at ${t.key(x)}: rotate it left`, 17);
      }
      yield* rotate(t, x, true, AVL_ROTATE);
      top = t.parent(x);
    }
    x = t.parent(top);
  }
}

function* avlRun(t: StructureTracer, operations: readonly Operation[]): Run {
  for (const op of operations) {
    if (op.kind === StructOpKind.Insert) {
      yield t.op(op.kind, op.a, -1, 0);
      const created = { node: -1 };
      yield* insertLeaf(t, op.a, AVL_LINES, created);
      if (created.node >= 0) yield* avlRebalance(t, t.parent(created.node));
    } else if (op.kind === StructOpKind.Find) {
      yield t.op(op.kind, op.a, -1, 26);
      yield* find(t, op.a, AVL_LINES);
    } else if (op.kind === StructOpKind.Delete) {
      yield t.op(op.kind, op.a, -1, 4);
      const removal = newRemoval();
      const result = { removed: false };
      yield* deleteKey(t, op.a, AVL_LINES, removal, result);
      if (result.removed) yield* avlRebalance(t, removal.start);
    }
  }
}

// Red-black --------------------------------------------------------------------------------------

function* recolour(t: StructureTracer, node: number, colour: number, line: number): Run {
  if (node >= 0 && t.colour(node) !== colour) yield t.setInfo(node, COLOUR_LABEL, colour, line);
}

/** Restores the red-black rules after a red leaf z was added */
function* rbInsertFix(t: StructureTracer, z: number): Run {
  while (t.colour(t.parent(z)) === RED) {
    let p = t.parent(z);
    const g = t.parent(p); // p is red, so it is not the root
    const parentIsLeft = t.left(g) === p;
    const uncle = parentIsLeft ? t.right(g) : t.left(g);
    yield t.mark(z, StructMarkKind.Focus, 2);
    if (t.colour(uncle) === RED) {
      yield t.message(
        `Case 1: the uncle ${t.key(uncle)} is red: recolour ${t.key(p)}, ${t.key(uncle)} and ${t.key(g)}`,
        4,
      );
      yield* recolour(t, p, BLACK, 5);
      yield* recolour(t, uncle, BLACK, 5);
      yield* recolour(t, g, RED, 5);
      z = g;
      continue;
    }
    const inner = parentIsLeft ? z === t.right(p) : z === t.left(p);
    if (inner) {
      yield t.message(
        `Case 2: ${t.key(z)} is an inner grandchild: rotate at ${t.key(p)} to make it outer`,
        8,
      );
      yield* rotate(t, p, parentIsLeft, RB_ROTATE);
      z = p;
      p = t.parent(z);
    }
    yield t.message(
      `Case 3: the uncle is black: recolour ${t.key(p)} and ${t.key(g)}, rotate at ${t.key(g)}`,
      10,
    );
    yield* recolour(t, p, BLACK, 10);
    yield* recolour(t, g, RED, 10);
    yield* rotate(t, g, !parentIsLeft, RB_ROTATE);
  }
  yield* recolour(t, t.root(), BLACK, 12);
}

/**
 * Restores the red-black rules after a black node was removed: x (maybe -1, below xParent) misses
 * one black on its paths
 */
function* rbDeleteFix(t: StructureTracer, x: number, xParent: number): Run {
  while (x !== t.root() && t.colour(x) === BLACK) {
    const xIsLeft = x === t.left(xParent);
    let w = xIsLeft ? t.right(xParent) : t.left(xParent);
    yield t.mark(xParent, StructMarkKind.Focus, 20);
    if (t.colour(w) === RED) {
      yield t.message(
        `Case 1: the sibling ${t.key(w)} is red: rotate it above ${t.key(xParent)}`,
        22,
      );
      yield* recolour(t, w, BLACK, 23);
      yield* recolour(t, xParent, RED, 23);
      yield* rotate(t, xParent, xIsLeft, RB_ROTATE);
      w = xIsLeft ? t.right(xParent) : t.left(xParent);
    }
    const nearChild = xIsLeft ? t.left(w) : t.right(w);
    let farChild = xIsLeft ? t.right(w) : t.left(w);
    if (t.colour(nearChild) === BLACK && t.colour(farChild) === BLACK) {
      yield t.message(
        `Case 2: both children of the sibling ${t.key(w)} are black: it turns red`,
        24,
      );
      yield* recolour(t, w, RED, 25);
      x = xParent;
      xParent = t.parent(x);
      continue;
    }
    if (t.colour(farChild) === BLACK) {
      yield t.message(
        `Case 3: the sibling ${t.key(w)} has a red near child: rotate it outward`,
        27,
      );
      yield* recolour(t, nearChild, BLACK, 28);
      yield* recolour(t, w, RED, 28);
      yield* rotate(t, w, !xIsLeft, RB_ROTATE);
      w = xIsLeft ? t.right(xParent) : t.left(xParent);
      farChild = xIsLeft ? t.right(w) : t.left(w);
    }
    yield t.message(
      `Case 4: the sibling ${t.key(w)} has a red far child: recolour, rotate at ${t.key(xParent)}`,
      29,
    );
    yield* recolour(t, w, t.colour(xParent), 29);
    yield* recolour(t, xParent, BLACK, 29);
    yield* recolour(t, farChild, BLACK, 29);
    yield* rotate(t, xParent, xIsLeft, RB_ROTATE);
    x = t.root();
    xParent = -1;
  }
  yield* recolour(t, x, BLACK, 31);
}

function* redBlackRun(t: StructureTracer, operations: readonly Operation[]): Run {
  for (const op of operations) {
    if (op.kind === StructOpKind.Insert) {
      yield t.op(op.kind, op.a, -1, 0);
      const created = { node: -1 };
      yield* insertLeaf(t, op.a, RB_LINES, created);
      if (created.node >= 0) yield* rbInsertFix(t, created.node);
    } else if (op.kind === StructOpKind.Find) {
      yield t.op(op.kind, op.a, -1, 37);
      yield* find(t, op.a, RB_LINES);
    } else if (op.kind === StructOpKind.Delete) {
      yield t.op(op.kind, op.a, -1, 13);
      const removal = newRemoval();
      const result = { removed: false };
      yield* deleteKey(t, op.a, RB_LINES, removal, result);
      if (result.removed && removal.removedColour === BLACK) {
        yield t.message('A black node left its spot: fix the black heights', 18);
        yield* rbDeleteFix(t, removal.x, removal.xParent);
      }
    }
  }
}

export const searchTreeStructures: DataStructure[] = [
  {
    id: 'bst',
    name: 'Binary search tree',
    family: 'Search trees',
    description:
      "Every key in a node's left subtree is smaller and every key in its right subtree larger, so " +
      'a search walks one path down. Deleting a node with two children puts its successor (the ' +
      'smallest key on its right) in its place. Nothing keeps it balanced: keys inserted in order ' +
      'make a long path, and every operation then takes O(n).',
    pseudocode: [
      'insert(key):',
      '  p = nil; x = root',
      '  while x != nil:',
      '    if key == x.key: already there, stop',
      '    p = x; x = key < x.key ? x.left : x.right',
      '  z = new node(key); z.parent = p',
      '  if p == nil: root = z',
      '  else if key < p.key: p.left = z',
      '  else: p.right = z',
      'find(key):',
      '  x = root',
      '  while x != nil and key != x.key:',
      '    x = key < x.key ? x.left : x.right',
      '  return x  (nil: not there)',
      'delete(key):',
      '  z = find(key); if z == nil: stop',
      '  if z.left == nil: transplant(z, z.right)',
      '  else if z.right == nil: transplant(z, z.left)',
      '  else:',
      '    y = the smallest node under z.right',
      '    if y.parent != z:',
      '      transplant(y, y.right); y.right = z.right',
      '    transplant(z, y); y.left = z.left',
      '  free z',
      'transplant(u, v):',
      '  if u.parent == nil: root = v',
      '  else if u == u.parent.left: u.parent.left = v',
      '  else: u.parent.right = v',
      '  if v != nil: v.parent = u.parent',
    ],
    time: 'O(h): O(log n) to O(n)',
    space: 'O(n)',
    kind: StructureKind.SearchTree,
    operations: 'insert, delete, find',
    run: bstRun,
  },
  {
    id: 'avl',
    name: 'AVL tree',
    family: 'Search trees',
    description:
      "A search tree that keeps the heights of every node's two subtrees within one of each other. " +
      'After an insert or delete it walks back up, updating the heights (shown under the nodes, ' +
      'with the balance left minus right); where a node is out of balance one or two rotations fix ' +
      'it: the left-left, right-right, left-right and right-left cases. The height stays below ' +
      '1.44 log n.',
    pseudocode: [
      'insert(key):',
      '  walk down from the root as in a search tree',
      '  add the new node z there (a leaf of height 1)',
      '  rebalanceUp(z.parent)',
      'delete(key):',
      '  find z with the key; stop if there is none',
      '  remove z as in a search tree (successor if two children)',
      '  rebalanceUp(the parent of the spot that changed)',
      'rebalanceUp(x):',
      '  while x != nil:',
      '    x.height = 1 + max(height(x.left), height(x.right))',
      '    b = height(x.left) - height(x.right)',
      '    if b > 1:  (left side too high)',
      '      if balance(x.left) < 0: rotateLeft(x.left)  (left-right)',
      '      rotateRight(x)  (left-left)',
      '    else if b < -1:  (right side too high)',
      '      if balance(x.right) > 0: rotateRight(x.right)  (right-left)',
      '      rotateLeft(x)  (right-right)',
      '    x = x.parent',
      'rotateLeft(x):',
      '  y = x.right; x.right = y.left',
      '  if y.left != nil: y.left.parent = x',
      '  y.parent = x.parent; y replaces x below it',
      '  y.left = x; x.parent = y',
      '  update the heights of x, then y',
      'rotateRight(x): the mirror image of rotateLeft',
      'find(key):',
      '  walk down: left if smaller, right if larger',
    ],
    time: 'O(log n)',
    space: 'O(n)',
    kind: StructureKind.Avl,
    operations: 'insert, delete, find',
    run: avlRun,
  },
  {
    id: 'red_black',
    name: 'Red-black tree',
    family: 'Search trees',
    description:
      'A search tree whose nodes are red or black: the root is black, a red node has no red child, ' +
      'and every path from a node down to an empty spot passes the same number of black nodes. A ' +
      'new node is red; recolouring and at most two rotations restore the rules. A delete that ' +
      'takes out a black node leaves one path short of a black, fixed by the four delete cases. ' +
      'The height stays below 2 log(n + 1).',
    pseudocode: [
      'insert(key):',
      '  add z as in a search tree; z is red',
      '  while z.parent is red:',
      "    p = z.parent; g = p.parent; u = the uncle (p's sibling)",
      '    if u is red:  (case 1)',
      '      p and u become black, g red',
      '      z = g',
      '    else:',
      '      if z is an inner grandchild:  (case 2)',
      "        rotate at p away from z's side; z = p",
      '      p becomes black, g red  (case 3)',
      '      rotate at g toward the uncle',
      '  the root becomes black',
      'delete(key):',
      '  find z with the key; stop if there is none',
      "  y = z, or z's successor if z has two children",
      "  x = the child that takes y's place (may be nil)",
      "  remove y; y takes z's place and colour",
      '  if y was black: fixDelete(x)',
      'fixDelete(x):',
      '  while x != root and x is black:',
      "    w = x's sibling",
      '    if w is red:  (case 1)',
      '      w black, x.parent red; rotate at x.parent toward x',
      '    if both children of w are black:  (case 2)',
      '      w becomes red; x = x.parent',
      '    else:',
      "      if w's far child is black:  (case 3)",
      '        near child black, w red; rotate at w away from x',
      "      w gets x.parent's colour; x.parent, far child black  (case 4)",
      '      rotate at x.parent toward x; x = root',
      '  x becomes black',
      'rotateLeft(x):',
      '  y = x.right; x.right = y.left; y.left.parent = x',
      '  y.parent = x.parent; y replaces x below it',
      '  y.left = x; x.parent = y',
      'rotateRight(x): the mirror image of rotateLeft',
      'find(key):',
      '  walk down: left if smaller, right if larger',
    ],
    time: 'O(log n)',
    space: 'O(n)',
    kind: StructureKind.RedBlack,
    operations: 'insert, delete, find',
    run: redBlackRun,
  },
];
