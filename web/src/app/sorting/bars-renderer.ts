import { Event, EventType, Operand } from '../core/event';
import { SortState } from '../core/sort-state';
import {
  THEME,
  easeInOut,
  easeOut,
  fillPattern,
  font,
  mixColour,
  readable,
  withAlpha,
} from '../shared/theme';

export interface BarsScene {
  state: SortState;
  /** The event to animate (the one just applied, or just undone when stepping back) */
  event: Event | null;
  forward: boolean;
  /** 0..1 through the step's animation; 1 = at rest */
  progress: number;
  usesAux: boolean;
  usesCounts: boolean;
  showNumbers: boolean;
  /** The call stack row under the mouse: highlight the range it works on */
  hoverRange: [number, number] | null;
  /** Seconds since the page loaded, for gentle idle effects */
  time: number;
  maxValue: number;
  /** Draw over what is there (race lanes draw their own background) */
  keepBackground?: boolean;
}

interface Layout {
  x0: number;
  width: number;
  slot: number;
  barWidth: number;
  mainTop: number;
  mainBottom: number;
  auxTop: number;
  auxBottom: number;
  countsTop: number;
  countsBottom: number;
}

const PAD = 18;

function layout(w: number, h: number, n: number, scene: BarsScene): Layout {
  const extra = (scene.usesAux ? 1 : 0) + (scene.usesCounts ? 1 : 0);
  const stripHeight = extra ? Math.min(140, h * 0.2) : 0;
  const labels = scene.showNumbers ? 18 : 4;
  const mainTop = PAD + 16;
  const mainBottom = h - PAD - labels - extra * (stripHeight + 22);
  const auxTop = mainBottom + labels + 22;
  const auxBottom = auxTop + stripHeight;
  const countsTop = (scene.usesAux ? auxBottom : mainBottom + labels) + 22;
  const countsBottom = countsTop + stripHeight;
  const width = w - 2 * PAD;
  const slot = width / Math.max(1, n);
  const barWidth = Math.max(1, slot * (n > 200 ? 1 : 0.82));
  return {
    x0: PAD,
    width,
    slot,
    barWidth,
    mainTop,
    mainBottom,
    auxTop,
    auxBottom,
    countsTop,
    countsBottom,
  };
}

/** Draws the sorting state, animating the current step */
export function drawBars(
  ctx: CanvasRenderingContext2D,
  w: number,
  h: number,
  scene: BarsScene,
): void {
  const { state } = scene;
  const n = state.values.length;
  if (!scene.keepBackground) ctx.clearRect(0, 0, w, h);
  if (n === 0) {
    ctx.fillStyle = THEME.muted;
    ctx.font = font(15);
    ctx.textAlign = 'center';
    ctx.fillText('No values: type some numbers or pick a size', w / 2, h / 2);
    return;
  }
  const L = layout(w, h, n, scene);
  const maxValue = Math.max(1, scene.maxValue);
  const heightOf = (v: number, top: number, bottom: number): number =>
    Math.max(2, ((bottom - top) * Math.max(0, v)) / maxValue);
  const xOf = (i: number): number => L.x0 + i * L.slot + (L.slot - L.barWidth) / 2;

  const e = scene.event;
  const t = scene.progress;
  const animating = e !== null && t < 1;
  const ease = easeInOut(t);

  // Range: slides from the previous range to the new one
  let rangeLo = state.rangeLo;
  let rangeHi = state.rangeHi;
  if (animating && e.type === EventType.Range && scene.forward && e.old >= 0 && e.a >= 0) {
    rangeLo = e.old + (e.a - e.old) * ease;
    rangeHi = e.old2 + (e.b - e.old2) * ease;
  }
  const inRange = (i: number): boolean =>
    rangeLo < 0 || (i >= Math.floor(rangeLo) && i <= Math.ceil(rangeHi));

  // Call stack hover band
  if (scene.hoverRange) {
    const [lo, hi] = scene.hoverRange;
    ctx.fillStyle = withAlpha(THEME.callHover, 0.12);
    ctx.fillRect(
      L.x0 + lo * L.slot,
      L.mainTop - 10,
      (hi - lo + 1) * L.slot,
      L.mainBottom - L.mainTop + 10,
    );
  }

  // Which bars the current step involves
  const highlight = new Map<number, string>();
  let compareAux: number[] = [];
  if (e) {
    switch (e.type) {
      case EventType.Compare:
        if (!(e.flags & Operand.AUX_A)) highlight.set(e.a, THEME.compare);
        else compareAux.push(e.a);
        if (!(e.flags & Operand.CONST_B)) {
          if (!(e.flags & Operand.AUX_B)) highlight.set(e.b, THEME.compare);
          else compareAux.push(e.b);
        }
        break;
      case EventType.Swap:
        highlight.set(e.a, THEME.swap);
        highlight.set(e.b, THEME.swap);
        break;
      case EventType.Set:
        highlight.set(e.a, THEME.write);
        break;
      default:
        break;
    }
  }

  // Bars that move this step are drawn on top, in flight
  const flying = new Set<number>();
  if (animating && e.type === EventType.Swap) {
    flying.add(e.a);
    flying.add(e.b);
  }
  if (animating && e.type === EventType.Set && e.b >= 0 && scene.forward && scene.usesAux)
    flying.add(e.a);

  for (let i = 0; i < n; i++) {
    if (flying.has(i)) continue;
    let value = state.values[i];
    // A plain write grows or shrinks the bar to its new height
    if (animating && e.type === EventType.Set && e.a === i) {
      const from = scene.forward ? e.old : e.value;
      value = from + (value - from) * easeOut(t);
    }
    const height = heightOf(value, L.mainTop, L.mainBottom);
    let colour: string = inRange(i) ? THEME.bar : THEME.barDimmed;
    if (state.sorted[i]) {
      const sweeping = animating && e.type === EventType.MarkSorted && e.a === i && scene.forward;
      colour = sweeping ? mixColour(THEME.bar, THEME.sorted, easeOut(t)) : THEME.sorted;
    }
    if (state.pivot === i) colour = THEME.pivot;
    const hl = highlight.get(i);
    if (hl) colour = hl;
    const x = xOf(i);
    drawBar(ctx, x, L.mainBottom - height, L.barWidth, height, colour);
    if (hl && e?.type === EventType.Compare)
      glow(ctx, x, L.mainBottom - height, L.barWidth, height, hl, 1 - easeOut(t));
  }

  // Flying bars: swaps travel along arcs, one over and one under
  if (animating && e.type === EventType.Swap) {
    const lift = Math.min(
      70,
      (L.mainBottom - L.mainTop) * 0.18 + Math.abs(e.a - e.b) * L.slot * 0.15,
    );
    for (const [index, from, sign] of [
      [e.a, e.b, -1],
      [e.b, e.a, 1],
    ] as const) {
      const value = state.values[index];
      const height = heightOf(value, L.mainTop, L.mainBottom);
      const x = xOf(from) + (xOf(index) - xOf(from)) * ease;
      const y =
        L.mainBottom - height + sign * Math.sin(Math.PI * ease) * lift * (sign < 0 ? 1 : 0.35);
      drawBar(ctx, x, y, L.barWidth, height, THEME.swap, true);
    }
  }
  // A value copied back from aux flies up into its place
  if (animating && e.type === EventType.Set && e.b >= 0 && scene.forward && scene.usesAux) {
    const height = heightOf(e.value, L.mainTop, L.mainBottom);
    const auxHeight = heightOf(e.value, L.auxTop, L.auxBottom);
    const x = xOf(e.b) + (xOf(e.a) - xOf(e.b)) * ease;
    const bottom = L.auxBottom + (L.mainBottom - L.auxBottom) * ease;
    const hgt = auxHeight + (height - auxHeight) * ease;
    drawBar(ctx, x, bottom - hgt, L.barWidth, hgt, THEME.write, true);
  }

  // Numbers and index labels
  if (scene.showNumbers) {
    ctx.font = font(Math.min(13, Math.max(9, L.slot * 0.45)));
    ctx.textAlign = 'center';
    for (let i = 0; i < n; i++) {
      const height = heightOf(state.values[i], L.mainTop, L.mainBottom);
      const cx = L.x0 + (i + 0.5) * L.slot;
      ctx.fillStyle = highlight.has(i) ? readable(highlight.get(i)!, THEME.canvas) : THEME.text;
      ctx.fillText(String(state.values[i]), cx, L.mainBottom - height - 5);
      ctx.fillStyle = THEME.muted;
      ctx.fillText(String(i), cx, L.mainBottom + 14);
    }
  }

  // Range bracket and pivot marker under the bars
  if (rangeLo >= 0 && rangeHi >= rangeLo) {
    const y = L.mainBottom + (scene.showNumbers ? 20 : 6);
    const left = L.x0 + rangeLo * L.slot + 1;
    const right = L.x0 + (rangeHi + 1) * L.slot - 1;
    ctx.strokeStyle = withAlpha(THEME.callHover, 0.9);
    ctx.lineWidth = 2;
    ctx.beginPath();
    ctx.moveTo(left, y - 4);
    ctx.lineTo(left, y);
    ctx.lineTo(right, y);
    ctx.lineTo(right, y - 4);
    ctx.stroke();
  }
  if (state.pivot >= 0) {
    let p = state.pivot;
    if (animating && e.type === EventType.Pivot && scene.forward && e.old >= 0)
      p = e.old + (e.a - e.old) * ease;
    const cx = L.x0 + (p + 0.5) * L.slot;
    ctx.fillStyle = THEME.pivot;
    ctx.beginPath();
    ctx.moveTo(cx, L.mainTop - 4);
    ctx.lineTo(cx - 6, L.mainTop - 14);
    ctx.lineTo(cx + 6, L.mainTop - 14);
    ctx.closePath();
    ctx.fill();
  }

  // Compare: a bracket between the two bars with the outcome
  if (
    e?.type === EventType.Compare &&
    !(e.flags & (Operand.AUX_A | Operand.AUX_B | Operand.CONST_B))
  ) {
    const a = L.x0 + (e.a + 0.5) * L.slot;
    const b = L.x0 + (e.b + 0.5) * L.slot;
    const top = L.mainTop - 2 + (1 - easeOut(t)) * 8;
    ctx.globalAlpha = Math.max(0.35, easeOut(t));
    ctx.strokeStyle = THEME.compare;
    ctx.lineWidth = 1.5;
    ctx.beginPath();
    ctx.moveTo(a, top + 8);
    ctx.lineTo(a, top);
    ctx.lineTo(b, top);
    ctx.lineTo(b, top + 8);
    ctx.stroke();
    const relation = e.value < 0 ? '<' : e.value > 0 ? '>' : '=';
    const left = e.a < e.b ? relation : relation === '<' ? '>' : relation === '>' ? '<' : '=';
    ctx.fillStyle = readable(THEME.compare, THEME.canvas);
    ctx.font = font(14, 'bold');
    ctx.textAlign = 'center';
    ctx.fillText(left, (a + b) / 2, top - 4);
    ctx.globalAlpha = 1;
  }

  // Helper array
  if (scene.usesAux) {
    label(ctx, 'aux', L.x0, L.auxTop - 8);
    for (let i = 0; i < state.aux.length; i++) {
      const height = heightOf(state.aux[i], L.auxTop, L.auxBottom);
      let colour: string = THEME.aux;
      if (compareAux.includes(i)) colour = THEME.compare;
      if (e?.type === EventType.AuxSet && e.a === i) colour = THEME.write;
      let alpha = state.aux[i] === 0 ? 0.25 : 1;
      if (animating && e.type === EventType.AuxSet && e.a === i && scene.forward)
        alpha = easeOut(t);
      ctx.globalAlpha = alpha;
      drawBar(ctx, xOf(i), L.auxBottom - height, L.barWidth, height, colour);
      ctx.globalAlpha = 1;
    }
    // A value copied into aux drops down from the array
    if (animating && e.type === EventType.AuxSet && e.b >= 0 && scene.forward) {
      const height = heightOf(e.value, L.mainTop, L.mainBottom);
      const auxHeight = heightOf(e.value, L.auxTop, L.auxBottom);
      const x = xOf(e.b) + (xOf(e.a) - xOf(e.b)) * ease;
      const bottom = L.mainBottom + (L.auxBottom - L.mainBottom) * ease;
      const hgt = height + (auxHeight - height) * ease;
      ctx.globalAlpha = 0.85;
      drawBar(ctx, x, bottom - hgt, L.barWidth, hgt, THEME.write, true);
      ctx.globalAlpha = 1;
    }
  }

  // Counts (counting, radix, bucket sort)
  if (scene.usesCounts) {
    const used = countsShown(state, scene.maxValue);
    label(ctx, 'counts', L.x0, L.countsTop - 8);
    const slot = L.width / used;
    const maxCount = Math.max(1, ...state.counts.slice(0, used), n);
    ctx.font = font(10);
    ctx.textAlign = 'center';
    for (let i = 0; i < used; i++) {
      const value = state.counts[i];
      const height = Math.max(1, ((L.countsBottom - L.countsTop) * value) / maxCount);
      const active = e?.type === EventType.CountSet && e.a === i;
      const x = L.x0 + i * slot + slot * 0.1;
      let hgt = height;
      if (active && animating && scene.forward) {
        const from = Math.max(1, ((L.countsBottom - L.countsTop) * e.old) / maxCount);
        hgt = from + (height - from) * easeOut(t);
      }
      drawBar(ctx, x, L.countsBottom - hgt, slot * 0.8, hgt, active ? THEME.write : THEME.aux);
      if (slot > 16) {
        ctx.fillStyle = active ? readable(THEME.write, THEME.canvas) : THEME.muted;
        ctx.fillText(String(value), x + slot * 0.4, L.countsBottom - hgt - 3);
      }
    }
  }
}

/** How many entries of counts to show: digit sorts use 2..16, counting sort one per key */
function countsShown(state: SortState, maxValue: number): number {
  let last = 0;
  for (let i = 0; i < state.counts.length; i++) if (state.counts[i] !== 0) last = i;
  return Math.max(Math.min(state.counts.length, maxValue + 1), last + 1, 10);
}

function drawBar(
  ctx: CanvasRenderingContext2D,
  x: number,
  y: number,
  w: number,
  h: number,
  colour: string,
  lifted = false,
): void {
  const r = Math.min(3, w / 3);
  if (lifted) {
    ctx.shadowColor = withAlpha(colour, 0.6);
    ctx.shadowBlur = 14;
  }
  ctx.fillStyle = colour;
  ctx.beginPath();
  if (w > 4) ctx.roundRect(x, y, w, h, [r, r, 0, 0]);
  else ctx.rect(x, y, w, h);
  ctx.fill();
  ctx.shadowBlur = 0;
  // With patterns on, the mark's pattern (the bar colour names the mark)
  fillPattern(ctx, x, y, w, h, colour);
}

function glow(
  ctx: CanvasRenderingContext2D,
  x: number,
  y: number,
  w: number,
  h: number,
  colour: string,
  strength: number,
): void {
  if (strength <= 0) return;
  ctx.strokeStyle = withAlpha(colour, strength);
  ctx.lineWidth = 2 + 4 * strength;
  ctx.strokeRect(x - 2, y - 2, w + 4, h + 4);
}

function label(ctx: CanvasRenderingContext2D, text: string, x: number, y: number): void {
  ctx.fillStyle = THEME.muted;
  ctx.font = font(11);
  ctx.textAlign = 'left';
  ctx.fillText(text, x, y);
}
