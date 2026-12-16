// Graph algorithms on random graphs, against simple reference implementations (tests/graph_test.cpp
// without the path searches): all-pairs distances, spanning trees, topological order and strongly
// connected components. Every run must also replay and undo exactly.
import { describe, expect, it } from 'vitest';
import { Event, EventType } from './event';
import { ALL_PRESETS, Graph, GraphPreset, makeGraph, presetName } from './graph';
import { GRAPH_ALGORITHMS, GraphAlgorithm, findGraphAlgorithm } from './graph-algorithms';
import {
  EdgeMark,
  GraphTracer,
  INF_DISTANCE,
  NodeMark,
  applyGraph,
  cloneGraphState,
  initialGraphState,
  matrixPath,
  undoGraph,
} from './graph-state';
import { Rng } from './random';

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
  if (nodes >= 2) {
    const start = rng.uniform(0, nodes - 1);
    const goal = rng.uniform(0, nodes - 2);
    g.setStart(start);
    g.setGoal(goal >= start ? goal + 1 : goal);
  }
  return g;
}

/** Reference Bellman-Ford from a source; negativeCycle = a negative cycle is reachable from it */
function bellmanFord(g: Graph, source: number): { dist: number[]; negativeCycle: boolean } {
  const n = g.nodeCount();
  const dist = new Array<number>(n).fill(INF_DISTANCE);
  dist[source] = 0;
  for (let pass = 0; pass <= n; pass++) {
    let changed = false;
    for (let u = 0; u < n; u++) {
      if (dist[u] >= INF_DISTANCE) continue;
      for (const a of g.neighbors(u)) {
        if (dist[u] + a.cost < dist[a.to]) {
          dist[a.to] = dist[u] + a.cost;
          changed = true;
        }
      }
    }
    if (!changed) return { dist, negativeCycle: false };
    if (pass === n) return { dist, negativeCycle: true };
  }
  return { dist, negativeCycle: false };
}

function anyNegativeCycle(g: Graph): boolean {
  for (let s = 0; s < g.nodeCount(); s++) if (bellmanFord(g, s).negativeCycle) return true;
  return false;
}

function hops(g: Graph, source: number): number[] {
  const d = new Array<number>(g.nodeCount()).fill(INF_DISTANCE);
  const queue = [source];
  d[source] = 0;
  while (queue.length) {
    const u = queue.shift()!;
    for (const a of g.neighbors(u)) {
      if (d[a.to] === INF_DISTANCE) {
        d[a.to] = d[u] + 1;
        queue.push(a.to);
      }
    }
  }
  return d;
}

/** Kosaraju: component id per node */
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

/** Reference minimum spanning forest weight and edge count (Kruskal with its own union-find) */
function referenceForest(g: Graph): { weight: number; count: number } {
  const order = Array.from({ length: g.edgeCount() }, (_, i) => i);
  order.sort((a, b) => g.edges()[a].weight - g.edges()[b].weight);
  const parent = Array.from({ length: g.nodeCount() }, (_, i) => i);
  const find = (x: number): number => (parent[x] === x ? x : (parent[x] = find(parent[x])));
  let weight = 0;
  let count = 0;
  for (const e of order) {
    const a = find(g.edges()[e].from);
    const b = find(g.edges()[e].to);
    if (a !== b) {
      parent[a] = b;
      weight += g.edges()[e].weight;
      count++;
    }
  }
  return { weight, count };
}

/** Runs to the end; checks replay and undo. Returns the tracer for further checks. */
function runAndReplay(
  g: Graph,
  matrix: boolean,
  algorithm: GraphAlgorithm,
  name: string,
): GraphTracer {
  const tracer = new GraphTracer(g.nodeCount(), g.edgeCount(), matrix);
  const events: Event[] = [];
  for (const e of algorithm.run(tracer, g)) {
    events.push(e);
    if (events.length > 2_000_000) throw new Error(`${name}: too many steps`);
  }
  const start = initialGraphState(g.nodeCount(), g.edgeCount(), matrix);
  const state = cloneGraphState(start);
  for (const e of events) {
    applyGraph(state, e);
    expect(e.line, `${name}: every line is in the pseudocode`).toBeLessThan(
      algorithm.pseudocode.length,
    );
  }
  expect(state, `${name}: replay gives the tracer's state`).toEqual(tracer.state);
  expect(state.frames.length, `${name}: call stack empty at the end`).toBe(0);
  for (let i = events.length - 1; i >= 0; i--) undoGraph(state, events[i]);
  expect(state, `${name}: undoing all steps restores the start`).toEqual(start);
  return tracer;
}

function pathCost(g: Graph, path: number[]): number {
  let cost = 0;
  for (let i = 1; i < path.length; i++) {
    let best = INF_DISTANCE;
    for (const a of g.neighbors(path[i - 1])) if (a.to === path[i]) best = Math.min(best, a.cost);
    if (best === INF_DISTANCE) return INF_DISTANCE;
    cost += best;
  }
  return cost;
}

function algorithm(id: string): GraphAlgorithm {
  const a = findGraphAlgorithm(id);
  if (!a) throw new Error(`no algorithm ${id}`);
  return a;
}

describe('graph algorithms', () => {
  it('lists the graph algorithms with unique ids, in the desktop order', () => {
    // The first seven in this order; later milestones append (flow.ts: max flow and matching)
    const ids = GRAPH_ALGORITHMS.map((a) => a.id);
    expect(new Set(ids).size).toBe(ids.length);
    for (const id of ['edmonds_karp', 'dinic', 'hopcroft_karp'])
      expect(findGraphAlgorithm(id), id).toBeDefined();
    expect(ids.slice(0, 7)).toEqual([
      'floyd_warshall',
      'johnson',
      'prim',
      'kruskal',
      'boruvka',
      'topological',
      'tarjan',
    ]);
    expect(findGraphAlgorithm('nope')).toBeUndefined();
  });

  for (const id of ['floyd_warshall', 'johnson']) {
    it(`${id}: distances = Bellman-Ford from every node, negative cycles detected`, () => {
      const rng = new Rng(5);
      const all = algorithm(id);
      let cycles = 0;
      for (let round = 0; round < 300; round++) {
        const directed = round % 4 !== 0;
        const minWeight = round % 2 === 0 ? 1 : directed ? -8 : 1; // often enough a negative cycle
        const nodes = rng.uniform(1, 8);
        const density = 0.1 * rng.uniform(1, 5);
        const g = randomGraph(rng, nodes, density, minWeight, 15, directed);
        const name = `${id} round ${round}`;
        const tracer = runAndReplay(g, true, all, name);
        const cycle = anyNegativeCycle(g);
        if (cycle) cycles++;
        expect(
          tracer.negativeCycle,
          `${name}: negative cycle detected exactly when there is one`,
        ).toBe(cycle);
        if (cycle) continue;
        for (let s = 0; s < g.nodeCount(); s++) {
          const ref = bellmanFord(g, s).dist;
          for (let v = 0; v < g.nodeCount(); v++) {
            expect(tracer.matrixAt(s, v), `${name}: matrix = Bellman-Ford`).toBe(ref[v]);
          }
        }
        // The next-hop matrix gives a real path for every entry, and its cost is the entry
        for (let from = 0; from < g.nodeCount(); from++) {
          for (let to = 0; to < g.nodeCount(); to++) {
            const path = matrixPath(tracer.state, from, to);
            const distance = tracer.matrixAt(from, to);
            if (distance >= INF_DISTANCE) {
              expect(path).toEqual([]);
              continue;
            }
            expect(path[0]).toBe(from);
            expect(path[path.length - 1]).toBe(to);
            expect(pathCost(g, path), `${name}: path of exactly the entry's cost`).toBe(distance);
          }
        }
        // While Floyd-Warshall runs, the next hops agree with the distances at the end of every round
        if (id === 'floyd_warshall') {
          const replay = new GraphTracer(g.nodeCount(), g.edgeCount(), true);
          for (const e of all.run(replay, g)) {
            if (e.type !== EventType.Mark || e.value !== NodeMark.Visited) continue;
            for (let from = 0; from < g.nodeCount(); from++) {
              for (let to = 0; to < g.nodeCount(); to++) {
                const distance = replay.matrixAt(from, to);
                const path = matrixPath(replay.state, from, to);
                if (distance >= INF_DISTANCE) expect(path).toEqual([]);
                else expect(pathCost(g, path), `${name}: round paths`).toBe(distance);
              }
            }
          }
        }
      }
      expect(cycles, `${id}: rounds with a negative cycle`).toBeGreaterThanOrEqual(20);
    });
  }

  it('Floyd-Warshall and Johnson agree', () => {
    const rng = new Rng(17);
    for (let round = 0; round < 100; round++) {
      const g = randomGraph(rng, rng.uniform(1, 9), 0.1 * rng.uniform(1, 5), -3, 12, true);
      const fw = runAndReplay(g, true, algorithm('floyd_warshall'), `fw ${round}`);
      const jo = runAndReplay(g, true, algorithm('johnson'), `johnson ${round}`);
      expect(fw.negativeCycle).toBe(jo.negativeCycle);
      if (!fw.negativeCycle)
        expect(Array.from(fw.state.matrix)).toEqual(Array.from(jo.state.matrix));
    }
  });

  it('spanning trees: Prim, Kruskal and Boruvka find a minimum spanning forest of the same weight', () => {
    const rng = new Rng(8);
    const weights = new Map<string, number[]>();
    for (const id of ['prim', 'kruskal', 'boruvka']) {
      const mst = algorithm(id);
      const list: number[] = [];
      weights.set(id, list);
      for (let round = 0; round < 300; round++) {
        const nodes = rng.uniform(1, 10);
        const density = 0.1 * rng.uniform(1, 6);
        const g = randomGraph(
          rng,
          nodes,
          density,
          round % 3 === 0 ? -5 : 1,
          round % 2 === 0 ? 4 : 20,
          false,
        );
        const name = `${id} round ${round}`;
        const tracer = runAndReplay(g, false, mst, name);
        const ref = referenceForest(g);
        let weight = 0;
        let count = 0;
        const parent = Array.from({ length: g.nodeCount() }, (_, i) => i);
        const find = (x: number): number => (parent[x] === x ? x : find(parent[x]));
        let acyclic = true;
        for (let e = 0; e < g.edgeCount(); e++) {
          if (tracer.edgeMarkOf(e) !== EdgeMark.Tree) continue;
          const edge = g.edges()[e];
          weight += edge.weight;
          count++;
          const a = find(edge.from);
          const b = find(edge.to);
          acyclic = acyclic && a !== b;
          parent[a] = b;
        }
        expect(acyclic, `${name}: the chosen edges form no cycle`).toBe(true);
        expect(count, `${name}: edge count`).toBe(ref.count);
        expect(weight, `${name}: weight`).toBe(ref.weight);
        list.push(weight);
      }
    }
    // Same seed for each algorithm would give the same graphs; here each gets its own, so compare
    // all three on shared graphs as well
    const shared = new Rng(9);
    for (let round = 0; round < 100; round++) {
      const g = randomGraph(
        shared,
        shared.uniform(1, 10),
        0.1 * shared.uniform(1, 6),
        -5,
        20,
        round % 2 === 0,
      );
      const results = ['prim', 'kruskal', 'boruvka'].map((id) => {
        const t = runAndReplay(g, false, algorithm(id), `${id} shared ${round}`);
        let w = 0;
        for (let e = 0; e < g.edgeCount(); e++)
          if (t.edgeMarkOf(e) === EdgeMark.Tree) w += g.edges()[e].weight;
        return w;
      });
      expect(results[1]).toBe(results[0]);
      expect(results[2]).toBe(results[0]);
    }
  });

  it('topological order is valid or the cycle is found; Tarjan = Kosaraju', () => {
    const rng = new Rng(13);
    const topo = algorithm('topological');
    const tarjan = algorithm('tarjan');
    for (let round = 0; round < 300; round++) {
      const dag = round % 2 === 0;
      const nodes = rng.uniform(1, 9);
      const density = 0.1 * rng.uniform(1, 4);
      const g = randomGraph(rng, nodes, density, 1, 9, true);
      if (dag) {
        // Keep only edges from a lower to a higher node: no cycles
        for (let e = g.edgeCount() - 1; e >= 0; e--)
          if (g.edges()[e].from > g.edges()[e].to) g.removeEdge(e);
      }
      const ref = referenceComponents(g);
      const cycle = ref.some((c) => ref.filter((x) => x === c).length > 1);

      let name = `topological round ${round}`;
      const t = runAndReplay(g, false, topo, name);
      const order = t.path;
      expect(order.length < g.nodeCount(), `${name}: incomplete exactly with a cycle`).toBe(cycle);
      if (!cycle) {
        const position = new Array<number>(g.nodeCount());
        order.forEach((v, i) => (position[v] = i));
        expect(
          g.edges().every((e) => position[e.from] < position[e.to]),
          `${name}: every edge points forward`,
        ).toBe(true);
      }

      name = `tarjan round ${round}`;
      const s = runAndReplay(g, false, tarjan, name);
      expect(samePartition(s.state.group, ref), `${name}: components = Kosaraju's`).toBe(true);
      expect(
        Array.from(s.state.group).every((c) => c >= 0),
        `${name}: every node in one`,
      ).toBe(true);
      expect(s.state.frames.length).toBe(0);
      expect(s.state.calls, `${name}: one visit call per node`).toBe(g.nodeCount());
    }
    // Undirected graphs are refused by the topological sort, but Tarjan finds the connected parts
    const g = randomGraph(rng, 6, 0.3, 1, 5, false);
    expect(runAndReplay(g, false, topo, 'topological undirected').path).toEqual([]);
    const s = runAndReplay(g, false, tarjan, 'tarjan undirected');
    expect(samePartition(s.state.group, referenceComponents(g))).toBe(true);
  });

  it('every algorithm replays and undoes on every preset', () => {
    for (const preset of ALL_PRESETS) {
      for (const directed of [false, true]) {
        const g = makeGraph(preset, 12, directed, 4);
        for (const a of GRAPH_ALGORITHMS)
          runAndReplay(g, !!a.usesMatrix, a, `${a.id} on ${presetName(preset)}`);
      }
    }
  });
});

describe('graph', () => {
  it('edits: add, move, remove nodes and edges', () => {
    const g = new Graph();
    expect(g.addNode(0.1, 0.2)).toBe(0);
    expect(g.addNode(2, -1)).toBe(1);
    expect(g.nodes()[1]).toEqual({ x: 1, y: 0 });
    g.addNode(0.5, 0.5);
    expect(g.addEdge(0, 0, 3)).toBe(-1);
    expect(g.addEdge(0, 1, 3)).toBe(0);
    expect(g.addEdge(1, 0, 4)).toBe(0); // undirected: the same edge, new weight
    expect(g.edges()[0].weight).toBe(4);
    expect(g.addEdge(1, 2, 5)).toBe(1);
    expect(g.neighbors(1).map((a) => [a.to, a.cost, a.edge])).toEqual([
      [0, 4, 0],
      [2, 5, 1],
    ]);
    g.setDirected(true);
    expect(g.findEdge(1, 0)).toBe(-1);
    expect(g.addEdge(1, 0, 6)).toBe(2); // directed: the other direction is another edge
    expect(g.predecessors(0).map((a) => a.to)).toEqual([1]);
    g.setStart(2);
    g.setGoal(1);
    const copy = g.clone();
    expect(copy.equals(g)).toBe(true);
    g.removeNode(0);
    expect(g.nodeCount()).toBe(2);
    expect(g.edges()).toEqual([{ from: 0, to: 1, weight: 5 }]);
    expect([g.start(), g.goal()]).toEqual([1, 0]);
    expect(copy.equals(g)).toBe(false);
    for (let i = 0; i < 30; i++) g.addNode(0.5, 0.5);
    expect(g.nodeCount()).toBe(Graph.MAX_NODES);
    expect(Graph.nodeName(0) + Graph.nodeName(25) + Graph.nodeName(26)).toBe('AZ26');
  });

  it('the heuristic never overestimates', () => {
    const rng = new Rng(3);
    for (let round = 0; round < 50; round++) {
      const g = randomGraph(rng, rng.uniform(2, 8), 0.4, 1, 60, round % 2 === 0);
      const ref = bellmanFord(g, g.goal());
      for (let u = 0; u < g.nodeCount(); u++) {
        // Distances to the goal: on directed graphs, measure from u
        const d = g.directed() ? bellmanFord(g, u).dist[g.goal()] : ref.dist[u];
        if (d < INF_DISTANCE) expect(g.heuristic(u, g.goal())).toBeLessThanOrEqual(d);
      }
    }
  });

  it('presets: the right shape, and deterministic per seed', () => {
    for (const preset of ALL_PRESETS) {
      for (const nodes of [2, 3, 8, 15, 26]) {
        for (const seed of [1, 2]) {
          for (const directed of [false, true]) {
            const g = makeGraph(preset, nodes, directed, seed);
            const name = `${presetName(preset)} n=${nodes} seed ${seed}${directed ? ' directed' : ''}`;
            expect(
              g.equals(makeGraph(preset, nodes, directed, seed)),
              `${name}: deterministic`,
            ).toBe(true);
            expect(g.nodeCount(), `${name}: node count`).toBe(nodes);
            expect(g.start(), `${name}: start and goal differ`).not.toBe(g.goal());
            const cycle = anyNegativeCycle(g);
            if (preset === GraphPreset.NegativeEdges) {
              expect(cycle, `${name}: no negative cycle`).toBe(false);
              expect(nodes < 8 || g.hasNegativeWeight(), `${name}: has negative weights`).toBe(
                true,
              );
            }
            if (preset === GraphPreset.NegativeCycle && nodes >= 3) {
              expect(cycle, `${name}: has a negative cycle`).toBe(true);
            }
            if (preset === GraphPreset.TwoParts) {
              expect(
                bellmanFord(g, g.start()).dist[g.goal()],
                `${name}: goal in the other part`,
              ).toBe(INF_DISTANCE);
            }
            if (preset === GraphPreset.Dag) {
              const c = referenceComponents(g);
              expect(new Set(c).size, `${name}: acyclic`).toBe(nodes);
            }
            if (preset === GraphPreset.FlowNetwork) {
              expect(
                g.directed() && g.start() === 0 && g.goal() === nodes - 1,
                `${name}: directed, from the first node to the last`,
              ).toBe(true);
              expect(hops(g, g.start())[g.goal()], `${name}: the sink can be reached`).toBeLessThan(
                INF_DISTANCE,
              );
            }
            if (preset === GraphPreset.Bipartite) {
              const left = Math.trunc((nodes + 1) / 2);
              expect(
                !g.directed() && g.edges().every((e) => e.from < left && e.to >= left),
                `${name}: undirected, edges only between the columns`,
              ).toBe(true);
            }
            if (preset === GraphPreset.Euler) {
              // A closed walk from node 0: balanced degrees, and every node on it reachable
              const out = new Array<number>(nodes).fill(0);
              const into = new Array<number>(nodes).fill(0);
              for (const e of g.edges()) {
                out[e.from]++;
                into[e.to]++;
              }
              const reach = hops(g, 0);
              const balanced = out.every((o, v) =>
                directed ? o === into[v] : (o + into[v]) % 2 === 0,
              );
              const connected = out.every((o, v) => o + into[v] === 0 || reach[v] < INF_DISTANCE);
              expect(g.directed(), `${name}: directed as asked`).toBe(directed);
              expect(
                nodes < 3 || (balanced && g.edgeCount() >= nodes),
                `${name}: an Euler circuit`,
              ).toBe(true);
              expect(nodes !== 2 || g.edgeCount() === 1, `${name}: two nodes, one edge`).toBe(true);
              expect(connected, `${name}: the walk's nodes can be reached from the first`).toBe(
                true,
              );
            }
            if ((preset === GraphPreset.Random || preset === GraphPreset.Mesh) && !directed) {
              expect(hops(g, g.start())[g.goal()], `${name}: connected`).toBeLessThan(INF_DISTANCE);
            }
          }
        }
      }
    }
    expect(
      makeGraph(GraphPreset.Random, 10, false, 1).equals(
        makeGraph(GraphPreset.Random, 10, false, 2),
      ),
    ).toBe(false);
  });
});
