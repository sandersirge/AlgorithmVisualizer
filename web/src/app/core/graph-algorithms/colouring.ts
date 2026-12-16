// Graph colouring (greedy, DSatur) and the bipartiteness check (2-colouring by BFS). Edges count as
// undirected; a node's group is its colour. (src/core/graph_algorithms/colouring.cpp)
import { Graph } from '../graph';
import { EdgeMark, GraphTracer, NodeMark } from '../graph-state';
import { GraphAlgorithm, GraphKind, Run, complexity } from './common';
import { incidentArcs } from './connectivity';

function colourCount(colours: number): string {
  return `${colours}` + (colours === 1 ? ' colour' : ' colours');
}

/** The smallest colour not in `taken` */
function smallestFree(taken: boolean[]): number {
  let c = 0;
  while (c < taken.length && taken[c]) c++;
  return c;
}

function* greedyColouring(t: GraphTracer, g: Graph): Run {
  const n = g.nodeCount();
  const colour = new Array<number>(n).fill(-1);
  let colours = 0;
  for (let v = 0; v < n; v++) {
    t.beginStep();
    yield t.mark(v, NodeMark.Frontier, 0);
    const arcs = incidentArcs(g, v);
    const taken = new Array<boolean>(n).fill(false);
    for (const arc of arcs) {
      const c = colour[arc.to];
      if (c >= 0) {
        taken[c] = true;
        yield t.markEdge(arc.edge, EdgeMark.Candidate, 1);
      }
    }
    const c = smallestFree(taken);
    colour[v] = c;
    colours = Math.max(colours, c + 1);
    yield t.group(v, c, 2);
    yield t.mark(v, NodeMark.Visited, 2);
    for (const arc of arcs) {
      if (t.edgeMarkOf(arc.edge) === EdgeMark.Candidate)
        yield t.markEdge(arc.edge, EdgeMark.None, 2);
    }
  }
  yield t.message('Proper colouring with ' + colourCount(colours), 3);
}

/** label = saturation: the number of different colours among the node's neighbours */
function* dsatur(t: GraphTracer, g: Graph): Run {
  const n = g.nodeCount();
  const colour = new Array<number>(n).fill(-1);
  const degree: number[] = [];
  // seen[v][c]: a neighbour of v has colour c
  const seen = Array.from({ length: n }, () => new Array<boolean>(n).fill(false));
  for (let v = 0; v < n; v++) {
    degree.push(incidentArcs(g, v).length);
    yield t.label(v, 0, 0);
  }
  let colours = 0;
  for (let step = 0; step < n; step++) {
    // Highest saturation, then most edges, then the first node
    let v = -1;
    for (let u = 0; u < n; u++) {
      if (colour[u] >= 0) continue;
      if (
        v < 0 ||
        t.labelOf(u) > t.labelOf(v) ||
        (t.labelOf(u) === t.labelOf(v) && degree[u] > degree[v])
      )
        v = u;
    }
    t.beginStep();
    yield t.mark(v, NodeMark.Frontier, 1);
    const c = smallestFree(seen[v]);
    colour[v] = c;
    colours = Math.max(colours, c + 1);
    yield t.group(v, c, 2);
    yield t.mark(v, NodeMark.Visited, 2);
    for (const arc of incidentArcs(g, v)) {
      const w = arc.to;
      if (colour[w] < 0 && !seen[w][c]) {
        seen[w][c] = true;
        yield t.label(w, t.labelOf(w) + 1, 3);
      }
    }
  }
  yield t.message('Proper colouring with ' + colourCount(colours), 4);
}

/**
 * Breadth-first search that gives the two ends of every edge different sides (groups 0 and 1);
 * distance = depth in the search tree. An edge inside one side closes an odd cycle, which is shown.
 */
function* bipartite(t: GraphTracer, g: Graph): Run {
  const n = g.nodeCount();
  if (n === 0) return;
  const parentEdge = new Array<number>(n).fill(-1);
  const roots = [g.start()];
  for (let v = 0; v < n; v++) roots.push(v);
  const queue: number[] = [];
  for (const root of roots) {
    if (t.groupOf(root) >= 0) continue;
    t.beginStep();
    yield t.reach(root, -1, 0, 0);
    yield t.group(root, 0, 0);
    queue.push(root);
    while (queue.length > 0) {
      const u = queue.shift()!;
      t.beginStep();
      yield t.mark(u, NodeMark.Visited, 1);
      for (const arc of incidentArcs(g, u)) {
        const w = arc.to;
        if (t.groupOf(w) < 0) {
          parentEdge[w] = arc.edge;
          yield t.reach(w, u, t.distanceOf(u) + 1, 2);
          yield t.group(w, 1 - t.groupOf(u), 2);
          yield t.markEdge(arc.edge, EdgeMark.Tree, 2);
          queue.push(w);
        } else if (t.groupOf(w) === t.groupOf(u)) {
          yield t.markEdge(arc.edge, EdgeMark.Rejected, 3);
          // The tree paths from u and w up to the first node they share
          const up = [u];
          while (t.parentOf(up[up.length - 1]) >= 0) up.push(t.parentOf(up[up.length - 1]));
          const down = [w];
          while (!up.includes(down[down.length - 1])) down.push(t.parentOf(down[down.length - 1]));
          // u .. meeting point .. w
          const cycle = up.slice(0, up.indexOf(down[down.length - 1]) + 1);
          for (let i = down.length - 2; i >= 0; i--) cycle.push(down[i]);
          for (const x of cycle) yield t.mark(x, NodeMark.Path, 4);
          for (let i = 0; i + 1 < cycle.length; i++) {
            // Consecutive cycle nodes are a child and its parent
            const child = t.parentOf(cycle[i]) === cycle[i + 1] ? cycle[i] : cycle[i + 1];
            yield t.markEdge(parentEdge[child], EdgeMark.Rejected, 4);
          }
          t.path = cycle;
          const names = cycle.map((x) => ' ' + Graph.nodeName(x)).join('');
          yield t.message(`Not bipartite: odd cycle${names} (${cycle.length} edges)`, 4);
          return;
        }
      }
    }
  }
  const sides = ['', ''];
  for (let v = 0; v < n; v++) sides[t.groupOf(v)] += ' ' + Graph.nodeName(v);
  yield t.message('Bipartite: sides' + sides[0] + ' and' + sides[1], 5);
}

export const colouringAlgorithms: GraphAlgorithm[] = [
  {
    id: 'greedy_colouring',
    name: 'Greedy colouring',
    family: 'Colouring',
    description:
      'Colours the nodes so that the two ends of every edge differ. Takes the nodes in order (A, B, C, ...) and gives each the smallest colour that none of its already coloured neighbours has. Fast, but the order matters: it can use many more colours than needed.',
    pseudocode: [
      'for each node v in order A, B, C, ...:',
      "  look at the colours of v's coloured neighbours",
      '  give v the smallest colour none of them has',
      'the number of colours used (at least the chromatic number)',
    ],
    complexity: complexity('O(V + E)', 'O(V)'),
    kind: GraphKind.Undirected,
    stepUnit: 'node',
    run: greedyColouring,
  },
  {
    id: 'dsatur',
    name: 'DSatur colouring',
    family: 'Colouring',
    description:
      'Greedy colouring in a smarter order: always colours next the node whose neighbours already have the most different colours (its saturation, shown on the node), ties broken by the number of edges. The most constrained node goes first, which usually needs fewer colours than the plain order.',
    pseudocode: [
      'saturation of every node = 0',
      'v = the uncoloured node with the highest saturation (ties: most edges)',
      '  give v the smallest colour none of its neighbours has',
      '  uncoloured neighbours that had not seen this colour: saturation + 1',
      'the number of colours used',
    ],
    complexity: complexity('O(V^2 + E)', 'O(V^2)'),
    kind: GraphKind.Undirected,
    labelName: 'sat',
    stepUnit: 'node',
    run: dsatur,
  },
  {
    id: 'bipartite',
    name: 'Bipartiteness check',
    family: 'Colouring',
    description:
      'Can the nodes be split into two sides so that every edge goes from one side to the other? A breadth-first search puts each new node on the other side than the node it came from. An edge between two nodes of the same side closes a cycle of odd length, and then it is impossible.',
    pseudocode: [
      'for each node without a side: side[v] = 0; queue = [v]',
      '  u = queue.pop()',
      '  for each edge (u, w): if w has no side: side[w] = 1 - side[u]; queue w',
      '    elif side[w] == side[u]: the edge stays inside one side',
      '      tree paths from u and w to where they meet + the edge = an odd cycle',
      'every edge joins the two sides: bipartite',
    ],
    complexity: complexity('O(V + E)', 'O(V)'),
    kind: GraphKind.Undirected,
    distanceName: 'depth',
    stepUnit: 'node',
    run: bipartite,
  },
];
