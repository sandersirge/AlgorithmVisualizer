// The data structures tab's drawing, as the desktop app's (src/gui/structures_mode_draw.cpp): trees
// laid out by depth and in-order position, arrays as rows of cells, hash buckets as rows of chains.
// Nodes glide to their new places when a step moves them (rotations, rehashing, path compression).
import { Event, EventType } from '../core/event';
import {
  EMPTY_CELL,
  RED,
  StructMarkKind,
  StructureState,
  TOMBSTONE,
  TreeSpot,
  binaryTreeLayout,
  cellMarkOf,
  forestLayout,
  heapLayout,
  markOf,
} from '../core/structure-state';
import { StructureKind } from '../core/structures';
import {
  THEME,
  easeOut,
  fillPattern,
  fillPatternCircle,
  font,
  mixColour,
  textOn,
  textScale,
  withAlpha,
} from '../shared/theme';

const MARGIN = 24;
/** How far the halo around the node being worked on reaches out of the node */
const HALO = 8;

export interface StructureFrame {
  state: StructureState;
  /** The state on the other side of the step being animated, null at rest */
  before: StructureState | null;
  /** 0..1 through that animation */
  t: number;
  current: Event | null;
  kind: StructureKind;
}

interface Placed {
  x: number;
  y: number;
  r: number;
}
interface Blend extends Placed {
  alpha: number;
}
interface Area {
  x: number;
  y: number;
  w: number;
  h: number;
}

function markColour(mark: StructMarkKind): string | null {
  switch (mark) {
    case StructMarkKind.Path:
      return THEME.compare;
    case StructMarkKind.Found:
      return THEME.sorted;
    case StructMarkKind.Focus:
      return THEME.frontier;
    case StructMarkKind.Pivot:
      return THEME.pivot;
    default:
      return null;
  }
}

/** The node (b < 0) an event works on, -1 = none */
function targetNode(e: Event | null): number {
  if (!e) return -1;
  switch (e.type) {
    case EventType.StructCompare:
    case EventType.StructMark:
      return e.b < 0 ? e.a : -1;
    case EventType.StructNew:
    case EventType.StructInfo:
    case EventType.StructKey:
    case EventType.StructLink:
      return e.a;
    default:
      return -1;
  }
}

/** The cell of `array` an event works on, -1 = none */
function targetCell(e: Event | null, array: number): number {
  if (!e || e.b !== array) return -1;
  const cellEvent =
    e.type === EventType.StructCell ||
    e.type === EventType.StructCompare ||
    e.type === EventType.StructMark;
  return cellEvent ? e.a : -1;
}

const cell = (s: StructureState, array: number, index: number): number =>
  s.arrays[array][index] ?? EMPTY_CELL;

function treePositions(s: StructureState, kind: StructureKind, area: Area): Map<number, Placed> {
  const spots: TreeSpot[] =
    kind === StructureKind.Heap
      ? heapLayout(s)
      : kind === StructureKind.UnionFind
        ? forestLayout(s)
        : binaryTreeLayout(s);
  const placed = new Map<number, Placed>();
  if (spots.length === 0) return placed;
  let width = 1;
  let depth = 1;
  for (const spot of spots) {
    width = Math.max(width, spot.x + 1);
    depth = Math.max(depth, spot.depth + 1);
  }
  const slot = area.w / width;
  const level = Math.min(area.h / depth, 78);
  const r = Math.min(19, Math.max(8, Math.min(slot, level) * 0.42));
  for (const spot of spots) {
    placed.set(spot.id, {
      x: area.x + (spot.x + 0.5) * slot,
      y: area.y + (spot.depth + 0.5) * level,
      r,
    });
  }
  return placed;
}

interface ChainLayout {
  placed: Map<number, Placed>;
  rowHeight: number;
  boxWidth: number;
}

function chainPositions(s: StructureState, area: Area): ChainLayout {
  const m = Math.max(1, s.arrays[0].length);
  const rowHeight = Math.min(area.h / m, 46);
  const boxWidth = 58;
  const r = Math.min(17, Math.max(7, rowHeight * 0.4));
  const spacing = Math.max(r * 3.2, 30);
  const placed = new Map<number, Placed>();
  for (let b = 0; b < s.arrays[0].length; b++) {
    const y = area.y + (b + 0.5) * rowHeight;
    let k = 0;
    const seen = new Set<number>();
    for (let x = cell(s, 0, b); x >= 0 && !seen.has(x); x = s.nodes[x].link[0]) {
      seen.add(x);
      placed.set(x, { x: area.x + boxWidth + spacing * (k + 0.75), y, r });
      k++;
    }
  }
  // Nodes taken out of the table during a rehash wait in a column at the right
  let waiting = 0;
  for (let id = 0; id < s.nodes.length; id++) {
    if (s.nodes[id].alive && !placed.has(id)) {
      placed.set(id, { x: area.x + area.w - r * 1.5, y: area.y + r * 1.5 + waiting * r * 2.6, r });
      waiting++;
    }
  }
  return { placed, rowHeight, boxWidth };
}

/** Positions for an animated step: before and after, gliding; items only on one side fade */
function blend(
  now: Map<number, Placed>,
  before: Map<number, Placed> | null,
  t: number,
): Map<number, Blend> {
  const result = new Map<number, Blend>();
  for (const [id, p] of now) {
    const b = before?.get(id);
    if (b) {
      result.set(id, {
        x: b.x + (p.x - b.x) * t,
        y: b.y + (p.y - b.y) * t,
        r: b.r + (p.r - b.r) * t,
        alpha: 1,
      });
    } else {
      result.set(id, { ...p, r: p.r * (before ? easeOut(t) : 1), alpha: before ? t : 1 });
    }
  }
  if (before) {
    for (const [id, b] of before) {
      if (!now.has(id)) result.set(id, { ...b, alpha: 1 - t });
    }
  }
  return result;
}

/**
 * A node: its fill, with patterns on the pattern of `mark` inside (the ring's mark, or what the fill
 * shows: found, written, a red node), and a ring
 */
function disc(
  ctx: CanvasRenderingContext2D,
  p: Placed,
  fill: string,
  ring: string | null,
  ringWidth: number,
  alpha: number,
  mark: string | null = null,
): void {
  ctx.globalAlpha = alpha;
  ctx.beginPath();
  ctx.arc(p.x, p.y, Math.max(0, p.r), 0, Math.PI * 2);
  ctx.fillStyle = fill;
  ctx.fill();
  if (mark) fillPatternCircle(ctx, p.x, p.y, p.r, mark, fill);
  if (ring && ringWidth > 0) {
    ctx.lineWidth = ringWidth;
    ctx.strokeStyle = ring;
    ctx.beginPath();
    ctx.arc(p.x, p.y, p.r + ringWidth / 2, 0, Math.PI * 2);
    ctx.stroke();
  }
  ctx.globalAlpha = 1;
}

function label(
  ctx: CanvasRenderingContext2D,
  x: number,
  y: number,
  text: string,
  colour: string,
  size: number,
  bold = false,
): void {
  ctx.font = font(size, bold ? 'bold' : '');
  ctx.textAlign = 'center';
  ctx.textBaseline = 'middle';
  ctx.fillStyle = colour;
  ctx.fillText(text, x, y + 0.5);
}

export class StructuresRenderer {
  draw(ctx: CanvasRenderingContext2D, w: number, h: number, f: StructureFrame): void {
    // Transparent: the stage's background (with its vignette) shows through, as in the other tabs
    ctx.clearRect(0, 0, w, h);
    const area: Area = { x: MARGIN, y: 12, w: w - 2 * MARGIN, h: h - MARGIN - 12 };
    if (area.w <= 0 || area.h <= 0) return;
    switch (f.kind) {
      case StructureKind.Heap: {
        const split = area.h * 0.66;
        this.tree(ctx, { ...area, h: split - 10 }, f);
        this.cells(ctx, { ...area, y: area.y + split, h: area.h - split }, 0, 'a', f);
        break;
      }
      case StructureKind.UnionFind: {
        const split = area.h * 0.58;
        const rest = area.h - split;
        this.tree(ctx, { ...area, h: split - 10 }, f);
        this.cells(ctx, { ...area, y: area.y + split, h: rest / 2 }, 0, 'parent', f);
        this.cells(ctx, { ...area, y: area.y + split + rest / 2, h: rest / 2 }, 1, 'rank', f);
        break;
      }
      case StructureKind.HashChaining:
        this.chains(ctx, area, f);
        break;
      case StructureKind.HashProbing:
        this.slots(ctx, area, f);
        break;
      default:
        this.tree(ctx, area, f);
    }
  }

  private tree(ctx: CanvasRenderingContext2D, area: Area, f: StructureFrame): void {
    const s = f.state;
    const before = f.before;
    const current = f.current;
    const heap = f.kind === StructureKind.Heap;
    const sets = f.kind === StructureKind.UnionFind;
    const now = treePositions(s, f.kind, area);
    const items = blend(now, before ? treePositions(before, f.kind, area) : null, f.t);
    if (items.size === 0) {
      label(
        ctx,
        area.x + area.w / 2,
        area.y + area.h / 2,
        sets ? 'No sets yet' : 'Empty',
        THEME.muted,
        15,
      );
      return;
    }
    // The parent of an item in a state (-1 = none)
    const parentIn = (state: StructureState, id: number): number => {
      if (heap) return id === 0 ? -1 : Math.floor((id - 1) / 2);
      if (sets) {
        const p = cell(state, 0, id);
        return p === id ? -1 : p;
      }
      // Follow the child links (the parent link may lag behind in the middle of a rotation)
      for (let p = 0; p < state.nodes.length; p++) {
        const node = state.nodes[p];
        if (node.alive && (node.link[0] === id || node.link[1] === id)) return p;
      }
      return -1;
    };
    ctx.lineWidth = 2.5;
    ctx.strokeStyle = THEME.edge;
    for (const [id, item] of items) {
      const state = now.has(id) ? s : before!;
      const p = parentIn(state, id);
      const parent = items.get(p);
      if (p < 0 || !parent) continue;
      ctx.globalAlpha = Math.min(item.alpha, parent.alpha);
      ctx.beginPath();
      ctx.moveTo(parent.x, parent.y);
      ctx.lineTo(item.x, item.y);
      ctx.stroke();
    }
    ctx.globalAlpha = 1;

    // A heap step that copies a key from another cell: the key travels from there
    let travelling = -1;
    let from: Placed | undefined;
    if (heap && before && current?.type === EventType.StructCell && current.c >= 0) {
      from = items.get(current.c);
      if (from && items.has(current.a)) travelling = current.a;
    }
    for (const [id, item] of items) {
      const inNow = now.has(id);
      const state = inNow ? s : before!;
      let fill = THEME.node;
      let fillMark: string | null = null;
      let mark = StructMarkKind.None;
      let key = 0;
      if (heap || sets) {
        mark = cellMarkOf(state, 0, id);
        key = heap ? cell(state, 0, id) : id;
      } else {
        const node = state.nodes[id];
        mark = markOf(state, id);
        key = node.key;
        if (f.kind === StructureKind.RedBlack) {
          fill = node.colour === RED ? THEME.redNode : THEME.blackNode;
          if (node.colour === RED) fillMark = THEME.redNode;
        }
      }
      if (mark === StructMarkKind.Found && f.kind !== StructureKind.RedBlack) {
        fill = mixColour(fill, THEME.sorted, 0.75);
        fillMark = THEME.sorted;
      }
      const isCurrent =
        inNow && (heap || sets ? targetCell(current, 0) === id : targetNode(current) === id);
      let ring = markColour(mark);
      let ringWidth = mark === StructMarkKind.None ? 0 : 3;
      if (isCurrent && current!.type === EventType.StructCell) {
        fill = mixColour(fill, THEME.write, 0.6);
        fillMark = THEME.write;
      }
      const patternMark = ring ?? fillMark;
      if (isCurrent && !ring) {
        ring = THEME.current;
        ringWidth = 2.5;
      }
      disc(ctx, item, fill, ring, ringWidth, item.alpha, patternMark);
      if (isCurrent) {
        ctx.strokeStyle = withAlpha(THEME.current, 0.45);
        ctx.lineWidth = 2;
        ctx.beginPath();
        ctx.arc(item.x, item.y, item.r + HALO - 1, 0, Math.PI * 2);
        ctx.stroke();
      }
      const at =
        id === travelling && from
          ? { x: from.x + (item.x - from.x) * f.t, y: from.y + (item.y - from.y) * f.t }
          : item;
      ctx.globalAlpha = item.alpha;
      label(ctx, at.x, at.y, String(key), textOn(fill), item.r < 13 ? 11 : 14, true);
      // Under the node: the AVL height and balance, the heap index; above a root: its rank
      let below = '';
      let unbalanced = false;
      if (f.kind === StructureKind.Avl) {
        const node = state.nodes[id];
        const height = (child: number): number => (child < 0 ? 0 : state.nodes[child].height);
        const balance = height(node.link[0]) - height(node.link[1]);
        unbalanced = Math.abs(balance) > 1;
        below = `h${node.height} ${balance > 0 ? '+' : ''}${balance}`;
      } else if (heap) {
        below = `[${id}]`;
      } else if (sets && cell(state, 0, id) === id && cell(state, 1, id) > 0) {
        below = `rank ${cell(state, 1, id)}`;
      }
      if (below) {
        // Above a root there are no edges and no neighbours. Clear of the halo around the node
        // being worked on (always, so labels do not jump).
        const size = 10 * textScale();
        const clear = item.r + HALO + 1 + size / 2;
        label(
          ctx,
          item.x,
          item.y + (sets ? -clear : clear),
          below,
          unbalanced ? THEME.swap : THEME.muted,
          10,
        );
      }
      ctx.globalAlpha = 1;
    }
  }

  private cells(
    ctx: CanvasRenderingContext2D,
    area: Area,
    array: number,
    title: string,
    f: StructureFrame,
  ): void {
    const s = f.state;
    const current = f.current;
    const n = s.arrays[array].length;
    const titleWidth = 54;
    label(ctx, area.x + titleWidth / 2, area.y + 20, title, THEME.muted, 12);
    if (n === 0) return;
    const width = area.w - titleWidth;
    const size = Math.min(46, Math.max(22, width / n));
    const perRow = Math.max(1, Math.floor(width / size));
    const centres: { x: number; y: number }[] = [];
    const cellFills: string[] = [];
    for (let i = 0; i < n; i++) {
      const x = area.x + titleWidth + (i % perRow) * size;
      const y = area.y + Math.floor(i / perRow) * (size + 16);
      centres.push({ x: x + size / 2, y: y + size / 2 });
      const mark = cellMarkOf(s, array, i);
      let fill = THEME.cellOpen;
      let fillMark = markColour(mark);
      if (mark === StructMarkKind.Found) fill = mixColour(fill, THEME.sorted, 0.7);
      const isCurrent = targetCell(current, array) === i;
      if (isCurrent && current!.type === EventType.StructCell) {
        fill = mixColour(fill, THEME.write, 0.7);
        fillMark ??= THEME.write;
      }
      ctx.fillStyle = fill;
      ctx.fillRect(x + 1, y + 1, size - 2, size - 2);
      if (fillMark) fillPattern(ctx, x + 1, y + 1, size - 2, size - 2, fillMark, fill);
      cellFills[i] = fill;
      const frame = markColour(mark) ?? (isCurrent ? THEME.current : null);
      if (frame) {
        ctx.strokeStyle = frame;
        ctx.lineWidth = 2.5;
        ctx.strokeRect(x + 2.25, y + 2.25, size - 4.5, size - 4.5);
      }
    }
    let travelling = -1;
    if (
      f.before &&
      current?.type === EventType.StructCell &&
      current.b === array &&
      current.c >= 0 &&
      current.c < n &&
      current.a < n
    ) {
      travelling = current.a;
    }
    for (let i = 0; i < n; i++) {
      const v = cell(s, array, i);
      const c = centres[i];
      let at = c;
      if (i === travelling) {
        const from = centres[current!.c];
        at = { x: from.x + (c.x - from.x) * f.t, y: from.y + (c.y - from.y) * f.t };
      }
      const text = v === EMPTY_CELL ? '' : v === TOMBSTONE ? '×' : String(v);
      label(ctx, at.x, at.y, text, textOn(cellFills[i]), size < 30 ? 11 : 14);
      label(ctx, c.x, c.y + size / 2 + 7, String(i), THEME.muted, 9);
    }
  }

  private chains(ctx: CanvasRenderingContext2D, area: Area, f: StructureFrame): void {
    const s = f.state;
    const before = f.before;
    const current = f.current;
    const layout = chainPositions(s, area);
    const { rowHeight, boxWidth } = layout;
    const items = blend(layout.placed, before ? chainPositions(before, area).placed : null, f.t);
    // Bucket boxes and the link to each chain's first node
    for (let b = 0; b < s.arrays[0].length; b++) {
      const box = { x: area.x, y: area.y + b * rowHeight + 2, w: boxWidth - 8, h: rowHeight - 4 };
      let fill = THEME.cellOpen;
      const written = targetCell(current, 0) === b && current!.type === EventType.StructCell;
      if (written) fill = mixColour(fill, THEME.write, 0.6);
      ctx.fillStyle = fill;
      ctx.fillRect(box.x, box.y, box.w, box.h);
      const frame = markColour(cellMarkOf(s, 0, b));
      const fillMark = frame ?? (written ? THEME.write : null);
      if (fillMark) fillPattern(ctx, box.x, box.y, box.w, box.h, fillMark, fill);
      if (frame) {
        ctx.strokeStyle = frame;
        ctx.lineWidth = 2.5;
        ctx.strokeRect(box.x + 1.25, box.y + 1.25, box.w - 2.5, box.h - 2.5);
      }
      const head = items.get(cell(s, 0, b));
      if (head) {
        ctx.strokeStyle = THEME.edge;
        ctx.lineWidth = 2;
        ctx.beginPath();
        ctx.moveTo(box.x + box.w, box.y + box.h / 2);
        ctx.lineTo(head.x - head.r, head.y);
        ctx.stroke();
      }
      label(
        ctx,
        box.x + box.w / 2,
        area.y + (b + 0.5) * rowHeight,
        String(b),
        THEME.muted,
        Math.min(12, Math.max(8, rowHeight * 0.4)),
      );
    }
    // next links, with arrow heads
    for (const [id, item] of items) {
      const state = layout.placed.has(id) ? s : before!;
      const next = state.nodes[id].link[0];
      const to = items.get(next);
      if (next < 0 || !to || !state.nodes[next].alive) continue;
      const dx = to.x - item.x;
      const dy = to.y - item.y;
      const length = Math.hypot(dx, dy);
      if (length <= item.r + to.r) continue;
      const ux = dx / length;
      const uy = dy / length;
      const tipX = to.x - ux * to.r;
      const tipY = to.y - uy * to.r;
      ctx.globalAlpha = Math.min(item.alpha, to.alpha);
      ctx.strokeStyle = THEME.edge;
      ctx.fillStyle = THEME.edge;
      ctx.lineWidth = 2;
      ctx.beginPath();
      ctx.moveTo(item.x + ux * item.r, item.y + uy * item.r);
      ctx.lineTo(tipX, tipY);
      ctx.stroke();
      ctx.beginPath();
      ctx.moveTo(tipX, tipY);
      ctx.lineTo(tipX - ux * 7 - uy * 4, tipY - uy * 7 + ux * 4);
      ctx.lineTo(tipX - ux * 7 + uy * 4, tipY - uy * 7 - ux * 4);
      ctx.fill();
    }
    ctx.globalAlpha = 1;
    for (const [id, item] of items) {
      const state = layout.placed.has(id) ? s : before!;
      const mark = markOf(state, id);
      const found = mark === StructMarkKind.Found;
      const fill = found ? mixColour(THEME.node, THEME.sorted, 0.75) : THEME.node;
      const isCurrent = targetNode(current) === id;
      let ring = markColour(mark);
      const patternMark = ring ?? (found ? THEME.sorted : null);
      let ringWidth = mark === StructMarkKind.None ? 0 : 3;
      if (isCurrent && !ring) {
        ring = THEME.current;
        ringWidth = 2.5;
      }
      disc(ctx, item, fill, ring, ringWidth, item.alpha, patternMark);
      ctx.globalAlpha = item.alpha;
      const key = String(state.nodes[id].key);
      label(ctx, item.x, item.y, key, textOn(fill), item.r < 12 ? 10 : 13, true);
      ctx.globalAlpha = 1;
    }
  }

  private slots(ctx: CanvasRenderingContext2D, area: Area, f: StructureFrame): void {
    const s = f.state;
    const current = f.current;
    const m = s.arrays[0].length;
    if (m === 0) return;
    const size = Math.min(56, Math.max(40, area.w / m));
    const perRow = Math.max(1, Math.floor(area.w / size));
    const rows = Math.ceil(m / perRow);
    const rowHeight = size + 22;
    const top = area.y + Math.max(0, (area.h - rows * rowHeight) / 3);
    for (let i = 0; i < m; i++) {
      const x = area.x + (i % perRow) * size;
      const y = top + Math.floor(i / perRow) * rowHeight;
      const v = cell(s, 0, i);
      const mark = cellMarkOf(s, 0, i);
      let fill =
        v === TOMBSTONE ? THEME.barDimmed : v === EMPTY_CELL ? THEME.emptySlot : THEME.cellOpen;
      let fillMark = markColour(mark);
      if (mark === StructMarkKind.Found) fill = mixColour(fill, THEME.sorted, 0.7);
      const isCurrent = targetCell(current, 0) === i;
      if (isCurrent && current!.type === EventType.StructCell) {
        fill = mixColour(fill, THEME.write, 0.7);
        fillMark ??= THEME.write;
      }
      ctx.fillStyle = fill;
      ctx.fillRect(x + 1, y + 1, size - 2, size - 2);
      if (fillMark) fillPattern(ctx, x + 1, y + 1, size - 2, size - 2, fillMark, fill);
      const frame = markColour(mark) ?? (isCurrent ? THEME.current : null);
      if (frame) {
        ctx.strokeStyle = frame;
        ctx.lineWidth = 3;
        ctx.strokeRect(x + 2.5, y + 2.5, size - 5, size - 5);
      }
      const text = v === EMPTY_CELL ? '' : v === TOMBSTONE ? '×' : String(v);
      label(ctx, x + size / 2, y + size / 2, text, textOn(fill), 15);
      label(ctx, x + size / 2, y + size + 8, String(i), THEME.muted, 9);
    }
  }
}
