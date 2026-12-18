// The force-directed layout of the graph view, as in the desktop app (src/core/graph_layout.cpp): the
// same arithmetic step by step, so both apps give the same positions.
import { Graph, GraphNode } from './graph';
import { Rng } from './random';

/** Rounds of the force-directed layout */
export const LAYOUT_ROUNDS = 300;

/** Rounds to 1e-9, so a last-bit difference between platforms cannot grow over the rounds */
const quantize = (v: number): number => Math.floor(v * 1e9 + 0.5) / 1e9;

/**
 * A Fruchterman-Reingold layout from the current positions: every pair of nodes pushes apart, every
 * edge pulls its ends together, a weak pull keeps separate parts near the middle, and the steps
 * shrink each round. The result is scaled to fill the view.
 */
export function forceLayout(graph: Graph): GraphNode[] {
  const n = graph.nodeCount();
  if (n === 0) return [];
  if (n === 1) return [{ x: 0.5, y: 0.5 }];
  const x = graph.nodes().map((p) => p.x);
  const y = graph.nodes().map((p) => p.y);
  const k = Math.sqrt(1.0 / n); // the ideal distance between nodes in the unit square
  const dx = new Array<number>(n);
  const dy = new Array<number>(n);
  for (let round = 0; round < LAYOUT_ROUNDS; round++) {
    const temperature = (0.1 * (LAYOUT_ROUNDS - round)) / LAYOUT_ROUNDS; // the longest step
    dx.fill(0);
    dy.fill(0);
    // Every pair pushes apart with k^2 / distance
    for (let i = 0; i < n; i++) {
      for (let j = i + 1; j < n; j++) {
        let ddx = x[i] - x[j];
        let ddy = y[i] - y[j];
        let d2 = ddx * ddx + ddy * ddy;
        if (d2 < 1e-12) {
          // Nodes on the same spot: a fixed nudge apart
          ddx = 1e-4 * (j - i);
          ddy = 1e-4;
          d2 = ddx * ddx + ddy * ddy;
        }
        const push = (k * k) / d2;
        dx[i] += ddx * push;
        dy[i] += ddy * push;
        dx[j] -= ddx * push;
        dy[j] -= ddy * push;
      }
    }
    // Every edge pulls with distance^2 / k
    for (const edge of graph.edges()) {
      const a = edge.from;
      const b = edge.to;
      const ddx = x[a] - x[b];
      const ddy = y[a] - y[b];
      const pull = Math.sqrt(ddx * ddx + ddy * ddy) / k;
      dx[a] -= ddx * pull;
      dy[a] -= ddy * pull;
      dx[b] += ddx * pull;
      dy[b] += ddy * pull;
    }
    // A weak pull to the middle, so separate parts do not drift apart; then a step of at most the
    // temperature
    for (let i = 0; i < n; i++) {
      dx[i] += (0.5 - x[i]) * k;
      dy[i] += (0.5 - y[i]) * k;
      const length = Math.sqrt(dx[i] * dx[i] + dy[i] * dy[i]);
      if (length > 0) {
        const step = Math.min(length, temperature) / length;
        x[i] = quantize(x[i] + dx[i] * step);
        y[i] = quantize(y[i] + dy[i] * step);
      }
    }
  }
  // Scaled to fill the view, each axis on its own
  const minX = Math.min(...x);
  const maxX = Math.max(...x);
  const minY = Math.min(...y);
  const maxY = Math.max(...y);
  return x.map((_, i) => ({
    x: Math.fround(maxX - minX > 1e-9 ? 0.06 + (0.88 * (x[i] - minX)) / (maxX - minX) : 0.5),
    y: Math.fround(maxY - minY > 1e-9 ? 0.06 + (0.88 * (y[i] - minY)) / (maxY - minY) : 0.5),
  }));
}

/** Moves every node to its position in `positions` (one per node) */
export function moveNodes(graph: Graph, positions: readonly GraphNode[]): void {
  for (let i = 0; i < graph.nodeCount() && i < positions.length; i++) {
    graph.moveNode(i, positions[i].x, positions[i].y);
  }
}

/**
 * Random positions from the seed, then the force-directed layout: for graphs that come without
 * positions (an imported edge list)
 */
export function scatterAndLayout(graph: Graph, seed: number): void {
  const rng = new Rng(seed);
  for (let i = 0; i < graph.nodeCount(); i++) {
    const x = rng.uniform(0, 10_000) / 10_000.0;
    const y = rng.uniform(0, 10_000) / 10_000.0;
    graph.moveNode(i, x, y);
  }
  moveNodes(graph, forceLayout(graph));
}
