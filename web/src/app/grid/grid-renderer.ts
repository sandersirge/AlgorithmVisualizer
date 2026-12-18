import { Event, EventType } from '../core/event';
import { EdgeMark, GraphState, INF_DISTANCE, NodeMark } from '../core/graph-state';
import { Grid } from '../core/grid';
import { GridGraph } from '../core/grid-graph';
import {
  GROUP_COLOURS,
  THEME,
  fillPattern,
  font,
  setStroke,
  textOn,
  withAlpha,
} from '../shared/theme';

type Rgb = [number, number, number];

const hex = (colour: string): Rgb => {
  const p = parseInt(colour.slice(1), 16);
  return [(p >> 16) & 255, (p >> 8) & 255, p & 255];
};
const mix = (a: Rgb, b: Rgb, t: number): Rgb => [
  a[0] + (b[0] - a[0]) * t,
  a[1] + (b[1] - a[1]) * t,
  a[2] + (b[2] - a[2]) * t,
];
const css = (c: Rgb, alpha = 1): string =>
  alpha >= 1
    ? `rgb(${Math.round(c[0])}, ${Math.round(c[1])}, ${Math.round(c[2])})`
    : `rgba(${Math.round(c[0])}, ${Math.round(c[1])}, ${Math.round(c[2])}, ${alpha})`;

// Colours of the active theme (read on every frame: the theme can change)
const markColour = (mark: NodeMark): [string, number] | null => {
  switch (mark) {
    case NodeMark.Frontier:
      return [THEME.frontier, 0.8];
    case NodeMark.Visited:
      return [THEME.visited, 0.7];
    case NodeMark.Path:
      return [THEME.path, 0.6];
    case NodeMark.FrontierB:
      return [THEME.frontierB, 0.8];
    case NodeMark.VisitedB:
      return [THEME.visitedB, 0.7];
    case NodeMark.Scanned:
      return [THEME.scanned, 0.65];
    default:
      return null;
  }
};

// Maze builds (GridScene.building): the generator's marks, also on walls, and its sets as colours
const buildMark = (mark: NodeMark): string | null =>
  mark === NodeMark.Frontier
    ? THEME.frontier
    : mark === NodeMark.Visited
      ? THEME.visited
      : mark === NodeMark.Scanned
        ? THEME.scanned
        : null;
/**
 * Sets are numbered 0, 1, 2 (Eller) or by a room's cell (Kruskal); mixing the number spreads
 * neighbouring sets over the colours (as in the desktop app)
 */
const setRgb = (set: number): Rgb =>
  hex(GROUP_COLOURS[(Math.imul(set, 0x9e3779b1) >>> 16) % GROUP_COLOURS.length]);
export const setColour = (set: number): string => css(setRgb(set));

/** How long a cell takes to change colour, ms */
const CELL_FADE = 260;
/** Changes of more cells than this in one frame (a seek) land at once */
const MAX_ANIMATED = 600;

export interface GridLayout {
  originX: number;
  originY: number;
  cell: number;
}

export function gridLayout(w: number, h: number, grid: Grid): GridLayout {
  const pad = 14;
  const cell = Math.max(2, Math.min((w - 2 * pad) / grid.width, (h - 2 * pad) / grid.height));
  return {
    cell,
    originX: (w - cell * grid.width) / 2,
    originY: (h - cell * grid.height) / 2,
  };
}

/** The cell under a point of the canvas (CSS pixels), or -1 */
export function cellAt(layout: GridLayout, grid: Grid, x: number, y: number): number {
  const cx = Math.floor((x - layout.originX) / layout.cell);
  const cy = Math.floor((y - layout.originY) / layout.cell);
  return grid.inside(cx, cy) ? grid.index(cx, cy) : -1;
}

export interface GridScene {
  /** The edited grid (walls, weights, start and goal as shown) */
  grid: Grid;
  state: GraphState;
  /** The event of the current step (the one just applied) */
  current: Event | null;
  path: number[];
  atEnd: boolean;
  runId: number;
  showNumbers: boolean;
  showTree: boolean;
  /** Formats a distance for the cell labels */
  format: (distance: number) => string;
  hoverCell: number;
  /** Cells on the call stack (IDA*), outermost first */
  callCells: number[];
  hoveredCall: number;
  /** Draw over what is there (race lanes draw their own background) */
  keepBackground?: boolean;
  /**
   * A dynamic run (LPA*, D* Lite): frame the inconsistent cells (g != rhs), and draw the path from
   * the Path cells' parents, since repairs change it
   */
  dynamic?: boolean;
  /** D* Lite: the agent (node group 1) and the cells it walked (group 0) */
  agent?: boolean;
  /** A maze being built: marks show on walls too, node groups are sets drawn as colours */
  building?: boolean;
  /**
   * Spanning trees and components on the grid's cell graph: its marked edges are drawn between the
   * cell centres, node groups (components) tint the cells, and there are no parent lines
   */
  cellGraph?: GridGraph | null;
}

/** Draws a grid and the search on it; keeps per-cell animation state between frames */
export class GridRenderer {
  private shownMarks = new Uint8Array(0);
  private fromColour: Rgb[] = [];
  private changedAt = new Float64Array(0);
  private ripples: { cell: number; at: number; colour: string }[] = [];
  private runId = -1;

  draw(ctx: CanvasRenderingContext2D, w: number, h: number, s: GridScene): void {
    const now = performance.now();
    const grid = s.grid;
    const n = grid.nodeCount();
    const L = gridLayout(w, h, grid);
    const gap = L.cell >= 7 ? 1 : 0;
    if (!s.keepBackground) ctx.clearRect(0, 0, w, h);

    // Track mark changes to animate them
    const marks = s.state.marks.length === n ? s.state.marks : new Uint8Array(n);
    const restart = s.runId !== this.runId || this.shownMarks.length !== n;
    if (restart) {
      this.runId = s.runId;
      this.shownMarks = new Uint8Array(marks);
      this.fromColour = new Array(n);
      this.changedAt = new Float64Array(n).fill(-1e9);
      this.ripples = [];
    } else {
      let changed = 0;
      for (let c = 0; c < n; c++) if (marks[c] !== this.shownMarks[c]) changed++;
      const animate = changed <= MAX_ANIMATED;
      for (let c = 0; c < n; c++) {
        if (marks[c] === this.shownMarks[c]) continue;
        if (animate) {
          this.fromColour[c] = this.colourOf(grid, c, this.shownMarks[c], s);
          this.changedAt[c] = now;
          if (marks[c] === NodeMark.Visited || marks[c] === NodeMark.VisitedB) {
            this.ripples.push({
              cell: c,
              at: now,
              colour: marks[c] === NodeMark.Visited ? THEME.visited : THEME.visitedB,
            });
          }
        } else {
          this.changedAt[c] = -1e9;
        }
        this.shownMarks[c] = marks[c];
      }
    }

    // Cells
    for (let c = 0; c < n; c++) {
      const x = L.originX + grid.xOf(c) * L.cell;
      const y = L.originY + grid.yOf(c) * L.cell;
      const target = this.colourOf(grid, c, marks[c], s);
      const t = (now - this.changedAt[c]) / CELL_FADE;
      let colour = target;
      let inset = 0;
      if (t < 1 && this.fromColour[c]) {
        const e = 1 - (1 - t) ** 3;
        colour = mix(this.fromColour[c], target, e);
        // A small pop: the cell shrinks and springs back
        if (marks[c] !== NodeMark.Unseen)
          inset = L.cell * 0.22 * (1 - e) * Math.sin(Math.PI * Math.min(1, t * 1.2));
      }
      ctx.fillStyle = css(colour);
      const size = L.cell - gap - 2 * inset;
      if (L.cell >= 10) {
        ctx.beginPath();
        ctx.roundRect(x + inset, y + inset, size, size, Math.min(4, L.cell * 0.18));
        ctx.fill();
      } else {
        ctx.fillRect(x + inset, y + inset, size, size);
      }
      // With patterns on, the mark's pattern once the cell has settled
      const mark = s.building ? buildMark(marks[c]) : markColour(marks[c])?.[0];
      if (mark && t >= 1 && (s.building || !grid.isWall(c)))
        fillPattern(ctx, x, y, size, size, mark, css(colour));
    }

    // Ripples around freshly expanded cells
    this.ripples = this.ripples.filter((r) => now - r.at < 520);
    ctx.lineWidth = Math.max(1, L.cell * 0.08);
    for (const r of this.ripples) {
      const t = (now - r.at) / 520;
      const cx = L.originX + (grid.xOf(r.cell) + 0.5) * L.cell;
      const cy = L.originY + (grid.yOf(r.cell) + 0.5) * L.cell;
      ctx.strokeStyle = withAlphaHex(r.colour, 0.55 * (1 - t));
      ctx.beginPath();
      ctx.arc(cx, cy, L.cell * (0.4 + 1.1 * t), 0, Math.PI * 2);
      ctx.stroke();
    }

    const centre = (c: number): [number, number] => [
      L.originX + (grid.xOf(c) + 0.5) * L.cell - gap / 2,
      L.originY + (grid.yOf(c) + 0.5) * L.cell - gap / 2,
    ];

    // Search tree: a line from each reached cell towards its parent (part of the way for neighbours,
    // the whole way for jump points and Theta*'s parents far apart)
    if (s.showTree && L.cell >= 9 && s.state.parent.length === n && !s.cellGraph) {
      ctx.strokeStyle = withAlpha(THEME.ink, 0.28);
      ctx.lineWidth = Math.max(1, L.cell * 0.07);
      ctx.beginPath();
      for (let c = 0; c < n; c++) {
        const p = s.state.parent[c];
        if (p < 0 || marks[c] === NodeMark.Unseen) continue;
        const [x0, y0] = centre(c);
        const [x1, y1] = centre(p);
        const neighbour =
          Math.abs(grid.xOf(c) - grid.xOf(p)) <= 1 && Math.abs(grid.yOf(c) - grid.yOf(p)) <= 1;
        const part = neighbour ? 0.45 : 1;
        ctx.moveTo(x0, y0);
        ctx.lineTo(x0 + (x1 - x0) * part, y0 + (y1 - y0) * part);
      }
      ctx.stroke();
    }

    // The cell graph's marked edges between cell centres: tree edges bold, candidates thin, dropped
    // faint
    const cellGraph = s.cellGraph;
    if (cellGraph && s.state.edgeMarks.length === cellGraph.edgeCount()) {
      ctx.save();
      ctx.lineCap = 'round';
      const styles: [EdgeMark, string, number][] = [
        [EdgeMark.Rejected, THEME.rejected, 0.08],
        [EdgeMark.Candidate, THEME.frontier, 0.08],
        [EdgeMark.Tree, THEME.path, 0.2],
      ];
      for (const [mark, colour, width] of styles) {
        ctx.strokeStyle = colour;
        ctx.lineWidth = Math.max(1, L.cell * width);
        setStroke(ctx, colour, ctx.lineWidth);
        ctx.beginPath();
        for (let e = 0; e < cellGraph.edgeCount(); e++) {
          if (s.state.edgeMarks[e] !== mark) continue;
          const edge = cellGraph.edge(e);
          ctx.moveTo(...centre(edge.a));
          ctx.lineTo(...centre(edge.b));
        }
        ctx.stroke();
      }
      ctx.restore();
    }

    // Distances in the cells
    if (s.showNumbers && L.cell >= 24 && s.state.distance.length === n) {
      ctx.font = font(Math.min(12, L.cell * 0.32));
      ctx.textAlign = 'center';
      ctx.textBaseline = 'middle';
      for (let c = 0; c < n; c++) {
        const d = s.state.distance[c];
        if (d >= INF_DISTANCE || marks[c] === NodeMark.Unseen) continue;
        const [x, y] = centre(c);
        ctx.fillStyle = textOn(css(this.colourOf(grid, c, marks[c], s)));
        ctx.fillText(s.format(d), x, y);
      }
      ctx.textBaseline = 'alphabetic';
    }

    // Call stack (IDA*): the cells of the open calls, linked
    if (s.callCells.length > 1) {
      ctx.strokeStyle = withAlphaHex(THEME.pivot, 0.85);
      ctx.lineWidth = Math.max(2, L.cell * 0.16);
      ctx.lineCap = 'round';
      ctx.lineJoin = 'round';
      ctx.beginPath();
      s.callCells.forEach((c, i) => {
        const [x, y] = centre(c);
        if (i === 0) ctx.moveTo(x, y);
        else ctx.lineTo(x, y);
      });
      ctx.stroke();
      if (s.hoveredCall >= 0 && s.hoveredCall < s.callCells.length) {
        const [x, y] = centre(s.callCells[s.hoveredCall]);
        ctx.strokeStyle = THEME.callHover;
        ctx.lineWidth = 3;
        ctx.strokeRect(x - L.cell / 2, y - L.cell / 2, L.cell, L.cell);
      }
    }

    // Dynamic runs: inconsistent cells (g != rhs, waiting in the queue) get a frame, green where a
    // cheaper way was found (g > rhs), red where the way got more expensive (g < rhs)
    if (s.dynamic && L.cell >= 4 && s.state.label.length === n) {
      ctx.lineWidth = Math.max(1, L.cell * 0.12);
      for (let c = 0; c < n; c++) {
        const g = s.state.distance[c];
        const rhs = s.state.label[c];
        if (g === rhs || marks[c] !== NodeMark.Frontier) continue;
        ctx.strokeStyle = g > rhs ? THEME.start : THEME.swap;
        const inset = ctx.lineWidth / 2;
        ctx.strokeRect(
          L.originX + grid.xOf(c) * L.cell + inset,
          L.originY + grid.yOf(c) * L.cell + inset,
          L.cell - gap - 2 * inset,
          L.cell - gap - 2 * inset,
        );
      }
    }

    // The path: a glowing line through the cells marked so far, with marching dashes at the end.
    // Dynamic runs: each path cell links to its parent (the cell before it, or for D* Lite the next
    // one towards the goal).
    const shownPath = s.path.filter((c) => marks[c] === NodeMark.Path);
    const links: [number, number][] = [];
    if (s.dynamic) {
      for (let c = 0; c < n; c++) {
        const p = s.state.parent[c];
        if (marks[c] === NodeMark.Path && p >= 0 && marks[p] === NodeMark.Path) links.push([p, c]);
      }
    } else {
      for (let i = 1; i < shownPath.length; i++) links.push([shownPath[i - 1], shownPath[i]]);
    }
    if (links.length > 0) {
      ctx.save();
      ctx.lineCap = 'round';
      ctx.lineJoin = 'round';
      ctx.shadowColor = THEME.path;
      ctx.shadowBlur = 12;
      ctx.strokeStyle = THEME.path;
      ctx.lineWidth = Math.max(2, L.cell * 0.22);
      ctx.beginPath();
      let end = -1;
      for (const [a, b] of links) {
        if (a !== end) ctx.moveTo(...centre(a));
        ctx.lineTo(...centre(b));
        end = b;
      }
      ctx.stroke();
      if (s.atEnd) {
        ctx.shadowBlur = 0;
        ctx.strokeStyle = withAlpha(THEME.ink, 0.75);
        ctx.lineWidth = Math.max(1, L.cell * 0.08);
        ctx.setLineDash([L.cell * 0.35, L.cell * 0.65]);
        ctx.lineDashOffset = -now / 40;
        ctx.stroke();
      }
      ctx.restore();
    }

    // D* Lite: the cells the agent walked (dots) and the agent
    if (s.agent && s.state.group.length === n) {
      for (let c = 0; c < n; c++) {
        const group = s.state.group[c];
        if (group !== 0 && group !== 1) continue;
        const [x, y] = centre(c);
        if (group === 0) {
          ctx.fillStyle = withAlphaHex(THEME.pivot, 0.85);
          ctx.beginPath();
          ctx.arc(x, y, Math.max(1.5, L.cell * 0.16), 0, Math.PI * 2);
          ctx.fill();
        } else {
          ctx.fillStyle = THEME.current;
          ctx.beginPath();
          ctx.arc(x, y, Math.max(3, L.cell * 0.42), 0, Math.PI * 2);
          ctx.fill();
          ctx.fillStyle = THEME.pivot;
          ctx.beginPath();
          ctx.arc(x, y, Math.max(2, L.cell * 0.34), 0, Math.PI * 2);
          ctx.fill();
        }
      }
    }

    // The current cell pulses
    const e = s.current;
    const marked =
      e?.type === EventType.Mark ||
      e?.type === EventType.Reach ||
      (s.building && e?.type !== EventType.Message);
    if (e && marked && e.a >= 0 && e.a < n) {
      const [x, y] = centre(e.a);
      const pulse = 0.5 + 0.5 * Math.sin(now / 130);
      ctx.strokeStyle = withAlpha(THEME.current, 0.55 + 0.45 * pulse);
      ctx.lineWidth = Math.max(1.5, L.cell * 0.1);
      const r = L.cell * (0.5 + 0.08 * pulse);
      ctx.strokeRect(x - r, y - r, 2 * r, 2 * r);
      // Where it was reached from
      if (e.type === EventType.Reach && e.b >= 0) {
        const [px, py] = centre(e.b);
        ctx.strokeStyle = withAlpha(THEME.current, 0.8);
        ctx.lineWidth = Math.max(1.5, L.cell * 0.12);
        ctx.beginPath();
        ctx.moveTo(px, py);
        ctx.lineTo(x, y);
        ctx.stroke();
      }
    }

    // Start and goal
    this.endpoint(ctx, L, grid, grid.start, THEME.start, now, 'S');
    this.endpoint(ctx, L, grid, grid.goal, THEME.goal, now, 'G');

    // The cell under the mouse
    if (s.hoverCell >= 0 && s.hoverCell < n) {
      const x = L.originX + grid.xOf(s.hoverCell) * L.cell;
      const y = L.originY + grid.yOf(s.hoverCell) * L.cell;
      ctx.strokeStyle = withAlpha(THEME.ink, 0.5);
      ctx.lineWidth = 1.5;
      ctx.strokeRect(x + 0.5, y + 0.5, L.cell - gap - 1, L.cell - gap - 1);
    }
  }

  private colourOf(grid: Grid, cell: number, mark: number, s: GridScene): Rgb {
    if (s.building) return this.buildColour(grid, cell, mark, s);
    if (grid.isWall(cell)) return hex(THEME.cellWall);
    const ground = mix(
      hex(THEME.cellOpen),
      hex(THEME.cellHeavy),
      (grid.weight(cell) - 1) / (Grid.MAX_WEIGHT - 1),
    );
    const m = markColour(mark as NodeMark);
    const colour = m ? mix(ground, hex(m[0]), m[1]) : ground;
    // Spanning trees and components: the component colours
    const group = s.cellGraph ? (s.state.group[cell] ?? -1) : -1;
    return group >= 0 ? mix(colour, hex(GROUP_COLOURS[group % GROUP_COLOURS.length]), 0.5) : colour;
  }

  /** Walls show the generator's marks too (Prim's frontier and Wilson's walk are still walls) */
  private buildColour(grid: Grid, cell: number, mark: number, s: GridScene): Rgb {
    const markRgb = hex(buildMark(mark as NodeMark) ?? THEME.muted);
    const wall = hex(THEME.cellWall);
    if (grid.isWall(cell)) return mark === NodeMark.Unseen ? wall : mix(wall, markRgb, 0.45);
    let colour = mix(
      hex(THEME.cellOpen),
      hex(THEME.cellHeavy),
      (grid.weight(cell) - 1) / (Grid.MAX_WEIGHT - 1),
    );
    if (mark !== NodeMark.Unseen)
      colour = mix(colour, markRgb, mark === NodeMark.Frontier ? 0.8 : 0.6);
    const set = s.state.group[cell] ?? -1;
    if (set >= 0) colour = mix(colour, setRgb(set), 0.7);
    return colour;
  }

  private endpoint(
    ctx: CanvasRenderingContext2D,
    L: GridLayout,
    grid: Grid,
    cell: number,
    colour: string,
    now: number,
    letter: string,
  ): void {
    const cx = L.originX + (grid.xOf(cell) + 0.5) * L.cell;
    const cy = L.originY + (grid.yOf(cell) + 0.5) * L.cell;
    const pulse = 0.5 + 0.5 * Math.sin(now / 420 + (letter === 'G' ? Math.PI : 0));
    ctx.fillStyle = withAlphaHex(colour, 0.25 * pulse);
    ctx.beginPath();
    ctx.arc(cx, cy, L.cell * (0.62 + 0.18 * pulse), 0, Math.PI * 2);
    ctx.fill();
    ctx.fillStyle = colour;
    ctx.beginPath();
    ctx.arc(cx, cy, Math.max(2.5, L.cell * 0.4), 0, Math.PI * 2);
    ctx.fill();
    if (L.cell >= 14) {
      ctx.fillStyle = textOn(colour);
      ctx.font = font(Math.round(L.cell * 0.45), 'bold');
      ctx.textAlign = 'center';
      ctx.textBaseline = 'middle';
      ctx.fillText(letter, cx, cy + 0.5);
      ctx.textBaseline = 'alphabetic';
    }
  }
}

function withAlphaHex(colour: string, alpha: number): string {
  return css(hex(colour), alpha);
}
