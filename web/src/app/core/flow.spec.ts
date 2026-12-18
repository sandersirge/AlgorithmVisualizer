// Maximum flow (Edmonds-Karp, Dinic) and bipartite matching (Hopcroft-Karp) on random graphs,
// against simple reference implementations (tests/flow_test.cpp). The flows are read back from the
// events (the edge labels): capacities and conservation must hold, the cut must be as large as the
// flow, and every run must replay and undo exactly.
import { describe, expect, it, vi } from 'vitest';
import { Event } from './event';
import { Graph, GraphPreset, makeGraph } from './graph';
import { GraphAlgorithm, findGraphAlgorithm } from './graph-algorithms';
import {
  EdgeMark,
  GraphState,
  GraphTracer,
  NO_LABEL,
  applyGraph,
  cloneGraphState,
  initialGraphState,
  undoGraph,
} from './graph-state';
import { Rng } from './random';

// Many random rounds: slow machines (and a busy CI runner) need more than the default 5 s
vi.setConfig({ testTimeout: 60_000 });

/** Random nodes and edges; directed graphs may have edges both ways between two nodes */
function randomGraph(
  rng: Rng,
  nodes: number,
  density: number,
  minWeight: number,
  maxWeight: number,
  directed: boolean,
): Graph {
  const g = new Graph();
  g.setDirected(directed);
  for (let i = 0; i < nodes; i++) {
    const x = rng.uniform(0, 1000) / 1000;
    const y = rng.uniform(0, 1000) / 1000;
    g.addNode(x, y);
  }
  for (let u = 0; u < nodes; u++) {
    for (let v = 0; v < nodes; v++) {
      if (u !== v && (directed || u < v) && rng.chance(density))
        g.addEdge(u, v, rng.uniform(minWeight, maxWeight));
    }
  }
  const start = rng.uniform(0, nodes - 1);
  const goal = rng.uniform(0, nodes - 2);
  g.setStart(start);
  g.setGoal(goal >= start ? goal + 1 : goal);
  return g;
}

/** Random sides, edges only between them */
function randomBipartite(rng: Rng, nodes: number, density: number): Graph {
  const g = new Graph();
  const side: number[] = [];
  for (let i = 0; i < nodes; i++) {
    const x = rng.uniform(0, 1000) / 1000;
    const y = rng.uniform(0, 1000) / 1000;
    g.addNode(x, y);
    side.push(rng.uniform(0, 1));
  }
  for (let u = 0; u < nodes; u++) {
    for (let v = u + 1; v < nodes; v++) {
      if (side[u] !== side[v] && rng.chance(density)) g.addEdge(u, v, 1);
    }
  }
  return g;
}

/** Ford-Fulkerson with depth-first searches on a capacity matrix */
function referenceMaxFlow(g: Graph): number {
  const n = g.nodeCount();
  const room = Array.from({ length: n }, () => new Array<number>(n).fill(0));
  for (const e of g.edges()) room[e.from][e.to] += Math.max(0, e.weight);
  const sink = g.goal();
  let total = 0;
  for (;;) {
    const seen = new Array<boolean>(n).fill(false);
    const dfs = (u: number, limit: number): number => {
      if (u === sink) return limit;
      seen[u] = true;
      for (let v = 0; v < n; v++) {
        if (!seen[v] && room[u][v] > 0) {
          const pushed = dfs(v, Math.min(limit, room[u][v]));
          if (pushed > 0) {
            room[u][v] -= pushed;
            room[v][u] += pushed;
            return pushed;
          }
        }
      }
      return 0;
    };
    const pushed = dfs(g.start(), Infinity);
    if (pushed === 0) return total;
    total += pushed;
  }
}

/** Kuhn's augmenting paths from every node of one side (the sides by colouring) */
function referenceMatching(g: Graph): number {
  const n = g.nodeCount();
  const side = new Array<number>(n).fill(-1);
  const colour = (u: number, s: number): void => {
    side[u] = s;
    for (const a of g.neighbors(u)) if (side[a.to] === -1) colour(a.to, 1 - s);
  };
  for (let u = 0; u < n; u++) if (side[u] === -1) colour(u, 0);
  const mate = new Array<number>(n).fill(-1);
  let size = 0;
  for (let u = 0; u < n; u++) {
    if (side[u] !== 0) continue;
    const seen = new Array<boolean>(n).fill(false);
    const augment = (x: number): boolean => {
      for (const a of g.neighbors(x)) {
        if (seen[a.to]) continue;
        seen[a.to] = true;
        if (mate[a.to] === -1 || augment(mate[a.to])) {
          mate[a.to] = x;
          return true;
        }
      }
      return false;
    };
    if (augment(u)) size++;
  }
  return size;
}

/** Runs to the end; checks the pseudocode lines, replay and undo. Returns the tracer. */
function runAndReplay(g: Graph, algorithm: GraphAlgorithm, name: string): GraphTracer {
  const tracer = new GraphTracer(g.nodeCount(), g.edgeCount());
  const events: Event[] = [];
  for (const e of algorithm.run(tracer, g)) {
    events.push(e);
    if (events.length > 1_000_000) throw new Error(`${name}: too many steps`);
  }
  const start = initialGraphState(g.nodeCount(), g.edgeCount());
  const state = cloneGraphState(start);
  for (const e of events) {
    applyGraph(state, e);
    expect(e.line, `${name}: every line is in the pseudocode`).toBeLessThan(
      algorithm.pseudocode.length,
    );
  }
  expect(state, `${name}: replay gives the tracer's state`).toEqual(tracer.state);
  for (let i = events.length - 1; i >= 0; i--) undoGraph(state, events[i]);
  expect(state, `${name}: undoing all steps restores the start`).toEqual(start);
  return tracer;
}

/** The flow found (the edge labels) is a valid maximum flow with a minimum cut of the same size */
function checkFlow(g: Graph, state: GraphState, expected: number, name: string): void {
  const n = g.nodeCount();
  const net = new Array<number>(n).fill(0); // flow in - flow out
  g.edges().forEach((edge, e) => {
    const f = state.edgeLabel[e];
    expect(f >= 0 && f <= Math.max(0, edge.weight), `${name}: 0 <= flow <= capacity`).toBe(true);
    net[edge.to] += f;
    net[edge.from] -= f;
  });
  for (let v = 0; v < n; v++) {
    if (v !== g.start() && v !== g.goal())
      expect(net[v], `${name}: flow in = flow out at ${Graph.nodeName(v)}`).toBe(0);
  }
  const value = net[g.goal()];
  expect(value, `${name}: flow = reference`).toBe(expected);
  expect(0 - net[g.start()], `${name}: the source sends what the sink gets`).toBe(value);
  // The cut: the source side is group 0, the sink side group 1; the edges across are marked and
  // full, the edges back carry nothing
  expect([state.group[g.start()], state.group[g.goal()]], `${name}: the cut`).toEqual([0, 1]);
  let cut = 0;
  g.edges().forEach((edge, e) => {
    const a = state.group[edge.from];
    const b = state.group[edge.to];
    const f = state.edgeLabel[e];
    const across = a === 0 && b === 1;
    expect(state.edgeMarks[e] === EdgeMark.Cut, `${name}: cut edges marked`).toBe(across);
    if (across) expect(f, `${name}: cut edges full`).toBe(Math.max(0, edge.weight));
    if (a === 1 && b === 0) expect(f, `${name}: edges back empty`).toBe(0);
    if (across) cut += Math.max(0, edge.weight);
  });
  expect(cut, `${name}: cut capacity = flow`).toBe(value);
}

/** The edges marked Tree (matched); disjoint = no node is in two of them */
function matchedEdges(g: Graph, state: GraphState): { count: number; disjoint: boolean } {
  const used = new Array<number>(g.nodeCount()).fill(0);
  let count = 0;
  g.edges().forEach((edge, e) => {
    if (state.edgeMarks[e] === EdgeMark.Tree) {
      count++;
      used[edge.from]++;
      used[edge.to]++;
    }
  });
  return { count, disjoint: used.every((u) => u <= 1) };
}

function algorithm(id: string): GraphAlgorithm {
  const a = findGraphAlgorithm(id);
  if (!a) throw new Error(`no algorithm ${id}`);
  return a;
}

describe('maximum flow', () => {
  const ek = algorithm('edmonds_karp');
  const dinic = algorithm('dinic');

  it('Edmonds-Karp and Dinic find the reference flow with a minimum cut of the same size', () => {
    const rng = new Rng(35);
    for (let round = 0; round < 300; round++) {
      const nodes = rng.uniform(2, 10);
      const density = 0.1 * rng.uniform(1, 6);
      // Every fifth round has zero and negative weights: those edges carry nothing
      const g = randomGraph(rng, nodes, density, round % 5 === 0 ? -3 : 1, 12, true);
      const expected = referenceMaxFlow(g);
      for (const a of [ek, dinic]) {
        const name = `${a.id} round ${round}`;
        const t = runAndReplay(g, a, name);
        checkFlow(g, t.state, expected, name);
        expect(t.messages[t.messages.length - 1], `${name}: ends with the flow`).toMatch(
          /^Maximum flow/,
        );
      }
    }
  });

  it('the flow network preset lets some flow through', () => {
    for (const nodes of [2, 3, 8, 15, 26]) {
      for (const seed of [1, 2, 3]) {
        const g = makeGraph(GraphPreset.FlowNetwork, nodes, false, seed);
        const expected = referenceMaxFlow(g);
        expect(g.directed() && expected > 0, `flow network n=${nodes} seed ${seed}`).toBe(true);
        for (const a of [ek, dinic]) {
          const name = `${a.id} on the flow network n=${nodes} seed ${seed}`;
          checkFlow(g, runAndReplay(g, a, name).state, expected, name);
        }
      }
    }
  });

  it('refuses an undirected graph and a source that is the sink', () => {
    const rng = new Rng(37);
    const undirected = randomGraph(rng, 5, 0.5, 1, 9, false);
    const same = randomGraph(rng, 5, 0.5, 1, 9, true);
    same.setGoal(same.start());
    for (const a of [ek, dinic]) {
      for (const g of [undirected, same]) {
        const t = runAndReplay(g, a, `${a.id} refused`);
        expect(t.messages.length).toBe(1);
        expect([...t.state.edgeLabel].every((f) => f === NO_LABEL)).toBe(true);
      }
    }
  });
});

describe('bipartite matching', () => {
  const hk = algorithm('hopcroft_karp');

  it('Hopcroft-Karp finds a maximum matching', () => {
    const rng = new Rng(36);
    for (let round = 0; round < 300; round++) {
      const nodes = rng.uniform(1, 14);
      const density = 0.1 * rng.uniform(1, 7);
      const g = randomBipartite(rng, nodes, density);
      const name = `hopcroft_karp round ${round}`;
      const t = runAndReplay(g, hk, name);
      const { count, disjoint } = matchedEdges(g, t.state);
      expect(disjoint, `${name}: no node in two matched edges`).toBe(true);
      expect(count, `${name}: matched edges = reference`).toBe(referenceMatching(g));
      expect(
        g.edges().every((e) => t.state.group[e.from] !== t.state.group[e.to]),
        `${name}: every edge joins the two sides`,
      ).toBe(true);
      expect(t.messages[t.messages.length - 1], `${name}: ends with the matching`).toMatch(
        /^Maximum matching/,
      );
    }
  });

  it('the bipartite preset: columns are the sides', () => {
    for (const nodes of [2, 3, 8, 15, 26]) {
      for (const seed of [1, 2]) {
        const g = makeGraph(GraphPreset.Bipartite, nodes, true, seed);
        const left = Math.trunc((nodes + 1) / 2);
        const name = `hopcroft_karp on the bipartite preset n=${nodes} seed ${seed}`;
        expect(
          !g.directed() && g.edges().every((e) => e.from < left && e.to >= left),
          `${name}: undirected, edges from the left column to the right one`,
        ).toBe(true);
        const { count, disjoint } = matchedEdges(g, runAndReplay(g, hk, name).state);
        expect(disjoint && count === referenceMatching(g) && count > 0, name).toBe(true);
      }
    }
  });

  it('a triangle is not bipartite; directions do not matter', () => {
    const rng = new Rng(38);
    const triangle = randomBipartite(rng, 6, 0.8);
    triangle.addEdge(0, 1, 1);
    triangle.addEdge(1, 2, 1);
    triangle.addEdge(2, 0, 1);
    const t = runAndReplay(triangle, hk, 'hopcroft_karp triangle');
    expect(t.messages.length).toBe(1);
    expect(t.messages[0]).toMatch(/^Not bipartite/);
    expect([...t.state.edgeMarks].filter((m) => m === EdgeMark.Rejected).length).toBe(1);
    expect([...t.state.edgeMarks].filter((m) => m === EdgeMark.Tree).length).toBe(0);
    const directed = makeGraph(GraphPreset.Bipartite, 10, false, 5);
    const expected = referenceMatching(directed);
    directed.setDirected(true);
    expect(matchedEdges(directed, runAndReplay(directed, hk, 'directed').state).count).toBe(
      expected,
    );
  });
});
