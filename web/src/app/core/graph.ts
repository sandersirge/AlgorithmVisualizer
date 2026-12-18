// Graphs for the graph view, as in the desktop app (inc/core/graph.hpp, src/core/graph.cpp). Node
// positions are 32-bit floats there; Math.fround keeps the same rounding here, so a preset with the
// same seed gives the same graph in both apps.
import { Rng } from './random';
import { Arc, SearchSpace } from './search-space';

export interface GraphNode {
  x: number; // position in [0, 1] x [0, 1] (the view scales it to the drawing area)
  y: number;
}

export interface GraphEdge {
  from: number;
  to: number;
  weight: number;
}

const f = Math.fround;
const clamp = (v: number, lo: number, hi: number): number => Math.min(Math.max(v, lo), hi);
const clampFloat = (v: number): number => f(clamp(f(v), 0, 1));

/**
 * A graph of up to 200 nodes (named A..Z, then AA, AB, ... as spreadsheet columns) with weighted
 * edges, directed or undirected. Implements SearchSpace so the path searches of the grid also run on
 * it.
 */
export class Graph implements SearchSpace {
  /** At most 254: the all-pairs events keep a next hop + 1 in a byte (Event.flags) */
  static readonly MAX_NODES = 200;

  private nodes_: GraphNode[] = [];
  private edges_: GraphEdge[] = [];
  private directed_ = false;
  private start_ = 0;
  private goal_ = 0;

  nodes(): readonly Readonly<GraphNode>[] {
    return this.nodes_;
  }
  edges(): readonly Readonly<GraphEdge>[] {
    return this.edges_;
  }
  edgeCount(): number {
    return this.edges_.length;
  }

  static nodeName(node: number): string {
    if (node < 0) return String(node);
    // Spreadsheet columns: A..Z, AA..AZ, BA, ... (bijective base 26)
    let name = '';
    for (let n = node + 1; n > 0; n = Math.trunc((n - 1) / 26)) {
      name = String.fromCharCode(65 + ((n - 1) % 26)) + name;
    }
    return name;
  }

  /** The node of a name (any letter case), or -1: the inverse of nodeName */
  static nodeIndex(name: string): number {
    if (name.length === 0 || name.length > 4) return -1;
    let n = 0;
    for (const c of name.toUpperCase()) {
      if (c < 'A' || c > 'Z') return -1;
      n = n * 26 + (c.charCodeAt(0) - 64);
    }
    return n - 1;
  }

  directed(): boolean {
    return this.directed_;
  }
  setDirected(directed: boolean): void {
    this.directed_ = directed;
  }

  /** Returns the new node, or -1 when the graph is full */
  addNode(x: number, y: number): number {
    if (this.nodeCount() >= Graph.MAX_NODES) return -1;
    this.nodes_.push({ x: clampFloat(x), y: clampFloat(y) });
    return this.nodeCount() - 1;
  }

  moveNode(node: number, x: number, y: number): void {
    this.nodes_[node] = { x: clampFloat(x), y: clampFloat(y) };
  }

  /** Removes the node and its edges; later nodes move down by one */
  removeNode(node: number): void {
    this.edges_ = this.edges_.filter((e) => e.from !== node && e.to !== node);
    for (const e of this.edges_) {
      if (e.from > node) e.from--;
      if (e.to > node) e.to--;
    }
    this.nodes_.splice(node, 1);
    const shift = (n: number): number => {
      if (n === node) {
        n = 0;
      } else if (n > node) {
        n--;
      }
      return clamp(n, 0, Math.max(0, this.nodeCount() - 1));
    };
    this.start_ = shift(this.start_);
    this.goal_ = shift(this.goal_);
  }

  /**
   * Adds an edge, or changes the weight of an existing edge between the same nodes. Returns its id.
   * Edges from a node to itself are ignored (-1).
   */
  addEdge(from: number, to: number, weight: number): number {
    if (from === to || from < 0 || to < 0) return -1;
    const existing = this.findEdge(from, to);
    // Only an edge in the same direction is the same edge for a directed graph
    if (existing !== -1 && (!this.directed_ || this.edges_[existing].from === from)) {
      this.edges_[existing].weight = weight;
      return existing;
    }
    this.edges_.push({ from, to, weight });
    return this.edgeCount() - 1;
  }

  setWeight(edge: number, weight: number): void {
    this.edges_[edge].weight = weight;
  }

  removeEdge(edge: number): void {
    this.edges_.splice(edge, 1);
  }

  /** The edge from -> to (either direction when undirected), or -1 */
  findEdge(from: number, to: number): number {
    for (let e = 0; e < this.edgeCount(); e++) {
      const edge = this.edges_[e];
      if (
        (edge.from === from && edge.to === to) ||
        (!this.directed_ && edge.from === to && edge.to === from)
      ) {
        return e;
      }
    }
    return -1;
  }

  hasNegativeWeight(): boolean {
    return this.edges_.some((e) => e.weight < 0);
  }

  /** Euclidean length of an edge in "distance units" (100 = the width of the view) */
  length(from: number, to: number): number {
    const a = this.nodes_[from];
    const b = this.nodes_[to];
    return 100.0 * Math.hypot(f(a.x - b.x), f(a.y - b.y));
  }

  start(): number {
    return this.start_;
  }
  goal(): number {
    return this.goal_;
  }
  setStart(node: number): void {
    this.start_ = node;
  }
  setGoal(node: number): void {
    this.goal_ = node;
  }

  /** Same nodes (and positions), edges, direction, start and goal */
  equals(other: Graph): boolean {
    return (
      this.nodes_.length === other.nodes_.length &&
      this.nodes_.every((n, i) => n.x === other.nodes_[i].x && n.y === other.nodes_[i].y) &&
      this.edges_.length === other.edges_.length &&
      this.edges_.every(
        (e, i) =>
          e.from === other.edges_[i].from &&
          e.to === other.edges_[i].to &&
          e.weight === other.edges_[i].weight,
      ) &&
      this.directed_ === other.directed_ &&
      this.start_ === other.start_ &&
      this.goal_ === other.goal_
    );
  }

  /** A deep copy (the desktop app copies graphs by value) */
  clone(): Graph {
    const g = new Graph();
    g.nodes_ = this.nodes_.map((n) => ({ ...n }));
    g.edges_ = this.edges_.map((e) => ({ ...e }));
    g.directed_ = this.directed_;
    g.start_ = this.start_;
    g.goal_ = this.goal_;
    return g;
  }

  // SearchSpace
  nodeCount(): number {
    return this.nodes_.length;
  }

  neighbors(u: number): Arc[] {
    const out: Arc[] = [];
    for (let e = 0; e < this.edgeCount(); e++) {
      const edge = this.edges_[e];
      if (edge.from === u) {
        out.push({ to: edge.to, cost: edge.weight, edge: e });
      } else if (!this.directed_ && edge.to === u) {
        out.push({ to: edge.from, cost: edge.weight, edge: e });
      }
    }
    return out;
  }

  predecessors(u: number): Arc[] {
    if (!this.directed_) return this.neighbors(u);
    const out: Arc[] = [];
    for (let e = 0; e < this.edgeCount(); e++) {
      const edge = this.edges_[e];
      if (edge.to === u) out.push({ to: edge.from, cost: edge.weight, edge: e });
    }
    return out;
  }

  /**
   * floor(straight-line distance * the smallest weight per length of any edge): never more than the
   * real cost, and consistent. 0 when there are negative weights.
   */
  heuristic(u: number, goal: number): number {
    let ratio = -1;
    for (const edge of this.edges_) {
      if (edge.weight < 0) return 0;
      const len = this.length(edge.from, edge.to);
      if (len > 1e-9) {
        const r = edge.weight / len;
        ratio = ratio < 0 ? r : Math.min(ratio, r);
      }
    }
    if (ratio <= 0) return 0;
    // A hair less than the exact ratio, so rounding never makes the estimate too large
    return Math.floor(ratio * (1.0 - 1e-9) * this.length(u, goal));
  }
}

// ---- Presets -------------------------------------------------------------------------------------

/** Ready-made graphs */
export enum GraphPreset {
  Random, // nodes connected to their nearest neighbours, weights about their length
  Mesh, // a jittered grid of nodes with random weights
  Dag, // layers from left to right, edges only to the right (directed)
  NegativeEdges, // directed, some negative weights but no negative cycle
  NegativeCycle, // like NegativeEdges plus one cycle of negative total weight
  TwoParts, // two separate components
  FlowNetwork, // directed, layers from the source (left) to the sink (right), weights = capacities
  Bipartite, // undirected, two columns with edges only between them
  Euler, // a random closed walk (every edge once): every degree even, or in = out when directed
  // Appended later (the order above keeps the parity fixture's preset numbers)
  LargeRandom, // like Random, with at least LARGE_RANDOM_NODES nodes
  GridMesh, // a square lattice without jitter, edges to the right and down, random weights
}

/** The fewest nodes of the LargeRandom preset */
export const LARGE_RANDOM_NODES = 60;

export const ALL_PRESETS: readonly GraphPreset[] = [
  GraphPreset.Random,
  GraphPreset.Mesh,
  GraphPreset.Dag,
  GraphPreset.NegativeEdges,
  GraphPreset.NegativeCycle,
  GraphPreset.TwoParts,
  GraphPreset.FlowNetwork,
  GraphPreset.Bipartite,
  GraphPreset.Euler,
  GraphPreset.LargeRandom,
  GraphPreset.GridMesh,
];

export function presetName(preset: GraphPreset): string {
  switch (preset) {
    case GraphPreset.Random:
      return 'Random (nearest neighbours)';
    case GraphPreset.Mesh:
      return 'Mesh';
    case GraphPreset.Dag:
      return 'DAG (directed, no cycles)';
    case GraphPreset.NegativeEdges:
      return 'Negative weights';
    case GraphPreset.NegativeCycle:
      return 'Negative cycle';
    case GraphPreset.TwoParts:
      return 'Two components';
    case GraphPreset.FlowNetwork:
      return 'Flow network (source to sink)';
    case GraphPreset.Bipartite:
      return 'Bipartite (two columns)';
    case GraphPreset.Euler:
      return 'Euler (a closed walk)';
    case GraphPreset.LargeRandom:
      return 'Large random (60+ nodes)';
    case GraphPreset.GridMesh:
      return 'Grid mesh (a lattice)';
  }
  return '?';
}

/** A float in [lo, hi] in 32-bit float arithmetic, as the desktop app computes it */
function uniformFloat(rng: Rng, lo: number, hi: number): number {
  return f(lo + f(f(f(hi - lo) * rng.uniform(0, 10_000)) / 10_000));
}

/** Random positions in the box, kept apart from each other where possible */
function placeNodes(g: Graph, count: number, rng: Rng, x0: number, x1: number): void {
  const spacing = f(f(f(0.55) / f(Math.sqrt(Math.max(1, count)))) * f(f(x1 - x0) + f(0.2)));
  for (let i = 0; i < count; i++) {
    let x = 0;
    let y = 0;
    for (let attempt = 0; attempt < 200; attempt++) {
      x = uniformFloat(rng, x0, x1);
      y = uniformFloat(rng, f(0.07), f(0.93));
      const min = attempt < 100 ? spacing : f(spacing * f(0.6));
      const apart = g.nodes().every((n) => f(Math.hypot(f(n.x - x), f(n.y - y))) >= min);
      if (apart) break;
    }
    g.addNode(x, y);
  }
}

function lengthWeight(g: Graph, a: number, b: number): number {
  return Math.max(1, Math.round(g.length(a, b) / 4.0));
}

/** Connects each node in `ids` to its nearest neighbours, then joins the pieces into one component */
function connectNearest(g: Graph, ids: readonly number[], neighbours: number): void {
  for (const a of ids) {
    const others = ids.filter((b) => b !== a);
    others.sort((p, q) => g.length(a, p) - g.length(a, q));
    for (let k = 0; k < neighbours && k < others.length; k++) {
      if (g.findEdge(a, others[k]) === -1 && g.findEdge(others[k], a) === -1) {
        g.addEdge(a, others[k], lengthWeight(g, a, others[k]));
      }
    }
  }
  if (ids.length === 0) return;
  // Join components: repeatedly add the shortest edge between the first component and the rest
  for (;;) {
    const component = new Array<number>(g.nodeCount()).fill(-1);
    const stack = [ids[0]];
    component[ids[0]] = 0;
    while (stack.length > 0) {
      const u = stack.pop()!;
      for (const e of g.edges()) {
        for (const [x, y] of [
          [e.from, e.to],
          [e.to, e.from],
        ]) {
          if (x === u && component[y] === -1) {
            component[y] = 0;
            stack.push(y);
          }
        }
      }
    }
    let bestA = -1;
    let bestB = -1;
    for (const a of ids) {
      for (const b of ids) {
        if (
          component[a] === 0 &&
          component[b] === -1 &&
          (bestA === -1 || g.length(a, b) < g.length(bestA, bestB))
        ) {
          bestA = a;
          bestB = b;
        }
      }
    }
    if (bestA === -1) return;
    g.addEdge(bestA, bestB, lengthWeight(g, bestA, bestB));
  }
}

/** Gives each undirected edge a random direction, and some edges both */
function orient(g: Graph, rng: Rng): void {
  const edges = g.edges().map((e) => ({ ...e }));
  while (g.edgeCount() > 0) g.removeEdge(g.edgeCount() - 1);
  g.setDirected(true);
  for (const e of edges) {
    const forward = rng.chance(0.5);
    g.addEdge(forward ? e.from : e.to, forward ? e.to : e.from, e.weight);
    if (rng.chance(0.25)) g.addEdge(forward ? e.to : e.from, forward ? e.from : e.to, e.weight);
  }
}

function setEnds(g: Graph): void {
  if (g.nodeCount() === 0) return;
  let left = 0;
  let right = 0;
  const nodes = g.nodes();
  for (let i = 0; i < g.nodeCount(); i++) {
    if (nodes[i].x < nodes[left].x) left = i;
    if (nodes[i].x > nodes[right].x) right = i;
  }
  g.setStart(left);
  g.setGoal(right);
}

function joined(g: Graph, a: number, b: number): boolean {
  return g.findEdge(a, b) >= 0 || g.findEdge(b, a) >= 0;
}

/**
 * A random walk from node 0 that never uses a pair of nodes twice, closed back at node 0: every edge
 * once, so it is an Euler circuit. Each hop goes to one of the four nearest nodes it may still use,
 * preferring one the walk has not been to.
 */
function closedWalk(g: Graph, rng: Rng): void {
  const n = g.nodeCount();
  const visited = new Array<boolean>(n).fill(false);
  visited[0] = true;
  let unvisited = n - 1;
  const walk = [0];
  for (let step = 0; step < 3 * n && (step < n + Math.trunc(n / 2) || unvisited > 0); step++) {
    const at = walk[walk.length - 1];
    const candidates = range(0, n).filter((w) => w !== at && !joined(g, at, w));
    if (candidates.length === 0) break;
    candidates.sort((p, q) => g.length(at, p) - g.length(at, q));
    const nearest = Math.min(4, candidates.length);
    const fresh = candidates.slice(0, nearest).filter((w) => !visited[w]);
    const w =
      fresh.length === 0
        ? candidates[rng.uniform(0, nearest - 1)]
        : fresh[rng.uniform(0, fresh.length - 1)];
    g.addEdge(at, w, lengthWeight(g, at, w));
    if (!visited[w]) unvisited--;
    visited[w] = true;
    walk.push(w);
  }
  // Back to node 0: directly, or through one more node, or else without the last hop and again
  while (walk.length > 1 && walk[walk.length - 1] !== 0) {
    const at = walk[walk.length - 1];
    if (!joined(g, at, 0)) {
      g.addEdge(at, 0, lengthWeight(g, at, 0));
      walk.push(0);
      continue;
    }
    let via = -1;
    for (let w = 1; w < n; w++) {
      if (
        w !== at &&
        !joined(g, at, w) &&
        !joined(g, w, 0) &&
        (via < 0 || g.length(at, w) + g.length(w, 0) < g.length(at, via) + g.length(via, 0))
      ) {
        via = w;
      }
    }
    if (via >= 0) {
      g.addEdge(at, via, lengthWeight(g, at, via));
      g.addEdge(via, 0, lengthWeight(g, via, 0));
      walk.push(via, 0);
      continue;
    }
    g.removeEdge(g.edgeCount() - 1);
    walk.pop();
  }
  // Two nodes: no closed walk, one edge (an Euler path)
  if (g.edgeCount() === 0 && n >= 2) g.addEdge(0, 1, lengthWeight(g, 0, 1));
}

function range(from: number, count: number): number[] {
  return Array.from({ length: Math.max(0, count) }, (_, i) => from + i);
}

/**
 * directed is used where the preset does not decide it (Dag, the negative presets and the flow
 * network are directed, Bipartite is undirected)
 */
export function makeGraph(
  preset: GraphPreset,
  nodes: number,
  directed: boolean,
  seed: number | bigint,
): Graph {
  const rng = new Rng(seed);
  const g = new Graph();
  nodes = clamp(Math.trunc(nodes), 2, Graph.MAX_NODES);
  switch (preset) {
    case GraphPreset.Random:
      placeNodes(g, nodes, rng, f(0.05), f(0.95));
      connectNearest(g, range(0, g.nodeCount()), 2);
      if (directed) orient(g, rng);
      break;
    case GraphPreset.Mesh: {
      const columns = Math.max(2, Math.ceil(Math.sqrt(nodes * 1.4)));
      const rows = Math.trunc((nodes + columns - 1) / columns);
      for (let i = 0; i < nodes; i++) {
        const c = i % columns;
        const r = Math.trunc(i / columns);
        const x = f(
          f(f(0.07) + f(f(f(0.86) * f(c + 0.5)) / columns)) + uniformFloat(rng, f(-0.03), f(0.03)),
        );
        const y = f(
          f(f(0.07) + f(f(f(0.86) * f(r + 0.5)) / Math.max(1, rows))) +
            uniformFloat(rng, f(-0.03), f(0.03)),
        );
        g.addNode(x, y);
      }
      for (let i = 0; i < nodes; i++) {
        const c = i % columns;
        const weight = (): number => rng.uniform(1, 9);
        if (c + 1 < columns && i + 1 < nodes) g.addEdge(i, i + 1, weight());
        if (i + columns < nodes) g.addEdge(i, i + columns, weight());
        if (c + 1 < columns && i + columns + 1 < nodes && rng.chance(0.3))
          g.addEdge(i, i + columns + 1, weight());
      }
      if (directed) orient(g, rng);
      break;
    }
    case GraphPreset.Dag: {
      g.setDirected(true);
      const layers = Math.max(2, Math.round(Math.sqrt(nodes * 1.2)));
      const layerOf: number[] = [];
      for (let i = 0; i < nodes; i++) {
        const layer = Math.trunc((i * layers) / nodes);
        const inLayer = layerOf.filter((l) => l === layer).length;
        const layerSize =
          Math.trunc((nodes * (layer + 1) + layers - 1) / layers) -
          Math.trunc((nodes * layer + layers - 1) / layers);
        const x = f(f(0.07) + f(f(f(0.86) * f(layer + 0.5)) / layers));
        const y = f(f(0.08) + f(f(f(0.84) * f(inLayer + 0.5)) / Math.max(1, layerSize)));
        // One random number per statement: the order of function arguments differs between compilers
        const dx = uniformFloat(rng, f(-0.025), f(0.025));
        const dy = uniformFloat(rng, f(-0.04), f(0.04));
        g.addNode(f(x + dx), f(y + dy));
        layerOf.push(layer);
      }
      for (let v = 0; v < nodes; v++) {
        if (layerOf[v] === 0) continue;
        // One or two edges from earlier layers (mostly the previous one)
        const earlier: number[] = [];
        for (let u = 0; u < nodes; u++) {
          const gap = layerOf[v] - layerOf[u];
          if (gap === 1 || (gap === 2 && rng.chance(0.3))) earlier.push(u);
        }
        rng.shuffle(earlier);
        const count = Math.min(earlier.length, rng.uniform(1, 2));
        for (let k = 0; k < count; k++) g.addEdge(earlier[k], v, rng.uniform(1, 9));
      }
      break;
    }
    case GraphPreset.NegativeEdges:
    case GraphPreset.NegativeCycle: {
      placeNodes(g, nodes, rng, f(0.05), f(0.95));
      connectNearest(g, range(0, g.nodeCount()), 2);
      orient(g, rng);
      // w = length + p(from) - p(to): every cycle keeps its positive length, so no negative cycles
      const potential = range(0, nodes).map(() => rng.uniform(0, 10));
      const base = g.edges().map((e) => e.weight);
      const reweight = (): void => {
        for (let e = 0; e < g.edgeCount(); e++) {
          const edge = g.edges()[e];
          g.setWeight(e, base[e] + potential[edge.from] - potential[edge.to]);
        }
      };
      reweight();
      if (!g.hasNegativeWeight() && g.edgeCount() > 0) {
        // Raise the potential at the end of the first edge until that edge is negative
        const first = g.edges()[0];
        potential[first.to] += first.weight + 2;
        reweight();
      }
      if (preset === GraphPreset.NegativeCycle && nodes >= 3) {
        // A triangle through a node near the middle, with negative total weight
        const a = Math.trunc(nodes / 2);
        const others = range(0, nodes).filter((i) => i !== a);
        others.sort((p, q) => g.length(a, p) - g.length(a, q));
        const b = others[0];
        const c = others[1];
        g.addEdge(a, b, -2);
        g.addEdge(b, c, -2);
        g.addEdge(c, a, -2);
      }
      break;
    }
    case GraphPreset.TwoParts: {
      const left = Math.trunc(nodes / 2);
      placeNodes(g, left, rng, f(0.05), f(0.42));
      placeNodes(g, nodes - left, rng, f(0.58), f(0.95));
      connectNearest(g, range(0, left), 2);
      connectNearest(g, range(left, nodes - left), 2);
      if (directed) orient(g, rng);
      break;
    }
    case GraphPreset.FlowNetwork: {
      // The source (node 0) on the left, the sink (the last node) on the right, layers in between
      g.setDirected(true);
      const middle = nodes - 2;
      const layers = middle === 0 ? 0 : Math.max(1, Math.round(Math.sqrt(middle * 0.8)));
      g.addNode(f(0.04), f(0.5));
      const layerOf = [-1];
      for (let i = 0; i < middle; i++) {
        const layer = Math.trunc((i * layers) / middle);
        const inLayer = layerOf.filter((l) => l === layer).length;
        const layerSize =
          Math.trunc((middle * (layer + 1) + layers - 1) / layers) -
          Math.trunc((middle * layer + layers - 1) / layers);
        const x = f(f(0.04) + f(f(f(0.92) * f(layer + 1)) / f(layers + 1)));
        const y = f(f(0.08) + f(f(f(0.84) * f(inLayer + 0.5)) / Math.max(1, layerSize)));
        const dx = uniformFloat(rng, f(-0.025), f(0.025));
        const dy = uniformFloat(rng, f(-0.03), f(0.03));
        g.addNode(f(x + dx), f(y + dy));
        layerOf.push(layer);
      }
      const sink = nodes - 1;
      g.addNode(f(0.96), f(0.5));
      layerOf.push(layers);
      const inLayer = (layer: number): number[] =>
        range(1, middle).filter((v) => layerOf[v] === layer);
      const capacity = (): number => rng.uniform(2, 9);
      // Every middle node gets one or two edges from the layer before (the source before layer 0)
      for (let v = 1; v <= middle; v++) {
        const layer = layerOf[v];
        if (layer === 0) {
          g.addEdge(0, v, capacity());
          continue;
        }
        const earlier = inLayer(layer - 1);
        rng.shuffle(earlier);
        const count = Math.min(earlier.length, rng.uniform(1, 2));
        for (let k = 0; k < count; k++) g.addEdge(earlier[k], v, capacity());
      }
      // Every middle node gets an edge onwards: the last layer to the sink, the others to a random
      // node of the next layer when they have none yet
      for (let u = 1; u <= middle; u++) {
        const layer = layerOf[u];
        if (layer === layers - 1) {
          g.addEdge(u, sink, capacity());
          continue;
        }
        if (!g.edges().some((e) => e.from === u)) {
          const next = inLayer(layer + 1);
          const pick = rng.uniform(0, next.length - 1);
          g.addEdge(u, next[pick], capacity());
        }
      }
      // Some edges inside a layer, downwards, so paths can cross over
      for (let u = 1; u < middle; u++) {
        if (layerOf[u] === layerOf[u + 1] && rng.chance(0.3)) g.addEdge(u, u + 1, capacity());
      }
      if (middle === 0) g.addEdge(0, sink, capacity());
      break;
    }
    case GraphPreset.Bipartite: {
      // The left column first (nodes 0 .. left - 1), then the right one; every left node gets one to
      // three edges to the right
      const left = Math.trunc((nodes + 1) / 2);
      const right = nodes - left;
      for (let side = 0; side < 2; side++) {
        const count = side === 0 ? left : right;
        for (let i = 0; i < count; i++) {
          const x = f(side === 0 ? 0.2 : 0.8);
          const y = f(f(0.08) + f(f(f(0.84) * f(i + 0.5)) / count));
          const dx = uniformFloat(rng, f(-0.03), f(0.03));
          g.addNode(f(x + dx), y);
        }
      }
      for (let u = 0; u < left; u++) {
        const others = range(left, right);
        rng.shuffle(others);
        const count = Math.min(right, rng.uniform(1, 3));
        for (let k = 0; k < count; k++) g.addEdge(u, others[k], 1);
      }
      break;
    }
    case GraphPreset.Euler:
      g.setDirected(directed);
      placeNodes(g, nodes, rng, f(0.05), f(0.95));
      closedWalk(g, rng);
      break;
    case GraphPreset.LargeRandom:
      placeNodes(g, Math.max(nodes, LARGE_RANDOM_NODES), rng, f(0.03), f(0.97));
      connectNearest(g, range(0, g.nodeCount()), 2);
      if (directed) orient(g, rng);
      break;
    case GraphPreset.GridMesh: {
      // Positions in double, rounded to float once (as in the desktop app)
      const columns = Math.ceil(Math.sqrt(nodes));
      const rows = Math.trunc((nodes + columns - 1) / columns);
      for (let i = 0; i < nodes; i++) {
        const c = i % columns;
        const r = Math.trunc(i / columns);
        const x = 0.05 + (0.9 * c) / (columns - 1);
        const y = rows > 1 ? 0.05 + (0.9 * r) / (rows - 1) : 0.5;
        g.addNode(f(x), f(y));
      }
      for (let i = 0; i < nodes; i++) {
        if ((i % columns) + 1 < columns && i + 1 < nodes) g.addEdge(i, i + 1, rng.uniform(1, 9));
        if (i + columns < nodes) g.addEdge(i, i + columns, rng.uniform(1, 9));
      }
      if (directed) orient(g, rng);
      break;
    }
  }
  setEnds(g);
  return g;
}
