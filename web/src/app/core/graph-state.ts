import { Frame, applyFrame, callEvent, returnEvent, undoFrame } from './call-stack';
import { Event, EventType, event } from './event';

/** What a node looks like in the grid and graph views */
export enum NodeMark {
  Unseen,
  Frontier, // in the queue / open set (or on the current IDA* path, or on Tarjan's stack)
  Visited, // expanded / closed
  Path, // on the found path
  FrontierB, // bidirectional search: frontier of the search from the goal
  VisitedB, // bidirectional search: expanded from the goal
  Scanned, // jump point search: passed over while jumping
}

/** What an edge looks like in the graph view */
export enum EdgeMark {
  None,
  Candidate, // waiting in a queue (Prim) or being looked at
  Tree, // part of the result
  Rejected, // looked at and dropped
  Cut, // crosses the minimum cut (maximum flow)
}

export const INF_DISTANCE = Infinity;
export const NO_LABEL = Infinity;

/** Visual state of a graph algorithm (per node, per edge, and a distance matrix for all pairs) */
export interface GraphState {
  marks: Uint8Array;
  distance: Float64Array;
  parent: Int32Array;
  label: Float64Array;
  group: Int32Array;
  edgeMarks: Uint8Array;
  edgeLabel: Float64Array; // NO_LABEL = none
  matrixSize: number;
  matrix: Float64Array;
  next: Int32Array;
  frames: Frame[];
  /** Maze generation runs: every grid cell's weight (0 = wall), changed by CellWeight; empty otherwise */
  cells: Uint8Array;
  visited: number;
  reached: number;
  accepted: number;
  matrixWrites: number;
  calls: number;
}

export function initialGraphState(nodes: number, edges = 0, matrix = false): GraphState {
  const m = matrix ? nodes : 0;
  return {
    marks: new Uint8Array(nodes),
    distance: new Float64Array(nodes).fill(INF_DISTANCE),
    parent: new Int32Array(nodes).fill(-1),
    label: new Float64Array(nodes).fill(NO_LABEL),
    group: new Int32Array(nodes).fill(-1),
    edgeMarks: new Uint8Array(edges),
    edgeLabel: new Float64Array(edges).fill(NO_LABEL),
    matrixSize: m,
    matrix: new Float64Array(m * m).fill(INF_DISTANCE),
    next: new Int32Array(m * m).fill(-1),
    frames: [],
    cells: new Uint8Array(0),
    visited: 0,
    reached: 0,
    accepted: 0,
    matrixWrites: 0,
    calls: 0,
  };
}

export function cloneGraphState(s: GraphState): GraphState {
  return {
    ...s,
    marks: s.marks.slice(),
    distance: s.distance.slice(),
    parent: s.parent.slice(),
    label: s.label.slice(),
    group: s.group.slice(),
    edgeMarks: s.edgeMarks.slice(),
    edgeLabel: s.edgeLabel.slice(),
    matrix: s.matrix.slice(),
    next: s.next.slice(),
    frames: s.frames.map((f) => ({ kind: f.kind, args: [...f.args] as Frame['args'] })),
    cells: s.cells.slice(),
  };
}

export function matrixAt(s: GraphState, row: number, column: number): number {
  return s.matrix[row * s.matrixSize + column];
}

export function nextAt(s: GraphState, row: number, column: number): number {
  return s.next[row * s.matrixSize + column];
}

function countsAsVisited(mark: number): boolean {
  return mark === NodeMark.Visited || mark === NodeMark.VisitedB;
}

export function applyGraph(s: GraphState, e: Event): void {
  const i = e.a;
  switch (e.type) {
    case EventType.Reach:
      s.marks[i] = e.flags >> 4;
      s.distance[i] = e.value;
      s.parent[i] = e.b;
      s.reached++;
      break;
    case EventType.Mark:
      s.marks[i] = e.value;
      if (countsAsVisited(e.value)) s.visited++;
      break;
    case EventType.EdgeMark:
      s.edgeMarks[i] = e.value;
      if (e.value === EdgeMark.Tree) s.accepted++;
      break;
    case EventType.MatrixSet:
      s.matrix[e.a * s.matrixSize + e.b] = e.value;
      s.next[e.a * s.matrixSize + e.b] = e.c;
      s.matrixWrites++;
      break;
    case EventType.NodeLabel:
      s.label[i] = e.value;
      break;
    case EventType.EdgeLabel:
      s.edgeLabel[i] = e.value;
      break;
    case EventType.NodeGroup:
      s.group[i] = e.value;
      break;
    case EventType.CellWeight:
      s.cells[i] = e.value;
      break;
    case EventType.Call:
    case EventType.Return:
      s.calls += applyFrame(s.frames, e);
      break;
    default:
      break;
  }
}

export function undoGraph(s: GraphState, e: Event): void {
  const i = e.a;
  switch (e.type) {
    case EventType.Reach:
      s.marks[i] = e.flags & 0x0f;
      s.distance[i] = e.old;
      s.parent[i] = e.c;
      s.reached--;
      break;
    case EventType.Mark:
      s.marks[i] = e.old;
      if (countsAsVisited(e.value)) s.visited--;
      break;
    case EventType.EdgeMark:
      s.edgeMarks[i] = e.old;
      if (e.value === EdgeMark.Tree) s.accepted--;
      break;
    case EventType.MatrixSet:
      s.matrix[e.a * s.matrixSize + e.b] = e.old;
      s.next[e.a * s.matrixSize + e.b] = e.flags - 1;
      s.matrixWrites--;
      break;
    case EventType.NodeLabel:
      s.label[i] = e.old;
      break;
    case EventType.EdgeLabel:
      s.edgeLabel[i] = e.old;
      break;
    case EventType.NodeGroup:
      s.group[i] = e.old;
      break;
    case EventType.CellWeight:
      s.cells[i] = e.old;
      break;
    case EventType.Call:
    case EventType.Return:
      s.calls += undoFrame(s.frames, e);
      break;
    default:
      break;
  }
}

export const graphStateOps = { apply: applyGraph, undo: undoGraph, clone: cloneGraphState };

/** The best known path from `from` to `to` in an all-pairs state, by following the next hops */
export function matrixPath(s: GraphState, from: number, to: number): number[] {
  const n = s.matrixSize;
  if (from < 0 || to < 0 || from >= n || to >= n || matrixAt(s, from, to) >= INF_DISTANCE)
    return [];
  const path = [from];
  for (let at = from; at !== to;) {
    at = nextAt(s, at, to);
    if (at < 0 || path.length > n) return [];
    path.push(at);
  }
  return path;
}

/**
 * The data of a graph algorithm. Every method changes the tracer's own state and returns the
 * event for the algorithm to yield. Results that are not drawn (the path, the order, a negative
 * cycle) are kept for the tests.
 */
export class GraphTracer {
  readonly state: GraphState;
  path: number[] = [];
  negativeCycle = false;
  readonly messages: string[] = [];
  private beginNext = false;

  constructor(nodes: number, edges = 0, matrix = false) {
    this.state = initialGraphState(nodes, edges, matrix);
  }

  nodeCount(): number {
    return this.state.marks.length;
  }
  markOf(node: number): NodeMark {
    return this.state.marks[node];
  }
  distanceOf(node: number): number {
    return this.state.distance[node];
  }
  parentOf(node: number): number {
    return this.state.parent[node];
  }
  labelOf(node: number): number {
    return this.state.label[node];
  }
  groupOf(node: number): number {
    return this.state.group[node];
  }
  edgeMarkOf(edge: number): EdgeMark {
    return this.state.edgeMarks[edge];
  }
  edgeLabelOf(edge: number): number {
    return this.state.edgeLabel[edge];
  }
  matrixAt(row: number, column: number): number {
    return matrixAt(this.state, row, column);
  }
  depth(): number {
    return this.state.frames.length;
  }

  beginStep(): void {
    this.beginNext = true;
  }

  private record(e: Event): Event {
    applyGraph(this.state, e);
    e.begins = this.beginNext;
    this.beginNext = false;
    return e;
  }

  reach(
    node: number,
    parent: number,
    distance: number,
    line: number,
    mark = NodeMark.Frontier,
  ): Event {
    return this.record(
      event({
        type: EventType.Reach,
        flags: this.state.marks[node] | (mark << 4),
        line,
        a: node,
        b: parent,
        c: this.state.parent[node],
        value: distance,
        old: this.state.distance[node],
      }),
    );
  }

  mark(node: number, mark: NodeMark, line: number): Event {
    return this.record(
      event({ type: EventType.Mark, line, a: node, value: mark, old: this.state.marks[node] }),
    );
  }

  markEdge(edge: number, mark: EdgeMark, line: number): Event {
    return this.record(
      event({
        type: EventType.EdgeMark,
        line,
        a: edge,
        value: mark,
        old: this.state.edgeMarks[edge],
      }),
    );
  }

  setMatrix(row: number, column: number, value: number, next: number, line: number): Event {
    return this.record(
      event({
        type: EventType.MatrixSet,
        flags: nextAt(this.state, row, column) + 1,
        line,
        a: row,
        b: column,
        c: next,
        value,
        old: matrixAt(this.state, row, column),
      }),
    );
  }

  label(node: number, value: number, line: number): Event {
    return this.record(
      event({ type: EventType.NodeLabel, line, a: node, value, old: this.state.label[node] }),
    );
  }

  /** The number shown on an edge (the flow through it) */
  edgeLabel(edge: number, value: number, line: number): Event {
    return this.record(
      event({
        type: EventType.EdgeLabel,
        line,
        a: edge,
        value,
        old: this.state.edgeLabel[edge],
      }),
    );
  }

  group(node: number, group: number, line: number): Event {
    return this.record(
      event({
        type: EventType.NodeGroup,
        line,
        a: node,
        value: group,
        old: this.state.group[node],
      }),
    );
  }

  message(text: string, line = -1): Event {
    this.messages.push(text);
    return this.record(event({ type: EventType.Message, line, a: this.messages.length - 1 }));
  }

  call(kind: number, a: number, b = -1, c = -1, line = -1): Event {
    return this.record(callEvent({ kind, args: [a, b, c] }, line));
  }

  ret(line = -1): Event {
    return this.record(returnEvent(this.state.frames[this.state.frames.length - 1], line));
  }
}
