import { Event, EventType } from '../core/event';
import { Graph } from '../core/graph';
import { EdgeMark, GraphState, NO_LABEL, NodeMark } from '../core/graph-state';
import {
  GROUP_COLOURS,
  THEME,
  easeInOut,
  fillPatternCircle,
  font,
  hexOf,
  readable,
  setStroke,
  textOn,
  withAlpha,
} from '../shared/theme';

type Rgb = [number, number, number];
const hex = (c: string): Rgb => {
  const p = parseInt(c.slice(1), 16);
  return [(p >> 16) & 255, (p >> 8) & 255, p & 255];
};
const mix = (a: Rgb, b: Rgb, t: number): Rgb => [
  a[0] + (b[0] - a[0]) * t,
  a[1] + (b[1] - a[1]) * t,
  a[2] + (b[2] - a[2]) * t,
];
const css = (c: Rgb, alpha = 1): string =>
  `rgba(${Math.round(c[0])}, ${Math.round(c[1])}, ${Math.round(c[2])}, ${alpha})`;

/** Group colours (components, sets) of the active theme */
export const groupColour = (g: number): string => GROUP_COLOURS[g % GROUP_COLOURS.length];

// Colours of the active theme (read on every frame: the theme can change)
const nodeColourOf = (mark: NodeMark): string | null => {
  switch (mark) {
    case NodeMark.Frontier:
      return THEME.frontier;
    case NodeMark.Visited:
      return THEME.visited;
    case NodeMark.Path:
      return THEME.path;
    case NodeMark.FrontierB:
      return THEME.frontierB;
    case NodeMark.VisitedB:
      return THEME.visitedB;
    case NodeMark.Scanned:
      return THEME.scanned;
    default:
      return null;
  }
};

const FADE = 300; // ms
export const MARGIN = 40;
export const NODE_RADIUS = 18;

export interface GraphScene {
  graph: Graph;
  state: GraphState;
  current: Event | null;
  /** True for path searches: parent links are drawn as the search tree */
  pathSearch: boolean;
  /** Max flow: source and sink rings, and during the run the residual arrows */
  flow: boolean;
  /** Matching: the weights mean nothing and are not drawn */
  matching: boolean;
  /** 0..1 through the current step's animation */
  progress: number;
  runId: number;
  showWeights: boolean;
  /** Text under a node (distances, labels) */
  values: (node: number) => string;
  highlight: number[]; // a path to draw (the found path or the matrix query), in order
  atEnd: boolean;
  hoverNode: number;
  hoverEdge: number;
  selectedEdge: number;
  /** Right-drag from this node to the mouse makes an edge */
  edgeFrom: number;
  mouse: [number, number];
  callNodes: number[];
  /** Zoom and pan */
  view: GraphView;
}

/**
 * The view: positions in the unit square scale to the area inside the margin, then by zoom around its
 * middle, then move by pan pixels. Node sizes, line widths and text do not scale.
 */
export interface GraphView {
  zoom: number;
  panX: number;
  panY: number;
}

export const IDENTITY_VIEW: GraphView = { zoom: 1, panX: 0, panY: 0 };
/** The view's zoom range */
export const MIN_ZOOM = 0.25;
export const MAX_ZOOM = 12;

export function nodePosition(
  graph: Graph,
  node: number,
  w: number,
  h: number,
  view: GraphView = IDENTITY_VIEW,
): [number, number] {
  const p = graph.nodes()[node];
  return [
    w / 2 + (p.x - 0.5) * (w - 2 * MARGIN) * view.zoom + view.panX,
    h / 2 + (p.y - 0.5) * (h - 2 * MARGIN) * view.zoom + view.panY,
  ];
}

/** The inverse of nodePosition: a point on the canvas in the unit square of node positions */
export function toGraph(
  view: GraphView,
  w: number,
  h: number,
  x: number,
  y: number,
): [number, number] {
  return [
    (x - w / 2 - view.panX) / ((w - 2 * MARGIN) * view.zoom) + 0.5,
    (y - h / 2 - view.panY) / ((h - 2 * MARGIN) * view.zoom) + 0.5,
  ];
}

/** The view zoomed by factor around the point (x, y) of the canvas: that point stays where it is */
export function zoomAt(
  view: GraphView,
  w: number,
  h: number,
  x: number,
  y: number,
  factor: number,
): GraphView {
  const [gx, gy] = toGraph(view, w, h, x, y);
  const zoom = Math.min(MAX_ZOOM, Math.max(MIN_ZOOM, view.zoom * factor));
  return {
    zoom,
    panX: x - w / 2 - (gx - 0.5) * (w - 2 * MARGIN) * zoom,
    panY: y - h / 2 - (gy - 0.5) * (h - 2 * MARGIN) * zoom,
  };
}

/** The view that fits the nodes into the canvas */
export function fitView(graph: Graph, w: number, h: number): GraphView {
  if (graph.nodeCount() === 0) return IDENTITY_VIEW;
  const xs = graph.nodes().map((p) => p.x);
  const ys = graph.nodes().map((p) => p.y);
  const [minX, maxX, minY, maxY] = [
    Math.min(...xs),
    Math.max(...xs),
    Math.min(...ys),
    Math.max(...ys),
  ];
  // Room for the node circles: their radius in the unit square
  const padX = NODE_RADIUS / Math.max(1, w - 2 * MARGIN);
  const padY = NODE_RADIUS / Math.max(1, h - 2 * MARGIN);
  const zoom = Math.min(
    MAX_ZOOM,
    Math.max(MIN_ZOOM, Math.min(1 / (maxX - minX + 2 * padX), 1 / (maxY - minY + 2 * padY))),
  );
  return {
    zoom,
    panX: -((minX + maxX) / 2 - 0.5) * (w - 2 * MARGIN) * zoom,
    panY: -((minY + maxY) / 2 - 0.5) * (h - 2 * MARGIN) * zoom,
  };
}

export function nodeAt(
  graph: Graph,
  w: number,
  h: number,
  x: number,
  y: number,
  view: GraphView = IDENTITY_VIEW,
): number {
  let best = -1;
  let bestD = NODE_RADIUS + 4;
  for (let n = 0; n < graph.nodeCount(); n++) {
    const [nx, ny] = nodePosition(graph, n, w, h, view);
    const d = Math.hypot(nx - x, ny - y);
    if (d < bestD) {
      bestD = d;
      best = n;
    }
  }
  return best;
}

/** The control point of an edge's curve: edges with a twin in the other direction bend apart */
function bend(
  graph: Graph,
  e: number,
  a: [number, number],
  b: [number, number],
): [number, number] | null {
  const edge = graph.edges()[e];
  if (!graph.directed() || graph.findEdge(edge.to, edge.from) < 0) return null;
  const dx = b[0] - a[0];
  const dy = b[1] - a[1];
  const len = Math.hypot(dx, dy) || 1;
  const off = Math.min(36, len * 0.18);
  return [(a[0] + b[0]) / 2 - (dy / len) * off, (a[1] + b[1]) / 2 + (dx / len) * off];
}

/** A point on the edge's line or curve at t in 0..1 */
function along(
  a: [number, number],
  b: [number, number],
  c: [number, number] | null,
  t: number,
): [number, number] {
  if (!c) return [a[0] + (b[0] - a[0]) * t, a[1] + (b[1] - a[1]) * t];
  const u = 1 - t;
  return [
    u * u * a[0] + 2 * u * t * c[0] + t * t * b[0],
    u * u * a[1] + 2 * u * t * c[1] + t * t * b[1],
  ];
}

export function edgeAt(
  graph: Graph,
  w: number,
  h: number,
  x: number,
  y: number,
  view: GraphView = IDENTITY_VIEW,
): number {
  let best = -1;
  let bestD = 8;
  graph.edges().forEach((edge, e) => {
    const a = nodePosition(graph, edge.from, w, h, view);
    const b = nodePosition(graph, edge.to, w, h, view);
    const c = bend(graph, e, a, b);
    for (let k = 1; k < 20; k++) {
      const [px, py] = along(a, b, c, k / 20);
      const d = Math.hypot(px - x, py - y);
      if (d < bestD) {
        bestD = d;
        best = e;
      }
    }
  });
  return best;
}

/** The edge drawn between u and v (either direction on undirected graphs) */
export function edgeBetween(graph: Graph, u: number, v: number): number {
  const e = graph.findEdge(u, v);
  if (e >= 0 || graph.directed()) return e >= 0 ? e : graph.findEdge(v, u);
  return graph.findEdge(v, u);
}

export class GraphRenderer {
  private nodeFrom: Rgb[] = [];
  private nodeShown: string[] = [];
  private nodeChanged: number[] = [];
  private edgeFrom: Rgb[] = [];
  private edgeShown: string[] = [];
  private edgeChanged: number[] = [];
  private runId = -1;

  draw(ctx: CanvasRenderingContext2D, w: number, h: number, s: GraphScene): void {
    const now = performance.now();
    const g = s.graph;
    const n = g.nodeCount();
    const m = g.edgeCount();
    ctx.clearRect(0, 0, w, h);
    if (n === 0) {
      ctx.fillStyle = THEME.muted;
      ctx.font = font(15);
      ctx.textAlign = 'center';
      ctx.fillText('Empty graph: click to add nodes, or pick a preset and Generate', w / 2, h / 2);
      return;
    }
    const pos = (v: number) => nodePosition(g, v, w, h, s.view);
    // Zoomed or moved: a faint frame where nodes can go (the unit square)
    const view = s.view;
    if (view.zoom !== 1 || view.panX !== 0 || view.panY !== 0) {
      const bw = (w - 2 * MARGIN) * view.zoom;
      const bh = (h - 2 * MARGIN) * view.zoom;
      ctx.strokeStyle = withAlpha(THEME.ink, 0.11);
      ctx.lineWidth = 1;
      ctx.strokeRect(w / 2 - bw / 2 + view.panX, h / 2 - bh / 2 + view.panY, bw, bh);
    }
    const stateOk = s.state.marks.length === n && s.state.edgeMarks.length === m;
    const restart =
      s.runId !== this.runId || this.nodeShown.length !== n || this.edgeShown.length !== m;
    if (restart) {
      this.runId = s.runId;
      this.nodeShown = new Array(n).fill('');
      this.nodeFrom = new Array(n).fill(hex(THEME.node));
      this.nodeChanged = new Array(n).fill(-1e9);
      this.edgeShown = new Array(m).fill('');
      this.edgeFrom = new Array(m).fill(hex(THEME.edge));
      this.edgeChanged = new Array(m).fill(-1e9);
    }

    // Target edge colours and widths
    const edgeColour: Rgb[] = new Array(m).fill(hex(THEME.edge));
    // The mark colour of each edge (its dash style with patterns on)
    const edgeMark: string[] = new Array(m).fill(THEME.edge);
    const edgeWidth: number[] = new Array(m).fill(2);
    if (stateOk) {
      for (let e = 0; e < m; e++) {
        switch (s.state.edgeMarks[e] as EdgeMark) {
          case EdgeMark.Candidate:
            edgeColour[e] = hex(THEME.frontier);
            edgeMark[e] = THEME.frontier;
            edgeWidth[e] = 3.5;
            break;
          case EdgeMark.Tree:
            edgeColour[e] = hex(THEME.sorted);
            edgeWidth[e] = 5;
            break;
          case EdgeMark.Rejected:
            edgeColour[e] = hex(THEME.rejected);
            edgeMark[e] = THEME.rejected;
            edgeWidth[e] = 1.5;
            break;
          case EdgeMark.Cut:
            edgeColour[e] = hex(THEME.goal);
            edgeWidth[e] = 5;
            break;
          case EdgeMark.None: {
            // Flow algorithms: an edge without a mark shows how much flows through it
            const flow = s.state.edgeLabel[e];
            if (flow !== NO_LABEL && flow > 0) {
              const capacity = Math.max(0, g.edges()[e].weight);
              edgeColour[e] = flow >= capacity ? hex(THEME.write) : hex(THEME.visited);
              edgeWidth[e] = capacity > 0 ? 2.5 + (4 * flow) / capacity : 2;
            }
            break;
          }
        }
      }
      if (s.pathSearch) {
        // The search tree: the link from each reached node to its parent
        for (let v = 0; v < n; v++) {
          const p = s.state.parent[v];
          const mark = s.state.marks[v] as NodeMark;
          if (p < 0 || mark === NodeMark.Unseen) continue;
          const e = edgeBetween(g, p, v);
          if (e < 0) continue;
          edgeColour[e] =
            mark === NodeMark.FrontierB || mark === NodeMark.VisitedB
              ? hex(THEME.frontierB)
              : hex(THEME.visited);
          edgeWidth[e] = 3.5;
        }
      }
    }
    const highlightEdges = new Set<number>();
    for (let i = 1; i < s.highlight.length; i++) {
      const e = edgeBetween(g, s.highlight[i - 1], s.highlight[i]);
      if (e >= 0) highlightEdges.add(e);
    }

    // Edges
    for (let e = 0; e < m; e++) {
      const edge = g.edges()[e];
      const a = pos(edge.from);
      const b = pos(edge.to);
      const c = bend(g, e, a, b);
      const key = edgeColour[e].join(',') + edgeWidth[e];
      if (key !== this.edgeShown[e]) {
        if (!restart && this.edgeShown[e] !== '') {
          this.edgeChanged[e] = now;
          this.edgeFrom[e] = this.shownEdgeColour(e, now, edgeColour[e]);
        }
        this.edgeShown[e] = key;
        this.edgeTarget[e] = edgeColour[e];
      }
      const t = Math.min(1, (now - this.edgeChanged[e]) / FADE);
      let colour = mix(this.edgeFrom[e], edgeColour[e], easeInOut(t));
      let width = edgeWidth[e];
      if (highlightEdges.has(e)) {
        colour = hex(THEME.path);
        width = 6;
      }
      if (e === s.hoverEdge || e === s.selectedEdge) width += 2;
      ctx.save();
      if (highlightEdges.has(e)) {
        ctx.shadowColor = THEME.path;
        ctx.shadowBlur = 14;
      }
      ctx.strokeStyle = css(colour);
      ctx.lineWidth = width;
      ctx.lineCap = 'round';
      if (!highlightEdges.has(e)) setStroke(ctx, edgeMark[e], width);
      this.edgePath(ctx, a, b, c);
      ctx.stroke();
      ctx.restore();
      if (highlightEdges.has(e) && s.atEnd) {
        ctx.save();
        ctx.strokeStyle = withAlpha(THEME.ink, 0.8);
        ctx.lineWidth = 2;
        ctx.setLineDash([8, 12]);
        // Dashes march from the path's start to its end
        const forward = s.highlight.indexOf(edge.from) < s.highlight.indexOf(edge.to);
        ctx.lineDashOffset = (forward ? -1 : 1) * (now / 30);
        this.edgePath(ctx, a, b, c);
        ctx.stroke();
        ctx.restore();
      }
      if (g.directed()) this.arrow(ctx, a, b, c, css(colour), width);
      const flow = stateOk ? s.state.edgeLabel[e] : NO_LABEL;
      // The residual graph during a flow run: an edge with flow can take it back, a faint arrow the
      // other way with that room
      if (flow !== NO_LABEL && flow > 0 && !s.atEnd) this.residual(ctx, a, b, flow);
      if (flow !== NO_LABEL || (s.showWeights && !s.matching)) {
        const [mx, my] = along(a, b, c, 0.5);
        const text = flow !== NO_LABEL ? `${flow}/${edge.weight}` : String(edge.weight);
        const full = flow !== NO_LABEL && flow > 0 && flow >= edge.weight;
        ctx.font = font(12);
        const tw = ctx.measureText(text).width + 8;
        const box = e === s.selectedEdge ? THEME.accentDim : THEME.captionBg;
        ctx.fillStyle = e === s.selectedEdge ? box : withAlpha(box, 0.9);
        ctx.beginPath();
        ctx.roundRect(mx - tw / 2, my - 9, tw, 18, 9);
        ctx.fill();
        ctx.fillStyle = readable(
          full ? THEME.write : edge.weight < 0 ? THEME.goal : THEME.edgeText,
          box,
        );
        ctx.textAlign = 'center';
        ctx.textBaseline = 'middle';
        ctx.fillText(text, mx, my + 0.5);
        ctx.textBaseline = 'alphabetic';
      }
    }

    // The edge being drawn
    if (s.edgeFrom >= 0 && s.edgeFrom < n) {
      const [x0, y0] = pos(s.edgeFrom);
      ctx.save();
      ctx.strokeStyle = withAlpha(THEME.ink, 0.7);
      ctx.setLineDash([6, 6]);
      ctx.lineWidth = 2;
      ctx.beginPath();
      ctx.moveTo(x0, y0);
      ctx.lineTo(s.mouse[0], s.mouse[1]);
      ctx.stroke();
      ctx.restore();
    }

    // A particle travels along the edge of the current step
    const ev = s.current;
    if (ev && s.progress < 1) {
      let from = -1;
      let to = -1;
      if (ev.type === EventType.Reach && ev.b >= 0) {
        from = ev.b;
        to = ev.a;
      } else if (ev.type === EventType.EdgeMark && ev.a < m) {
        from = g.edges()[ev.a].from;
        to = g.edges()[ev.a].to;
      } else if (ev.type === EventType.EdgeLabel && ev.a < m && ev.old !== NO_LABEL) {
        // Flow pushed back runs against the edge
        from = g.edges()[ev.a].from;
        to = g.edges()[ev.a].to;
        if (ev.value < ev.old) [from, to] = [to, from];
      }
      if (from >= 0 && to >= 0 && from < n && to < n) {
        const e = edgeBetween(g, from, to);
        let a = pos(from);
        let b = pos(to);
        let c: [number, number] | null = null;
        if (e >= 0) {
          const edge = g.edges()[e];
          c = bend(g, e, pos(edge.from), pos(edge.to));
          if (edge.from !== from) [a, b] = [b, a];
        }
        const t = easeInOut(s.progress);
        const [px, py] = along(a, b, c, t);
        const colour =
          ev.type === EventType.EdgeMark && ev.value === EdgeMark.Rejected
            ? THEME.rejected
            : ev.type === EventType.EdgeMark && ev.value === EdgeMark.Tree
              ? THEME.sorted
              : ev.type === EventType.EdgeLabel
                ? THEME.write
                : THEME.frontier;
        ctx.save();
        ctx.shadowColor = colour;
        ctx.shadowBlur = 16;
        ctx.fillStyle = THEME.current;
        ctx.beginPath();
        ctx.arc(px, py, 5, 0, Math.PI * 2);
        ctx.fill();
        ctx.fillStyle = colour;
        ctx.beginPath();
        ctx.arc(px, py, 3.5, 0, Math.PI * 2);
        ctx.fill();
        ctx.restore();
      }
    }

    // IDA*: the open calls, linked
    if (s.callNodes.length > 1) {
      ctx.save();
      ctx.strokeStyle = withAlpha(THEME.pivot, 0.8);
      ctx.lineWidth = 8;
      ctx.lineCap = 'round';
      ctx.lineJoin = 'round';
      ctx.beginPath();
      s.callNodes.forEach((v, i) => {
        const [x, y] = pos(v);
        if (i === 0) ctx.moveTo(x, y);
        else ctx.lineTo(x, y);
      });
      ctx.stroke();
      ctx.restore();
    }

    // Nodes
    const currentNode =
      ev &&
      (ev.type === EventType.Reach ||
        ev.type === EventType.Mark ||
        ev.type === EventType.NodeLabel ||
        ev.type === EventType.NodeGroup)
        ? ev.a
        : -1;
    for (let v = 0; v < n; v++) {
      const [x, y] = pos(v);
      // The fill's colour by name: its pattern with patterns on
      let targetName = THEME.node;
      // Group colours are no marks: no pattern for them (as the desktop app)
      let patternName: string | null = null;
      if (stateOk) {
        const group = s.state.group[v];
        const mark = s.state.marks[v] as NodeMark;
        // A node on the path keeps its group colour and gets a ring in the path colour
        if (group >= 0) targetName = groupColour(group);
        const markColour = nodeColourOf(mark);
        if (markColour && !(group >= 0 && (mark === NodeMark.Visited || mark === NodeMark.Path))) {
          targetName = markColour;
          patternName = markColour;
        }
      }
      const target = hex(targetName);
      const key = target.join(',');
      if (key !== this.nodeShown[v]) {
        if (!restart && this.nodeShown[v] !== '') {
          this.nodeFrom[v] = this.shownNodeColour(v, now);
          this.nodeChanged[v] = now;
        }
        this.nodeShown[v] = key;
        this.nodeTarget[v] = target;
      }
      const t = Math.min(1, (now - this.nodeChanged[v]) / FADE);
      const colour = mix(this.nodeFrom[v], target, easeInOut(t));
      // Ring pop when the node changed
      if (t < 1) {
        ctx.strokeStyle = css(target, 0.7 * (1 - t));
        ctx.lineWidth = 3;
        ctx.beginPath();
        ctx.arc(x, y, NODE_RADIUS + 4 + 16 * t, 0, Math.PI * 2);
        ctx.stroke();
      }
      const r = NODE_RADIUS * (t < 1 ? 1 + 0.18 * Math.sin(Math.PI * t) : 1);
      ctx.fillStyle = css(colour);
      ctx.beginPath();
      ctx.arc(x, y, r, 0, Math.PI * 2);
      ctx.fill();
      if (t >= 1 && patternName) fillPatternCircle(ctx, x, y, r, patternName);
      // A node with a group on the path (a bipartite check's odd cycle, D* Lite's walk): the fill
      // shows the group, this ring the path
      if (stateOk && s.state.group[v] >= 0 && s.state.marks[v] === NodeMark.Path) {
        ctx.strokeStyle = THEME.path;
        ctx.lineWidth = 3;
        ctx.beginPath();
        ctx.arc(x, y, r + 6, 0, Math.PI * 2);
        ctx.stroke();
      }
      // Start, goal, hover and current rings
      const rings: [string, number][] = [];
      if ((s.pathSearch || s.flow) && v === g.start()) rings.push([THEME.start, 3]);
      if ((s.pathSearch || s.flow) && v === g.goal()) rings.push([THEME.goal, 3]);
      if (v === s.hoverNode || v === s.edgeFrom) rings.push([THEME.ink, 1.5]);
      rings.forEach(([c, lw], i) => {
        ctx.strokeStyle = c;
        ctx.lineWidth = lw;
        ctx.beginPath();
        ctx.arc(x, y, r + 2 + i * 4, 0, Math.PI * 2);
        ctx.stroke();
      });
      if (v === currentNode) {
        const pulse = 0.5 + 0.5 * Math.sin(now / 130);
        ctx.strokeStyle = withAlpha(THEME.current, 0.5 + 0.5 * pulse);
        ctx.lineWidth = 2;
        ctx.beginPath();
        ctx.arc(x, y, r + 7 + 3 * pulse, 0, Math.PI * 2);
        ctx.stroke();
      }
      ctx.fillStyle = textOn(hexOf(colour));
      ctx.font = font(14, 'bold');
      ctx.textAlign = 'center';
      ctx.textBaseline = 'middle';
      ctx.fillText(Graph.nodeName(v), x, y + 0.5);
      const values = s.values(v);
      if (values) {
        ctx.font = font(12);
        const tw = ctx.measureText(values).width + 10;
        ctx.fillStyle = withAlpha(THEME.captionBg, 0.85);
        ctx.beginPath();
        ctx.roundRect(x - tw / 2, y + NODE_RADIUS + 4, tw, 18, 6);
        ctx.fill();
        ctx.fillStyle = THEME.text;
        ctx.fillText(values, x, y + NODE_RADIUS + 13.5);
      }
      ctx.textBaseline = 'alphabetic';
    }
  }

  private readonly edgeTarget: Rgb[] = [];
  private readonly nodeTarget: Rgb[] = [];

  private shownEdgeColour(e: number, now: number, fallback: Rgb): Rgb {
    const target = this.edgeTarget[e] ?? fallback;
    const t = Math.min(1, (now - this.edgeChanged[e]) / FADE);
    return mix(this.edgeFrom[e], target, easeInOut(t));
  }

  private shownNodeColour(v: number, now: number): Rgb {
    const target = this.nodeTarget[v] ?? hex(THEME.node);
    const t = Math.min(1, (now - this.nodeChanged[v]) / FADE);
    return mix(this.nodeFrom[v], target, easeInOut(t));
  }

  /** A faint arrow from b back to a beside the edge, with the room to push back */
  private residual(
    ctx: CanvasRenderingContext2D,
    a: [number, number],
    b: [number, number],
    room: number,
  ): void {
    const dx = b[0] - a[0];
    const dy = b[1] - a[1];
    const len = Math.hypot(dx, dy) || 1;
    const ux = dx / len;
    const uy = dy / len;
    // The side away from a twin's bend
    const ox = uy * 9;
    const oy = -ux * 9;
    const tip: [number, number] = [
      a[0] + ux * (NODE_RADIUS + 3) + ox,
      a[1] + uy * (NODE_RADIUS + 3) + oy,
    ];
    const tail: [number, number] = [
      b[0] - ux * (NODE_RADIUS + 3) + ox,
      b[1] - uy * (NODE_RADIUS + 3) + oy,
    ];
    ctx.save();
    ctx.strokeStyle = withAlpha(THEME.residual, 0.4);
    ctx.fillStyle = withAlpha(THEME.residual, 0.4);
    ctx.lineWidth = 1.5;
    ctx.beginPath();
    ctx.moveTo(tail[0], tail[1]);
    ctx.lineTo(tip[0] + ux * 7, tip[1] + uy * 7);
    ctx.stroke();
    ctx.beginPath();
    ctx.moveTo(tip[0], tip[1]);
    ctx.lineTo(tip[0] + ux * 9 - uy * 4.5, tip[1] + uy * 9 + ux * 4.5);
    ctx.lineTo(tip[0] + ux * 9 + uy * 4.5, tip[1] + uy * 9 - ux * 4.5);
    ctx.closePath();
    ctx.fill();
    ctx.font = font(11);
    ctx.textAlign = 'center';
    ctx.textBaseline = 'middle';
    ctx.fillStyle = THEME.muted;
    ctx.fillText(
      String(room),
      (tip[0] + tail[0]) / 2 + ox * 1.3,
      (tip[1] + tail[1]) / 2 + oy * 1.3,
    );
    ctx.textBaseline = 'alphabetic';
    ctx.restore();
  }

  private edgePath(
    ctx: CanvasRenderingContext2D,
    a: [number, number],
    b: [number, number],
    c: [number, number] | null,
  ): void {
    ctx.beginPath();
    ctx.moveTo(a[0], a[1]);
    if (c) ctx.quadraticCurveTo(c[0], c[1], b[0], b[1]);
    else ctx.lineTo(b[0], b[1]);
  }

  private arrow(
    ctx: CanvasRenderingContext2D,
    a: [number, number],
    b: [number, number],
    c: [number, number] | null,
    colour: string,
    width: number,
  ): void {
    // The tip sits on the target node's rim; the direction is the curve's tangent there
    const towards = c ?? a;
    const dx = b[0] - towards[0];
    const dy = b[1] - towards[1];
    const len = Math.hypot(dx, dy) || 1;
    const ux = dx / len;
    const uy = dy / len;
    const tipX = b[0] - ux * (NODE_RADIUS + 2);
    const tipY = b[1] - uy * (NODE_RADIUS + 2);
    const size = 9 + width;
    ctx.fillStyle = colour;
    ctx.beginPath();
    ctx.moveTo(tipX, tipY);
    ctx.lineTo(tipX - ux * size - uy * size * 0.5, tipY - uy * size + ux * size * 0.5);
    ctx.lineTo(tipX - ux * size + uy * size * 0.5, tipY - uy * size - ux * size * 0.5);
    ctx.closePath();
    ctx.fill();
  }
}
