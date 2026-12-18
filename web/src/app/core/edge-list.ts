// Graphs as text, one edge per line: "A B 4" or "1 2 4" (from, to, an optional weight, default 1), as
// in the desktop app (src/core/edge_list.cpp). Nodes are names (A..Z, AA, ...; any letter case) or
// numbers counted from 1 (1 = A). Other lines: "directed" or "undirected", "start A", "goal J", a lone
// node "K" (a node without edges). '#' starts a comment; values may also be separated by commas.
import { Graph } from './graph';
import { scatterAndLayout } from './graph-layout';

export const MAX_LIST_WEIGHT = 999_999;

/** The seed of the scattered start of an imported graph's layout */
const LAYOUT_SEED = 1;

export interface EdgeListError {
  line: number; // counted from 1; 0 = the whole text
  message: string;
}

export interface EdgeList {
  graph: Graph; // the lines that could be read, with positions from the force-directed layout
  errors: EdgeListError[];
}

const isDigits = (s: string): boolean => /^[0-9]+$/.test(s);

/** A node name or number, or the reason it is not one */
function readNode(token: string): { node: number; error: string } {
  if (isDigits(token)) {
    const number = token.length > 6 ? 1_000_000 : Number(token);
    if (number < 1) return { node: -1, error: 'node numbers start at 1 (1 = A)' };
    if (number > Graph.MAX_NODES)
      return { node: -1, error: `node ${token} is past the limit of ${Graph.MAX_NODES} nodes` };
    return { node: number - 1, error: '' };
  }
  const node = Graph.nodeIndex(token);
  if (node < 0)
    return {
      node: -1,
      error: `"${token}" is not a node: use names (A, B, ..., AA) or numbers from 1`,
    };
  if (node >= Graph.MAX_NODES)
    return { node: -1, error: `node ${token} is past the limit of ${Graph.MAX_NODES} nodes` };
  return { node, error: '' };
}

function readWeight(token: string): number | null {
  const negative = token.startsWith('-');
  const digits = negative ? token.slice(1) : token;
  if (!isDigits(digits)) return null;
  // Longer numbers are out of range anyway
  const value = digits.length > 7 ? 10_000_000 : Number(digits);
  return negative ? -value : value;
}

/**
 * directed: unless a "directed" or "undirected" line says otherwise. Start and goal default to the
 * first and the last node.
 */
export function parseEdgeList(text: string, directed: boolean): EdgeList {
  const errors: EdgeListError[] = [];
  const edges: { from: number; to: number; weight: number }[] = [];
  let count = 0; // nodes: the highest one named + 1
  let start = -1;
  let goal = -1;
  text.split('\n').forEach((raw, index) => {
    const lineNumber = index + 1;
    const hash = raw.indexOf('#');
    const line = hash >= 0 ? raw.slice(0, hash) : raw;
    const words = line.split(/[ \t,\r]+/).filter((w) => w.length > 0);
    if (words.length === 0) return;
    const error = (message: string): void => {
      errors.push({ line: lineNumber, message });
    };
    const keyword = words[0].toLowerCase();
    if (words.length === 1 && (keyword === 'directed' || keyword === 'undirected')) {
      directed = keyword === 'directed';
      return;
    }
    if (keyword === 'start' || keyword === 'goal') {
      if (words.length !== 2) {
        error(`write "${keyword} A": one node`);
        return;
      }
      const node = readNode(words[1]);
      if (node.node < 0) {
        error(node.error);
        return;
      }
      if (keyword === 'start') start = node.node;
      else goal = node.node;
      count = Math.max(count, node.node + 1);
      return;
    }
    if (words.length > 3) {
      error('too many values: write "from to" or "from to weight"');
      return;
    }
    const from = readNode(words[0]);
    const to = words.length > 1 ? readNode(words[1]) : { node: 0, error: '' };
    if (from.node < 0 || to.node < 0) {
      error(from.node < 0 ? from.error : to.error);
      return;
    }
    if (words.length === 1) {
      count = Math.max(count, from.node + 1); // a node without edges
      return;
    }
    let weight = 1;
    if (words.length === 3) {
      const w = readWeight(words[2]);
      if (w === null) {
        error(`the weight "${words[2]}" is not a whole number`);
        return;
      }
      if (w < -MAX_LIST_WEIGHT || w > MAX_LIST_WEIGHT) {
        error(`the weight ${w} is out of range (${-MAX_LIST_WEIGHT} to ${MAX_LIST_WEIGHT})`);
        return;
      }
      weight = w;
    }
    if (from.node === to.node) {
      error(`an edge from ${Graph.nodeName(from.node)} to itself is not allowed`);
      return;
    }
    edges.push({ from: from.node, to: to.node, weight });
    count = Math.max(count, from.node + 1, to.node + 1);
  });
  if (count === 0 && errors.length === 0)
    errors.push({ line: 0, message: 'no edges or nodes found' });
  const g = new Graph();
  g.setDirected(directed);
  for (let i = 0; i < count; i++) g.addNode(0, 0);
  for (const e of edges) g.addEdge(e.from, e.to, e.weight);
  g.setStart(start >= 0 ? start : 0);
  g.setGoal(goal >= 0 ? goal : Math.max(0, count - 1));
  scatterAndLayout(g, LAYOUT_SEED);
  return { graph: g, errors };
}

/**
 * The graph in the format above (direction, start, goal, the edges in order, then nodes without
 * edges); parsing it gives the same graph except for the positions
 */
export function formatEdgeList(graph: Graph): string {
  let out = '# Algorithm Visualizer graph: one edge per line, "from to weight"\n';
  out += graph.directed() ? 'directed\n' : 'undirected\n';
  if (graph.nodeCount() > 0) {
    out += `start ${Graph.nodeName(graph.start())}\ngoal ${Graph.nodeName(graph.goal())}\n`;
  }
  const joined = new Array<boolean>(graph.nodeCount()).fill(false);
  for (const e of graph.edges()) {
    out += `${Graph.nodeName(e.from)} ${Graph.nodeName(e.to)} ${e.weight}\n`;
    joined[e.from] = joined[e.to] = true;
  }
  for (let v = 0; v < graph.nodeCount(); v++) {
    if (!joined[v]) out += Graph.nodeName(v) + '\n';
  }
  return out;
}
