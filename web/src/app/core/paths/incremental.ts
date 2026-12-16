// Incremental searches for dynamic pathfinding: LPA* and D* Lite repair their result when costs change
// while they run, instead of starting over. A line-for-line port of src/core/paths/incremental.cpp.
//
// Both keep two numbers per node: g, the distance as in Dijkstra, and rhs, a one-step lookahead (the
// best g of a neighbour plus the move). A node is consistent when g == rhs; exactly the inconsistent
// nodes are in the queue. A cost change only gives the nodes next to it a new rhs; the search then
// fixes the inconsistencies that spread from there and keeps everything else it knew.
//
// Events: g and the parent are the node's distance and parent (Reach), rhs is its label (NodeLabel),
// queued nodes are Frontier, consistent reached ones Visited, the path Path. D* Lite's agent is node
// group 1 and the cells it walked group 0.
//
// Changes (SearchProblem.changes) are applied at checks before each expansion and after each move,
// once the run has emitted as many events as the change's `at`: so a run replayed with the same
// changes gives the same events, and the grid tab can restart it and seek back to where it was.
import { GraphTracer, INF_DISTANCE, NodeMark } from '../graph-state';
import { Grid } from '../grid';
import { Arc, CellChange, CostChange, SearchProblem } from '../search-space';
import { MinHeap, Optimality, PathAlgorithm, Run } from './common';

/** Where each part of the two algorithms is in its pseudocode */
interface Lines {
  init: number;
  pop: number;
  settle: number;
  raise: number;
  neighbours: number;
  path: number;
  move: number;
  change: number;
  rhs: number;
  queue: number;
}
const LPA_LINES: Lines = {
  init: 0,
  pop: 2,
  settle: 3,
  raise: 4,
  neighbours: 5,
  path: 6,
  move: 6,
  change: 7,
  rhs: 8,
  queue: 9,
};
const DSTAR_LINES: Lines = {
  init: 0,
  pop: 2,
  settle: 4,
  raise: 5,
  neighbours: 6,
  path: 7,
  move: 8,
  change: 9,
  rhs: 10,
  queue: 11,
};

function formatCost(p: SearchProblem, cost: number): string {
  return p.grid ? (cost / 10).toFixed(1) : String(cost);
}

function plural(count: number, one: string, many: string): string {
  return `${count} ${count === 1 ? one : many}`;
}

type Key = [number, number];
const keyLess = (a: Key, b: Key): boolean => a[0] < b[0] || (a[0] === b[0] && a[1] < b[1]);

/**
 * One run of LPA* (forward: from the start towards the goal) or D* Lite (backward: from the goal
 * towards the agent, which walks from the start)
 */
class Incremental {
  /** Events passed on so far (counted by the caller): changes with at <= emitted are due */
  emitted = 0;
  private readonly lines: Lines;
  private readonly n: number;
  /** Where the search starts: the start (LPA*) or the goal (D* Lite) */
  private readonly source: number;
  /** What it searches for: the goal, or the agent's cell */
  private target: number;
  /** D* Lite: the agent's cell at the last cost change */
  private last: number;
  private km = 0;
  /** (key, stamp, node): ties go to the older entry, so runs are deterministic */
  private readonly open = new MinHeap();
  private order = 0;
  /** The neighbour rhs came from */
  private readonly via: Int32Array;
  /** The stamp of the node's live queue entry, -1 = not queued */
  private readonly queued: Float64Array;
  private readonly seen: Int32Array;
  private seenStamp = 0;
  /** The cells marked as the path */
  private plan: number[] = [];
  /** The next change to apply */
  private next = 0;
  /** A change was applied (D* Lite replans after a move) */
  private changed = false;

  constructor(
    private readonly t: GraphTracer,
    private readonly p: SearchProblem,
    private readonly backward: boolean,
  ) {
    this.lines = backward ? DSTAR_LINES : LPA_LINES;
    this.n = p.space.nodeCount();
    this.source = backward ? p.goal : p.start;
    this.target = backward ? p.start : p.goal;
    this.last = p.start;
    this.via = new Int32Array(this.n).fill(-1);
    this.queued = new Float64Array(this.n).fill(-1);
    this.seen = new Int32Array(this.n);
  }

  *lpaStar(): Run {
    yield* this.begin();
    for (;;) {
      yield* this.compute();
      yield* this.showPath();
      if (!this.pending()) return;
      // Done, but the user changed costs: apply the next change and repair
      yield* this.applyDue(true);
    }
  }

  *dStarLite(): Run {
    const t = this.t;
    const p = this.p;
    yield* this.begin();
    yield t.group(this.target, 1, this.lines.init);
    const walked = [this.target];
    let walkedCost = 0;
    yield* this.compute();
    while (this.target !== p.goal) {
      // Costs changed since the last move: replan from here
      this.changed = false;
      yield* this.applyDue(false);
      if (this.changed) yield* this.compute();
      if (this.g(this.target) >= INF_DISTANCE) {
        // Walled in: the run ends here, unless the user changed costs since (the same events
        // either way, so a change made at the end lands where it was made)
        yield* this.noPath(this.lines.path);
        if (!this.pending()) return;
        yield* this.applyDue(true);
        yield* this.compute();
        continue;
      }
      yield* this.showPath();
      // Move to the successor with the smallest c(start, s) + g(s)
      let next = -1;
      let best = INF_DISTANCE;
      let step = 0;
      for (const arc of p.space.neighbors(this.target)) {
        if (this.g(arc.to) < INF_DISTANCE && arc.cost + this.g(arc.to) < best) {
          best = arc.cost + this.g(arc.to);
          next = arc.to;
          step = arc.cost;
        }
      }
      if (next < 0) {
        yield* this.noPath(this.lines.path); // not reached: g(start) < inf means a successor has one
        return;
      }
      // The new cell first: mid-move both are the agent's, so neither can become a wall
      t.beginStep();
      yield t.group(next, 1, this.lines.move);
      yield t.group(this.target, 0, this.lines.move);
      this.target = next;
      walked.push(next);
      walkedCost += step;
    }
    // Arrived: the walked cells are the path
    t.beginStep();
    t.path = walked;
    yield t.message(
      `Arrived at the goal: ${plural(walked.length - 1, 'move', 'moves')}, cost ${formatCost(p, walkedCost)}`,
      this.lines.move,
    );
    for (let i = 0; i < walked.length; i++) {
      const cell = walked[i];
      const parent = i + 1 < walked.length ? walked[i + 1] : t.parentOf(cell);
      if (t.parentOf(cell) !== parent) {
        yield t.reach(cell, parent, this.g(cell), this.lines.move, NodeMark.Path);
      } else if (t.markOf(cell) !== NodeMark.Path) {
        yield t.mark(cell, NodeMark.Path, this.lines.move);
      }
    }
  }

  private g(u: number): number {
    return this.t.distanceOf(u);
  }
  private rhs(u: number): number {
    return this.t.labelOf(u);
  }
  /** LPA*: estimate from u to the goal. D* Lite: from the agent to u. */
  private h(u: number): number {
    return this.backward
      ? this.p.space.heuristic(this.target, u)
      : this.p.space.heuristic(u, this.target);
  }
  private key(u: number): Key {
    const m = Math.min(this.g(u), this.rhs(u));
    if (m >= INF_DISTANCE) return [INF_DISTANCE, INF_DISTANCE];
    return [m + this.h(u) + this.km, m];
  }
  private push(u: number): void {
    const [k1, k2] = this.key(u);
    this.queued[u] = this.order;
    this.open.push(k1, k2, this.order++, u);
  }
  /** Drops queue entries that were replaced or removed */
  private dropStale(): void {
    while (!this.open.empty && this.queued[this.open.top()[3]] !== this.open.top()[2]) {
      this.open.pop();
    }
  }
  /** The mark of a node that is not on the path */
  private restMark(u: number): NodeMark {
    if (this.queued[u] >= 0) return NodeMark.Frontier;
    return this.g(u) < INF_DISTANCE ? NodeMark.Visited : NodeMark.Unseen;
  }
  private pending(): boolean {
    return this.p.changes !== undefined && this.next < this.p.changes.length;
  }

  private *begin(): Run {
    yield this.t.reach(this.source, -1, INF_DISTANCE, this.lines.init, NodeMark.Frontier);
    yield this.t.label(this.source, 0, this.lines.init);
    this.push(this.source);
  }

  /** UpdateVertex: a new rhs from the neighbours' g, and into or out of the queue */
  private *update(v: number): Run {
    const t = this.t;
    if (v !== this.source) {
      // LPA*: the best way in from a predecessor; D* Lite: the best way on through a successor
      const arcs = this.backward ? this.p.space.neighbors(v) : this.p.space.predecessors(v);
      let best = INF_DISTANCE;
      let via = -1;
      for (const arc of arcs) {
        if (this.g(arc.to) < INF_DISTANCE && this.g(arc.to) + arc.cost < best) {
          best = this.g(arc.to) + arc.cost;
          via = arc.to;
        }
      }
      this.via[v] = via;
      if (best !== this.rhs(v)) yield t.label(v, best, this.lines.rhs);
    }
    if (this.g(v) !== this.rhs(v)) {
      this.push(v);
      if (t.markOf(v) !== NodeMark.Frontier) yield t.mark(v, NodeMark.Frontier, this.lines.queue);
    } else {
      this.queued[v] = -1;
      if (t.markOf(v) === NodeMark.Frontier) yield t.mark(v, this.restMark(v), this.lines.queue);
    }
  }

  /**
   * ComputeShortestPath: expands inconsistent nodes until the target is consistent and nothing in
   * the queue could still make it cheaper
   */
  private *compute(): Run {
    const t = this.t;
    for (;;) {
      yield* this.applyDue(false);
      this.dropStale();
      if (this.open.empty) return;
      const [k1, k2, , u] = this.open.top();
      if (
        !keyLess([k1, k2], this.key(this.target)) &&
        this.g(this.target) === this.rhs(this.target)
      ) {
        return;
      }
      this.open.pop();
      this.queued[u] = -1;
      if (keyLess([k1, k2], this.key(u))) {
        this.push(u); // D* Lite: km grew since u was queued, so its key did too
        continue;
      }
      t.beginStep();
      yield t.mark(u, NodeMark.Visited, this.lines.pop);
      if (this.g(u) > this.rhs(u)) {
        // Overconsistent: a cheaper way was found, settle it
        yield t.reach(u, this.via[u], this.rhs(u), this.lines.settle, NodeMark.Visited);
      } else {
        // Underconsistent: its way got more expensive; forget g and look again
        yield t.reach(
          u,
          -1,
          INF_DISTANCE,
          this.lines.raise,
          this.rhs(u) < INF_DISTANCE ? NodeMark.Frontier : NodeMark.Unseen,
        );
        yield* this.update(u);
      }
      const around: Arc[] = this.backward
        ? this.p.space.predecessors(u)
        : this.p.space.neighbors(u);
      for (const arc of around) yield* this.update(arc.to);
    }
  }

  /** Applies the changes that are due; force: at least the next one (the run would end otherwise) */
  private *applyDue(force: boolean): Run {
    while (this.pending() && (this.p.changes![this.next].at <= this.emitted || force)) {
      force = false;
      yield* this.apply(this.p.changes![this.next++]);
    }
  }

  private *apply(change: CostChange): Run {
    const grid = this.p.editable;
    if (!grid) return;
    const t = this.t;
    const p = this.p;
    // The agent's cell, the start and the goal never become walls
    const cells: CellChange[] = [];
    let added = 0;
    let removed = 0;
    let weights = 0;
    for (const c of change.cells) {
      if (
        c.cell < 0 ||
        c.cell >= this.n ||
        grid.weight(c.cell) === c.weight ||
        (c.weight === Grid.WALL &&
          (c.cell === p.start ||
            c.cell === p.goal ||
            c.cell === this.source ||
            c.cell === this.target))
      ) {
        continue;
      }
      if (c.weight === Grid.WALL) added++;
      else if (grid.isWall(c.cell)) removed++;
      else weights++;
      cells.push(c);
    }
    if (cells.length === 0) return;
    this.changed = true;
    const parts: string[] = [];
    if (added > 0) parts.push(plural(added, 'wall added', 'walls added'));
    if (removed > 0) parts.push(plural(removed, 'wall removed', 'walls removed'));
    if (weights > 0) parts.push(plural(weights, 'weight changed', 'weights changed'));
    t.beginStep();
    yield t.message(
      `Costs changed (${parts.join(', ')}): update the cells around them`,
      this.lines.change,
    );
    if (this.backward) {
      // The keys already queued were computed from where the agent was: km keeps them comparable
      this.km += p.space.heuristic(this.last, this.target);
      this.last = this.target;
    }
    for (const c of cells) grid.setWeight(c.cell, c.weight);
    // A changed cell changes the moves into and out of it, and the diagonal moves past it (they need
    // both straight cells open): update it and its 8 neighbours
    this.seenStamp++;
    const affected: number[] = [];
    for (const c of cells) {
      for (let dy = -1; dy <= 1; dy++) {
        for (let dx = -1; dx <= 1; dx++) {
          const x = grid.xOf(c.cell) + dx;
          const y = grid.yOf(c.cell) + dy;
          if (!grid.inside(x, y)) continue;
          const v = grid.index(x, y);
          if (this.seen[v] !== this.seenStamp) {
            this.seen[v] = this.seenStamp;
            affected.push(v);
          }
        }
      }
    }
    for (const v of affected) yield* this.update(v);
  }

  /**
   * The cheapest way between start and goal by the current g: LPA* follows the cheapest
   * predecessors back from the goal, D* Lite the cheapest successors on from the agent. Empty = none.
   */
  private trace(): number[] {
    const cells: number[] = [];
    if (this.g(this.target) >= INF_DISTANCE) return cells;
    const end = this.backward ? this.p.goal : this.p.start;
    cells.push(this.target);
    for (let cur = this.target; cur !== end;) {
      const arcs = this.backward ? this.p.space.neighbors(cur) : this.p.space.predecessors(cur);
      let best = -1;
      let bestCost = INF_DISTANCE;
      for (const arc of arcs) {
        if (this.g(arc.to) < INF_DISTANCE && this.g(arc.to) + arc.cost < bestCost) {
          bestCost = this.g(arc.to) + arc.cost;
          best = arc.to;
        }
      }
      if (best < 0 || cells.length > this.n) return [];
      cells.push(best);
      cur = best;
    }
    if (!this.backward) cells.reverse();
    return cells;
  }

  /** Marks the path (LPA*) or the agent's plan (D* Lite); only the cells that changed since last time */
  private *showPath(): Run {
    const t = this.t;
    const cells = this.trace();
    if (cells.length === 0) {
      if (!this.backward) yield* this.noPath(this.lines.path);
      return;
    }
    // Each path cell's parent is the cell before it (LPA*) or after it (D* Lite: towards the goal)
    const parentOf = (i: number): number => {
      if (this.backward) return i + 1 < cells.length ? cells[i + 1] : -2;
      return i > 0 ? cells[i - 1] : -2; // -2 = any
    };
    this.seenStamp++;
    for (const cell of cells) this.seen[cell] = this.seenStamp;
    const drop: number[] = [];
    for (const cell of this.plan) {
      if (
        this.seen[cell] !== this.seenStamp &&
        t.markOf(cell) === NodeMark.Path &&
        t.groupOf(cell) < 0
      ) {
        drop.push(cell);
      }
    }
    const fix: number[] = [];
    for (let i = 0; i < cells.length; i++) {
      const parent = parentOf(i);
      if (
        t.markOf(cells[i]) !== NodeMark.Path ||
        (parent !== -2 && t.parentOf(cells[i]) !== parent)
      )
        fix.push(i);
    }
    const again = this.plan.length > 0;
    this.plan = cells;
    if (drop.length === 0 && fix.length === 0) return;
    t.beginStep();
    if (!this.backward) t.path = cells;
    const steps = plural(
      cells.length - 1,
      this.backward ? 'move' : 'step',
      this.backward ? 'moves' : 'steps',
    );
    const cost = formatCost(this.p, this.g(this.target));
    if (this.backward) {
      yield t.message(
        `${again ? 'New plan' : 'Plan'}: ${steps} to the goal, cost ${cost}`,
        this.lines.path,
      );
    } else {
      yield t.message(
        `${again ? 'Path repaired' : 'Path found'}: ${steps}, cost ${cost}`,
        this.lines.path,
      );
    }
    for (const cell of drop) yield t.mark(cell, this.restMark(cell), this.lines.path);
    for (const i of fix) {
      const cell = cells[i];
      const parent = parentOf(i);
      if (parent !== -2 && t.parentOf(cell) !== parent) {
        yield t.reach(cell, parent, this.g(cell), this.lines.path, NodeMark.Path);
      } else {
        yield t.mark(cell, NodeMark.Path, this.lines.path);
      }
    }
  }

  private *noPath(line: number): Run {
    const t = this.t;
    t.beginStep();
    t.path = [];
    yield t.message('No path: the goal cannot be reached', line);
    for (const cell of this.plan) {
      if (t.markOf(cell) === NodeMark.Path && t.groupOf(cell) < 0) {
        yield t.mark(cell, this.restMark(cell), line);
      }
    }
    this.plan = [];
  }
}

/** Counts the events, so the run knows which changes are due */
function* counted(run: Incremental, events: Run): Run {
  for (const e of events) {
    run.emitted++;
    yield e;
  }
}

function* lpaStar(t: GraphTracer, p: SearchProblem): Run {
  const run = new Incremental(t, p, false);
  yield* counted(run, run.lpaStar());
}

function* dStarLite(t: GraphTracer, p: SearchProblem): Run {
  const run = new Incremental(t, p, true);
  yield* counted(run, run.dStarLite());
}

export const INCREMENTAL_SEARCHES: PathAlgorithm[] = [
  {
    id: 'lpastar',
    name: 'LPA*',
    family: 'Incremental (dynamic)',
    description:
      "Lifelong Planning A*: A* that can repair its path. Each cell has g (its distance) and rhs (the best neighbour's g plus the move); cells where they differ are inconsistent and queued. Paint walls or weights while it runs: only the cells next to the change get a new rhs, and the search fixes what spreads from there instead of starting over.",
    pseudocode: [
      'g = rhs = inf; rhs[start] = 0; open = [start]',
      'while top key < key(goal) or rhs[goal] != g[goal]:',
      '  u = pop lowest key [min(g, rhs) + h; min(g, rhs)]',
      '  if g[u] > rhs[u]: g[u] = rhs[u]   (settle)',
      '  else: g[u] = inf; update(u)   (raise)',
      '  for each successor v of u: update(v)',
      'follow the cheapest predecessors back from the goal',
      'costs change: update the changed cells and their neighbours; go to 2',
      'update(v): rhs[v] = min over predecessors u of g[u] + c(u, v)',
      '  if g[v] != rhs[v]: (re)queue v with its key, else take it out',
    ],
    time: 'O(E log V) per search',
    space: 'O(V)',
    optimality: Optimality.Cost,
    usesHeuristic: true,
    dynamic: true,
    stepUnit: 'expansion',
    run: lpaStar,
  },
  {
    id: 'dstar_lite',
    name: 'D* Lite',
    family: 'Incremental (dynamic)',
    description:
      'An agent walks from the start to the goal while the map changes, the way a robot discovers obstacles. LPA* searching backwards from the goal, so after a change the agent replans from where it stands and reuses the rest; km keeps the old queue keys valid as it moves. Paint a wall in its way while it walks.',
    pseudocode: [
      'g = rhs = inf; rhs[goal] = 0; open = [goal]; km = 0',
      'compute: while top key < key(start) or rhs[start] != g[start]:',
      '  u = pop lowest key [min(g, rhs) + h(start, u) + km; min(g, rhs)]',
      '  if its key grew (km changed): queue u again',
      '  else if g[u] > rhs[u]: g[u] = rhs[u]   (settle)',
      '  else: g[u] = inf; update(u)   (raise)',
      '  for each predecessor v of u: update(v)',
      'while start != goal: follow the cheapest successors (the plan)',
      '  start = argmin over successors s of c(start, s) + g[s]; move',
      '  costs changed: km += h(last, start); last = start; update; compute',
      'update(u): if u != goal: rhs[u] = min over successors s of c(u, s) + g[s]',
      '  if g[u] != rhs[u]: (re)queue u with its key, else take it out',
    ],
    time: 'O(E log V) per search',
    space: 'O(V)',
    optimality: Optimality.Cost,
    usesHeuristic: true,
    dynamic: true,
    walks: true,
    stepUnit: 'expansion',
    run: dStarLite,
  },
];
