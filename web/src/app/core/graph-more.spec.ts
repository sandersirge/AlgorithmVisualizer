// The milestone 3.5 graph algorithms (except flows) on preset and random graphs, against brute force
// and simple references (tests/graph_more_test.cpp): articulation points and bridges, Kosaraju,
// Hierholzer, greedy and DSatur colouring, the bipartiteness check and the TSP heuristics. Every run
// must also replay and undo exactly.
import { describe, expect, it } from 'vitest';
import { frameOf } from './call-stack';
import { Event, EventType } from './event';
import { ALL_PRESETS, Graph, makeGraph, presetName } from './graph';
import { GraphAlgorithm, findGraphAlgorithm } from './graph-algorithms';
import {
  EdgeMark,
  GraphTracer,
  INF_DISTANCE,
  NodeMark,
  applyGraph,
  cloneGraphState,
  initialGraphState,
  undoGraph,
} from './graph-state';
import { Rng } from './random';

interface Case {
  name: string;
  graph: Graph;
}

function addNodes(g: Graph, rng: Rng, nodes: number): void {
  for (let i = 0; i < nodes; i++) {
    const x = rng.uniform(0, 1000) / 1000;
    const y = rng.uniform(0, 1000) / 1000;
    g.addNode(x, y);
  }
}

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
  addNodes(g, rng, nodes);
  for (let u = 0; u < nodes; u++) {
    for (let v = 0; v < nodes; v++) {
      if (u !== v && (directed || u < v) && rng.chance(density))
        g.addEdge(u, v, rng.uniform(minWeight, maxWeight));
    }
  }
  return g;
}

/**
 * A random walk that only takes new edges, so its edges have an Euler path (a circuit when the edge
 * back to the first node could be added)
 */
function walkGraph(
  rng: Rng,
  nodes: number,
  steps: number,
  directed: boolean,
  closed: boolean,
): Graph {
  const g = new Graph();
  g.setDirected(directed);
  addNodes(g, rng, nodes);
  let at = 0;
  for (let step = 0; step < steps; step++) {
    for (let attempt = 0; attempt < 10; attempt++) {
      const w = rng.uniform(0, nodes - 1);
      if (w !== at && g.findEdge(at, w) < 0) {
        g.addEdge(at, w, rng.uniform(1, 9));
        at = w;
        break;
      }
    }
  }
  if (closed && at !== 0 && g.findEdge(at, 0) < 0) g.addEdge(at, 0, rng.uniform(1, 9));
  return g;
}

function cases(): Case[] {
  const all: Case[] = [];
  for (const preset of ALL_PRESETS) {
    for (const nodes of [2, 6, 11, 18]) {
      for (const seed of [1, 2, 3]) {
        for (const directed of [false, true]) {
          all.push({
            name: `${presetName(preset)} n=${nodes} seed ${seed}${directed ? ' directed' : ''}`,
            graph: makeGraph(preset, nodes, directed, seed),
          });
        }
      }
    }
  }
  const rng = new Rng(35);
  for (let round = 0; round < 150; round++) {
    const nodes = rng.uniform(1, 9);
    const density = 0.1 * rng.uniform(1, 6);
    all.push({
      name: `random ${round}`,
      graph: randomGraph(rng, nodes, density, 1, 9, round % 3 === 2),
    });
  }
  for (let round = 0; round < 80; round++) {
    const nodes = rng.uniform(2, 9);
    const steps = rng.uniform(1, 16);
    all.push({
      name: `walk ${round}`,
      graph: walkGraph(rng, nodes, steps, round % 2 === 1, round % 4 < 2),
    });
  }
  return all;
}

const CASES = cases();
// Hundreds of graphs per test
const SLOW = 60_000;

/** Connected parts with edges counted both ways, without one node and/or one edge (-1 = none) */
function countParts(g: Graph, skipNode = -1, skipEdge = -1): number {
  const n = g.nodeCount();
  const part = Array.from({ length: n }, (_, i) => i);
  const find = (x: number): number => (part[x] === x ? x : (part[x] = find(part[x])));
  g.edges().forEach((edge, e) => {
    if (e !== skipEdge && edge.from !== skipNode && edge.to !== skipNode)
      part[find(edge.from)] = find(edge.to);
  }, SLOW);
  let count = 0;
  for (let v = 0; v < n; v++) count += v !== skipNode && find(v) === v ? 1 : 0;
  return count;
}

/** Kosaraju with plain recursion: component id per node */
function referenceComponents(g: Graph): number[] {
  const n = g.nodeCount();
  const order: number[] = [];
  const seen = new Array<boolean>(n).fill(false);
  const first = (u: number): void => {
    seen[u] = true;
    for (const a of g.neighbors(u)) if (!seen[a.to]) first(a.to);
    order.push(u);
  };
  for (let u = 0; u < n; u++) if (!seen[u]) first(u);
  const component = new Array<number>(n).fill(-1);
  const second = (u: number, c: number): void => {
    component[u] = c;
    for (const a of g.predecessors(u)) if (component[a.to] === -1) second(a.to, c);
  };
  let c = 0;
  for (let i = order.length - 1; i >= 0; i--) if (component[order[i]] === -1) second(order[i], c++);
  return component;
}

function samePartition(a: ArrayLike<number>, b: ArrayLike<number>): boolean {
  for (let i = 0; i < a.length; i++) {
    for (let j = 0; j < a.length; j++) if ((a[i] === a[j]) !== (b[i] === b[j])) return false;
  }
  return true;
}

/** 0 = no Euler walk, 1 = an Euler path (not closed), 2 = an Euler circuit */
function eulerKind(g: Graph): number {
  const n = g.nodeCount();
  if (g.edgeCount() === 0) return 0;
  const out = new Array<number>(n).fill(0);
  const inn = new Array<number>(n).fill(0);
  for (const e of g.edges()) {
    out[e.from]++;
    inn[e.to]++;
  }
  let isolated = 0;
  for (let v = 0; v < n; v++) isolated += out[v] + inn[v] === 0 ? 1 : 0;
  if (countParts(g) - isolated > 1) return 0;
  let odd = 0;
  let plus = 0;
  let minus = 0;
  let other = 0;
  for (let v = 0; v < n; v++) {
    const d = out[v] - inn[v];
    odd += (out[v] + inn[v]) % 2;
    plus += d === 1 ? 1 : 0;
    minus += d === -1 ? 1 : 0;
    other += d < -1 || d > 1 ? 1 : 0;
  }
  if (g.directed()) {
    if (plus + minus + other === 0) return 2;
    return plus === 1 && minus === 1 && other === 0 ? 1 : 0;
  }
  return odd === 0 ? 2 : odd === 2 ? 1 : 0;
}

/** Two sides by BFS (edges both ways), or empty when an edge stays inside a side */
function referenceSides(g: Graph): number[] {
  const n = g.nodeCount();
  const side = new Array<number>(n).fill(-1);
  for (let root = 0; root < n; root++) {
    if (side[root] >= 0) continue;
    side[root] = 0;
    const queue = [root];
    while (queue.length > 0) {
      const u = queue.shift()!;
      for (const e of g.edges()) {
        if (e.from !== u && e.to !== u) continue;
        const w = e.from === u ? e.to : e.from;
        if (side[w] < 0) {
          side[w] = 1 - side[u];
          queue.push(w);
        } else if (side[w] === side[u]) {
          return [];
        }
      }
    }
  }
  return side;
}

/** Shortest-path distances over the edges both ways */
function referenceDistances(g: Graph): number[][] {
  const n = g.nodeCount();
  const d = Array.from({ length: n }, () => new Array<number>(n).fill(INF_DISTANCE));
  for (let v = 0; v < n; v++) d[v][v] = 0;
  for (const e of g.edges()) {
    d[e.from][e.to] = Math.min(d[e.from][e.to], e.weight);
    d[e.to][e.from] = Math.min(d[e.to][e.from], e.weight);
  }
  for (let k = 0; k < n; k++) {
    for (let i = 0; i < n; i++) {
      for (let j = 0; j < n; j++) {
        if (d[i][k] < INF_DISTANCE && d[k][j] < INF_DISTANCE)
          d[i][j] = Math.min(d[i][j], d[i][k] + d[k][j]);
      }
    }
  }
  return d;
}

function algorithm(id: string): GraphAlgorithm {
  const a = findGraphAlgorithm(id);
  expect(a, `${id} is registered`).toBeDefined();
  return a!;
}

/** Runs to the end; checks lines, calls, replay and undo. Returns the tracer for further checks. */
function runAndReplay(g: Graph, a: GraphAlgorithm, name: string): GraphTracer {
  const tracer = new GraphTracer(g.nodeCount(), g.edgeCount(), false);
  const events: Event[] = [];
  for (const e of a.run(tracer, g)) {
    events.push(e);
    if (events.length > 2_000_000) throw new Error(`${name}: too many steps`);
  }
  const start = initialGraphState(g.nodeCount(), g.edgeCount(), false);
  const state = cloneGraphState(start);
  let linesOk = true;
  for (const e of events) {
    applyGraph(state, e);
    linesOk &&= e.line < a.pseudocode.length;
  }
  expect(linesOk, `${name}: every line is in the pseudocode`).toBe(true);
  expect(state, `${name}: replay gives the tracer's state`).toEqual(tracer.state);
  // Every return pops the frame on top; kinds index the signatures
  const stack: string[] = [];
  let callsOk = true;
  for (const e of events) {
    if (e.type === EventType.Call) {
      const frame = frameOf(e);
      callsOk &&= frame.kind >= 0 && frame.kind < (a.calls?.length ?? 0);
      stack.push(JSON.stringify(frame));
    } else if (e.type === EventType.Return) {
      callsOk &&= stack.pop() === JSON.stringify(frameOf(e));
    }
  }
  expect(callsOk, `${name}: calls match the signatures and returns`).toBe(true);
  expect(stack.length, `${name}: call stack empty at the end`).toBe(0);
  for (let i = events.length - 1; i >= 0; i--) undoGraph(state, events[i]);
  expect(state, `${name}: undoing all steps restores the start`).toEqual(start);
  return tracer;
}

/** Checks that the colouring is proper and the message counts its colours; returns the number */
function checkColouring(c: Case, id: string): number {
  const g = c.graph;
  const name = `${id} ${c.name}`;
  const t = runAndReplay(g, algorithm(id), name);
  const group = t.state.group;
  expect(
    group.every((x) => x >= 0),
    `${name}: every node coloured`,
  ).toBe(true);
  expect(
    g.edges().every((e) => group[e.from] !== group[e.to]),
    `${name}: the ends of every edge differ`,
  ).toBe(true);
  const colours = group.length === 0 ? 0 : Math.max(...group) + 1;
  expect(new Set(group).size, `${name}: colours 0..k-1 all used`).toBe(colours);
  expect(t.messages[t.messages.length - 1], `${name}: the message gives the number`).toContain(
    ` ${colours} colour`,
  );
  return colours;
}

describe('milestone 3.5 graph algorithms', () => {
  it(
    'registers them',
    () => {
      for (const id of [
        'kosaraju',
        'articulation',
        'hierholzer',
        'greedy_colouring',
        'dsatur',
        'bipartite',
        'tsp_nearest',
        'tsp_2opt',
      ])
        algorithm(id);
    },
    SLOW,
  );

  it(
    'finds the cut vertices and bridges that brute force finds',
    () => {
      for (const c of CASES) {
        const g = c.graph;
        const name = `articulation ${c.name}`;
        const t = runAndReplay(g, algorithm('articulation'), name);
        const parts = countParts(g);
        for (let v = 0; v < g.nodeCount(); v++) {
          expect(t.markOf(v) === NodeMark.Path, `${name}: cut vertex ${v}`).toBe(
            countParts(g, v) > parts,
          );
        }
        for (let e = 0; e < g.edgeCount(); e++) {
          expect(t.edgeMarkOf(e) === EdgeMark.Tree, `${name}: bridge ${e}`).toBe(
            countParts(g, -1, e) > parts,
          );
        }
        expect(t.state.calls, `${name}: one visit per node`).toBe(g.nodeCount());
      }
    },
    SLOW,
  );

  it(
    'Kosaraju finds the components Tarjan finds',
    () => {
      for (const c of CASES) {
        const g = c.graph;
        const name = `kosaraju ${c.name}`;
        const k = runAndReplay(g, algorithm('kosaraju'), name);
        const t = runAndReplay(g, algorithm('tarjan'), `tarjan ${c.name}`);
        expect(
          k.state.group.every((x) => x >= 0),
          `${name}: every node in one`,
        ).toBe(true);
        expect(samePartition(k.state.group, t.state.group), `${name}: = Tarjan`).toBe(true);
        expect(samePartition(k.state.group, referenceComponents(g)), `${name}: = reference`).toBe(
          true,
        );
        expect(k.state.calls, `${name}: two visits per node`).toBe(2 * g.nodeCount());
      }
    },
    SLOW,
  );

  it(
    'Hierholzer walks every edge once, or reports that it cannot',
    () => {
      let found = 0;
      for (const c of CASES) {
        const g = c.graph;
        const name = `hierholzer ${c.name}`;
        const t = runAndReplay(g, algorithm('hierholzer'), name);
        const kind = eulerKind(g);
        const walk = t.path;
        if (kind === 0) {
          expect(walk, `${name}: no walk without an Euler path`).toEqual([]);
          continue;
        }
        found++;
        expect(walk.length, `${name}: one node more than edges`).toBe(g.edgeCount() + 1);
        expect(walk[0] === walk[walk.length - 1], `${name}: closed exactly for a circuit`).toBe(
          kind === 2,
        );
        const used = new Array<boolean>(g.edgeCount()).fill(false);
        for (let i = 0; i + 1 < walk.length; i++) {
          const e = g.findEdge(walk[i], walk[i + 1]);
          expect(e >= 0 && !used[e], `${name}: step ${i} takes an unused edge`).toBe(true);
          used[e] = true;
        }
        for (let e = 0; e < g.edgeCount(); e++) {
          expect(t.edgeMarkOf(e), `${name}: every edge is in the tour`).toBe(EdgeMark.Tree);
        }
      }
      expect(found, 'Euler walks found').toBeGreaterThanOrEqual(60);
    },
    SLOW,
  );

  it(
    'colours properly, DSatur mostly with no more colours than greedy',
    () => {
      let dsaturWorse = 0;
      let bipartiteGraphs = 0;
      for (const c of CASES) {
        const greedy = checkColouring(c, 'greedy_colouring');
        const dsatur = checkColouring(c, 'dsatur');
        dsaturWorse += dsatur > greedy ? 1 : 0;
        if (referenceSides(c.graph).length > 0 && c.graph.edgeCount() > 0) {
          // DSatur is exact on bipartite graphs
          expect(dsatur, `dsatur ${c.name}: 2 colours on a bipartite graph`).toBe(2);
          bipartiteGraphs++;
        }
      }
      expect(dsaturWorse * 10, 'DSatur worse than greedy on at most 10%').toBeLessThanOrEqual(
        CASES.length,
      );
      expect(bipartiteGraphs).toBeGreaterThanOrEqual(20);
    },
    SLOW,
  );

  it(
    'decides bipartiteness like the reference and shows an odd cycle',
    () => {
      for (const c of CASES) {
        const g = c.graph;
        const name = `bipartite ${c.name}`;
        const t = runAndReplay(g, algorithm('bipartite'), name);
        const bipartite = referenceSides(g).length > 0 || g.nodeCount() === 0;
        const cycle = t.path;
        expect(cycle.length === 0, `${name}: verdict = the reference`).toBe(bipartite);
        if (bipartite) {
          const group = t.state.group;
          expect(
            group.every((x) => x === 0 || x === 1),
            `${name}: two sides`,
          ).toBe(true);
          expect(
            g.edges().every((e) => group[e.from] !== group[e.to]),
            `${name}: every edge joins the two sides`,
          ).toBe(true);
          continue;
        }
        expect(cycle.length % 2, `${name}: the cycle is odd`).toBe(1);
        expect(new Set(cycle).size, `${name}: the cycle is simple`).toBe(cycle.length);
        for (let i = 0; i < cycle.length; i++) {
          const a = cycle[i];
          const b = cycle[(i + 1) % cycle.length];
          expect(g.findEdge(a, b) >= 0 || g.findEdge(b, a) >= 0, `${name}: cycle edge ${i}`).toBe(
            true,
          );
        }
      }
    },
    SLOW,
  );

  it(
    'TSP tours visit every node once, and 2-opt is no longer than nearest neighbour',
    () => {
      for (const c of CASES) {
        const g = c.graph;
        const n = g.nodeCount();
        const d = referenceDistances(g);
        const possible =
          n > 0 && !g.hasNegativeWeight() && d[g.start()].every((x) => x < INF_DISTANCE);
        const costs = [0, 0];
        ['tsp_nearest', 'tsp_2opt'].forEach((id, which) => {
          const name = `${id} ${c.name}`;
          const t = runAndReplay(g, algorithm(id), name);
          const tour = t.path;
          if (!possible) {
            expect(tour, `${name}: no tour on a split graph or with negative weights`).toEqual([]);
            return;
          }
          expect(tour.length, `${name}: a closed tour of every node`).toBe(n + 1);
          expect(tour[0], `${name}: from the start`).toBe(g.start());
          expect(tour[n], `${name}: back to the start`).toBe(g.start());
          expect(new Set(tour.slice(0, n)).size, `${name}: every node once`).toBe(n);
          for (let k = 0; k + 1 < tour.length; k++) costs[which] += d[tour[k]][tour[k + 1]];
          expect(
            t.messages[t.messages.length - 1],
            `${name}: the message gives the cost`,
          ).toContain(`cost ${costs[which]}`);
        });
        if (possible)
          expect(costs[1], `tsp ${c.name}: 2-opt <= nearest`).toBeLessThanOrEqual(costs[0]);
      }
    },
    SLOW,
  );
});
