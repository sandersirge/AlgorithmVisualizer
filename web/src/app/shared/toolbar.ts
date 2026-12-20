/**
 * The toolbar above the drawing area and the shortcut list: the tools and actions of the graph and
 * grid tabs, what a click does with the active graph tool, how an edge is made by two taps, which
 * buttons a narrow pane moves into the "More" menu, and every shortcut. The same tables and functions
 * as the desktop app's (inc/gui/toolbar.hpp); toolbar.spec.ts mirrors its tests and compares the hash
 * of the tables. tool-bar.ts and shortcut-list.ts draw them.
 */
import { signal } from '@angular/core';

/** tool: one of them is active; action: does something at once; value: shows a number */
export type ItemKind = 'tool' | 'action' | 'value';

export interface ToolItem {
  id: string;
  /** On the button when there is room, and in the More menu */
  label: string;
  /** Its shortcut, as shown; empty = none */
  key: string;
  tip: string;
  /** Lines in a box from -8 to 8: "M x y", "L x y", "O cx cy r" (a circle) */
  icon: string;
  kind: ItemKind;
  /** A thin line separates groups */
  group: number;
  /** 0: always on the bar; else the lowest go into the More menu first, equal ones together */
  keep: number;
  /** Shows its label when there is room */
  wide: boolean;
}

export const GRAPH_ITEMS: readonly ToolItem[] = [
  {
    id: 'select',
    label: 'Select',
    key: 'V',
    tip: 'Select and move: click a node or edge to change it, drag a node to move it',
    icon: 'M-4 -6 L-4 5 L-1.2 2.4 L0.8 6.4 L2.8 5.4 L0.9 1.6 L4.6 1.4 L-4 -6',
    kind: 'tool',
    group: 0,
    keep: 0,
    wide: true,
  },
  {
    id: 'node',
    label: 'Node',
    key: 'A',
    tip: 'Add node: click the drawing',
    icon: 'O-1.5 1.5 4.5 M4.5 -7 L4.5 -2 M2 -4.5 L7 -4.5',
    kind: 'tool',
    group: 0,
    keep: 0,
    wide: true,
  },
  {
    id: 'edge',
    label: 'Edge',
    key: 'E',
    tip: 'Add edge: drag from node to node, or click one and then the other',
    icon: 'O-4.5 4.5 2.2 O4.5 -4.5 2.2 M-2.9 2.9 L2.9 -2.9',
    kind: 'tool',
    group: 0,
    keep: 0,
    wide: true,
  },
  {
    id: 'delete',
    label: 'Delete',
    key: 'X',
    tip: 'Delete: click a node or edge',
    icon: 'M-5.5 -4 L5.5 -4 M-2 -4 L-2 -6 L2 -6 L2 -4 M-4.3 -4 L-3.6 6 L3.6 6 L4.3 -4 M-1.2 -1.2 L-1.2 3.2 M1.2 -1.2 L1.2 3.2',
    kind: 'tool',
    group: 0,
    keep: 0,
    wide: true,
  },
  {
    id: 'start',
    label: 'Start',
    key: 'S',
    tip: 'Set the start: click a node',
    icon: 'O0 0 6 M-1.6 -2.8 L2.8 0 L-1.6 2.8 L-1.6 -2.8',
    kind: 'tool',
    group: 0,
    keep: 0,
    wide: true,
  },
  {
    id: 'goal',
    label: 'Goal',
    key: 'G',
    tip: 'Set the goal: click a node',
    icon: 'M-4 6.5 L-4 -6 L5.5 -2.8 L-4 0.4',
    kind: 'tool',
    group: 0,
    keep: 0,
    wide: true,
  },
  {
    id: 'undo',
    label: 'Undo',
    key: 'Ctrl+Z',
    tip: 'Undo the last edit',
    icon: 'M-2.5 -6 L-6 -2.5 L-2.5 1 M-6 -2.5 L2 -2.5 L4.4 -1.7 L5.7 0.3 L5.7 2.2 L4.4 4.2 L2 5 L-2 5',
    kind: 'action',
    group: 1,
    keep: 4,
    wide: false,
  },
  {
    id: 'redo',
    label: 'Redo',
    key: 'Ctrl+Y',
    tip: 'Redo the edit',
    icon: 'M2.5 -6 L6 -2.5 L2.5 1 M6 -2.5 L-2 -2.5 L-4.4 -1.7 L-5.7 0.3 L-5.7 2.2 L-4.4 4.2 L-2 5 L2 5',
    kind: 'action',
    group: 1,
    keep: 4,
    wide: false,
  },
  {
    id: 'layout',
    label: 'Layout',
    key: 'L',
    tip: 'Arrange the nodes: edges pull, nodes push apart',
    icon: 'O0 -4.5 1.9 O-4.7 4 1.9 O4.7 4 1.9 M-1 -2.8 L-3.7 2.3 M1 -2.8 L3.7 2.3 M-2.8 4 L2.8 4',
    kind: 'action',
    group: 2,
    keep: 2,
    wide: false,
  },
  {
    id: 'fit',
    label: 'Fit view',
    key: 'F',
    tip: 'Zoom and move the view so the graph fills it',
    icon: 'M-6 -2.5 L-6 -6 L-2.5 -6 M2.5 -6 L6 -6 L6 -2.5 M6 2.5 L6 6 L2.5 6 M-2.5 6 L-6 6 L-6 2.5 O0 0 1.5',
    kind: 'action',
    group: 2,
    keep: 3,
    wide: false,
  },
  {
    id: 'zoom_out',
    label: 'Zoom out',
    key: '',
    tip: 'Zoom out (also the mouse wheel)',
    icon: 'O-1 -1 4.8 M2.6 2.6 L6.4 6.4 M-3.2 -1 L1.2 -1',
    kind: 'action',
    group: 3,
    keep: 1,
    wide: false,
  },
  {
    id: 'zoom',
    label: 'Reset zoom',
    key: '',
    tip: 'Back to 100%',
    icon: '',
    kind: 'value',
    group: 3,
    keep: 1,
    wide: false,
  },
  {
    id: 'zoom_in',
    label: 'Zoom in',
    key: '',
    tip: 'Zoom in (also the mouse wheel)',
    icon: 'O-1 -1 4.8 M2.6 2.6 L6.4 6.4 M-3.2 -1 L1.2 -1 M-1 -3.2 L-1 1.2',
    kind: 'action',
    group: 3,
    keep: 1,
    wide: false,
  },
  {
    id: 'help',
    label: 'Shortcuts',
    key: '?',
    tip: 'Keyboard shortcuts',
    icon: 'M-2.7 -3.6 L-1.8 -5.2 L0 -6 L1.8 -5.2 L2.7 -3.6 L2 -1.8 L0.3 -0.3 L0 1.6 O0 5 0.4',
    kind: 'action',
    group: 4,
    keep: 0,
    wide: false,
  },
];

export const GRID_ITEMS: readonly ToolItem[] = [
  {
    id: 'wall',
    label: 'Wall',
    key: 'W',
    tip: 'Paint walls',
    icon: 'M-6 -5 L6 -5 L6 5 L-6 5 L-6 -5 M-6 0 L6 0 M0 -5 L0 0 M-3 0 L-3 5 M3 0 L3 5',
    kind: 'tool',
    group: 0,
    keep: 0,
    wide: true,
  },
  {
    id: 'erase',
    label: 'Erase',
    key: 'E',
    tip: 'Erase walls and weights',
    icon: 'M-6 2 L1 -5 L6 0 L0 6 L-2 6 L-6 2 M-2.5 -1.5 L2.5 3.5 M0 6 L6 6',
    kind: 'tool',
    group: 0,
    keep: 0,
    wide: true,
  },
  {
    id: 'weight',
    label: 'Weight',
    key: 'H',
    tip: 'Paint cells that cost more to enter',
    icon: 'O0 -4 2 M-3 -2 L3 -2 L5.5 6 L-5.5 6 L-3 -2',
    kind: 'tool',
    group: 0,
    keep: 0,
    wide: true,
  },
  {
    id: 'brush',
    label: 'Weight value',
    key: '',
    tip: 'The weight to paint (1 to 9)',
    icon: '',
    kind: 'value',
    group: 0,
    keep: 0,
    wide: false,
  },
  {
    id: 'start',
    label: 'Start',
    key: 'S',
    tip: 'Move the start: click a cell',
    icon: 'O0 0 6 M-1.6 -2.8 L2.8 0 L-1.6 2.8 L-1.6 -2.8',
    kind: 'tool',
    group: 0,
    keep: 0,
    wide: true,
  },
  {
    id: 'goal',
    label: 'Goal',
    key: 'G',
    tip: 'Move the goal: click a cell',
    icon: 'M-4 6.5 L-4 -6 L5.5 -2.8 L-4 0.4',
    kind: 'tool',
    group: 0,
    keep: 0,
    wide: true,
  },
  {
    id: 'undo',
    label: 'Undo',
    key: 'Ctrl+Z',
    tip: 'Undo the last edit',
    icon: 'M-2.5 -6 L-6 -2.5 L-2.5 1 M-6 -2.5 L2 -2.5 L4.4 -1.7 L5.7 0.3 L5.7 2.2 L4.4 4.2 L2 5 L-2 5',
    kind: 'action',
    group: 1,
    keep: 2,
    wide: false,
  },
  {
    id: 'redo',
    label: 'Redo',
    key: 'Ctrl+Y',
    tip: 'Redo the edit',
    icon: 'M2.5 -6 L6 -2.5 L2.5 1 M6 -2.5 L-2 -2.5 L-4.4 -1.7 L-5.7 0.3 L-5.7 2.2 L-4.4 4.2 L-2 5 L2 5',
    kind: 'action',
    group: 1,
    keep: 2,
    wide: false,
  },
  {
    id: 'clear_walls',
    label: 'Clear walls',
    key: '',
    tip: 'Remove every wall',
    icon: 'M-6 -4 L6 -4 L6 4 L-6 4 L-6 -4 M-6 0 L6 0 M7 -7 L-7 7',
    kind: 'action',
    group: 2,
    keep: 1,
    wide: true,
  },
  {
    id: 'clear_weights',
    label: 'Clear weights',
    key: '',
    tip: 'Set every weight back to 1',
    icon: 'O0 -4 2 M-3 -2 L3 -2 L5.5 6 L-5.5 6 L-3 -2 M7 -7 L-7 7',
    kind: 'action',
    group: 2,
    keep: 1,
    wide: true,
  },
  {
    id: 'help',
    label: 'Shortcuts',
    key: '?',
    tip: 'Keyboard shortcuts',
    icon: 'M-2.7 -3.6 L-1.8 -5.2 L0 -6 L1.8 -5.2 L2.7 -3.6 L2 -1.8 L0.3 -0.3 L0 1.6 O0 5 0.4',
    kind: 'action',
    group: 3,
    keep: 0,
    wide: false,
  },
];

/** The item whose shortcut is this single letter (either case) */
export function byKey(items: readonly ToolItem[], key: string): ToolItem | undefined {
  return key.length === 1 ? items.find((i) => i.key === key.toUpperCase()) : undefined;
}

/** The "?" button alone (tabs without edit tools) */
export const HELP_ICON = GRAPH_ITEMS[GRAPH_ITEMS.length - 1].icon;
export const MORE_ICON = 'O-5 0 0.5 O0 0 0.5 O5 0 0.5';

/** An icon's lines as SVG path data (circles as two arcs) */
export function iconPath(icon: string): string {
  return icon.replace(/O(\S+) (\S+) (\S+)/g, (_, x: string, y: string, r: string) => {
    const left = Number(x) - Number(r);
    const d = 2 * Number(r);
    return `M${left} ${y} a${r} ${r} 0 1 0 ${d} 0 a${r} ${r} 0 1 0 ${-d} 0`;
  });
}

export interface ToolFit {
  labels: boolean;
  shown: boolean[];
  /** Some items are in the More menu */
  overflow: boolean;
}

/**
 * Which items a bar `available` wide shows. labelled / compact: each item's width with its label and
 * without (0 = the item is not there now). gap: between neighbours; divider: added where the group
 * changes; more: the More button's width.
 */
export function fitTools(
  items: readonly ToolItem[],
  labelled: readonly number[],
  compact: readonly number[],
  available: number,
  gap: number,
  divider: number,
  more: number,
): ToolFit {
  const result: ToolFit = { labels: false, shown: items.map(() => true), overflow: false };
  const width = (widths: readonly number[]): number => {
    let total = 0;
    let last = -1;
    items.forEach((item, i) => {
      if (!result.shown[i] || widths[i] <= 0) return;
      total += widths[i] + (last >= 0 ? gap : 0);
      total += last >= 0 && last !== item.group ? divider : 0;
      last = item.group;
    });
    return total + (result.overflow ? gap + more : 0);
  };
  if (width(labelled) <= available) {
    result.labels = true;
    return result;
  }
  while (width(compact) > available) {
    // The lowest priority still on the bar goes into the menu, all its items together
    const left = items.filter((item, i) => result.shown[i] && item.keep > 0);
    if (left.length === 0) break; // only the tools are left
    const lowest = Math.min(...left.map((item) => item.keep));
    items.forEach((item, i) => {
      if (item.keep === lowest) result.shown[i] = false;
    });
    result.overflow = true;
  }
  return result;
}

// The graph tab's tools ---------------------------------------------------------------------------

export type GraphTool = 'select' | 'node' | 'edge' | 'delete' | 'start' | 'goal';
const GRAPH_TOOLS: readonly string[] = ['select', 'node', 'edge', 'delete', 'start', 'goal'];

export function isGraphTool(id: string): id is GraphTool {
  return GRAPH_TOOLS.includes(id);
}

/** What the tool does, for the caption before the first step. pending: one end of an edge is chosen */
export function graphHint(tool: GraphTool, pending = false): string {
  if (pending) return 'click the node the edge goes to (Esc: cancel)';
  switch (tool) {
    case 'select':
      return 'click: add node, drag: move, right-drag: add edge';
    case 'node':
      return 'click to add a node';
    case 'edge':
      return 'drag from node to node, or click one and then the other';
    case 'delete':
      return 'click a node or edge to delete it';
    case 'start':
      return 'click the node to start from';
    case 'goal':
      return 'click the node to reach';
  }
}

export type Press =
  | 'none'
  | 'dragNode'
  | 'editEdge'
  | 'addNode'
  | 'draftEdge'
  | 'deleteNode'
  | 'deleteEdge'
  | 'setStart'
  | 'setGoal';

/**
 * What pressing the left button (or a tap) does: over a node, else over an edge, else on empty space.
 * inside: the point is where nodes may be
 */
export function pressAction(
  tool: GraphTool,
  onNode: boolean,
  onEdge: boolean,
  inside: boolean,
): Press {
  switch (tool) {
    case 'select':
      return onNode ? 'dragNode' : onEdge ? 'editEdge' : inside ? 'addNode' : 'none';
    case 'node':
      // Also close to an edge, where the Select tool would pick the edge
      return onNode ? 'dragNode' : inside ? 'addNode' : 'none';
    case 'edge':
      return 'draftEdge'; // also beside a node: that cancels a waiting one
    case 'delete':
      return onNode ? 'deleteNode' : onEdge ? 'deleteEdge' : 'none';
    case 'start':
      return onNode ? 'setStart' : 'none';
    case 'goal':
      return onNode ? 'setGoal' : 'none';
  }
}

/** An edge made with the Add edge tool: drag from node to node, or tap one node and then the other */
export class EdgeDraft {
  private node = -1;
  private pressed = false;
  /** The node was chosen by an earlier tap */
  private tapped = false;

  /** The pointer went down on a node (-1 = none) */
  press(node: number): void {
    this.tapped = this.node >= 0;
    if (this.node < 0) this.node = node;
    this.pressed = this.node >= 0;
  }

  /**
   * It came up on a node (-1 = none). Returns the node to connect `from` to, or -1; then the draft is
   * over or waits for the second tap.
   */
  release(node: number): number {
    if (!this.pressed) return -1;
    this.pressed = false;
    if (node === this.node && !this.tapped) return -1; // a tap: wait for the second one
    const to = node === this.node ? -1 : node; // the same node twice, or beside the nodes: cancelled
    if (to < 0) this.cancel();
    return to;
  }

  cancel(): void {
    this.node = -1;
    this.pressed = this.tapped = false;
  }

  get from(): number {
    return this.node;
  }
  get active(): boolean {
    return this.node >= 0;
  }
  /** The first node was tapped: waits for the second */
  get waiting(): boolean {
    return this.node >= 0 && !this.pressed;
  }
}

// The grid tab's tools ----------------------------------------------------------------------------

export type GridTool = 'wall' | 'erase' | 'weight' | 'start' | 'goal';
const GRID_TOOLS: readonly string[] = ['wall', 'erase', 'weight', 'start', 'goal'];

export function isGridTool(id: string): id is GridTool {
  return GRID_TOOLS.includes(id);
}

export function gridHint(tool: GridTool): string {
  switch (tool) {
    case 'erase':
      return 'drag to erase walls and weights';
    case 'weight':
      return 'drag to paint cells that cost more to enter';
    case 'start':
      return 'click the cell to start from';
    case 'goal':
      return 'click the cell to reach';
    default:
      return 'drag to paint walls or to move the start and goal';
  }
}

// Shortcuts ---------------------------------------------------------------------------------------

export type ShortcutTab = 'sort' | 'grid' | 'graph' | 'structures';

export interface Shortcut {
  /** Empty = every tab */
  tab: ShortcutTab | '';
  group: string;
  /** Several separated by spaces */
  keys: string;
  what: string;
  /** The app that has it */
  app: 'both' | 'desktop' | 'web';
}

const SHORTCUTS: readonly Shortcut[] = [
  {
    tab: 'graph',
    group: 'Edit',
    keys: 'Delete',
    what: 'delete the node or edge that is selected or under the mouse',
    app: 'both',
  },
  {
    tab: 'graph',
    group: 'Edit',
    keys: 'Esc',
    what: 'cancel the edge, back to the Select tool',
    app: 'both',
  },
  {
    tab: 'graph',
    group: 'Edit',
    keys: 'Shift+F10 Menu',
    what: 'the menu of what is under the mouse',
    app: 'both',
  },
  { tab: 'grid', group: 'Edit', keys: '1–9', what: 'paint this weight', app: 'both' },
  { tab: 'grid', group: 'Edit', keys: 'D', what: 'diagonal moves on / off', app: 'both' },
  { tab: 'grid', group: 'Edit', keys: 'Esc', what: 'back to the Wall tool', app: 'both' },
  {
    tab: 'grid',
    group: 'Edit',
    keys: 'Shift+F10 Menu',
    what: 'the menu of the cell under the mouse',
    app: 'both',
  },
  {
    tab: 'graph',
    group: 'Mouse',
    keys: 'Click',
    what: 'add a node; on a node or edge: change it',
    app: 'both',
  },
  { tab: 'graph', group: 'Mouse', keys: 'Drag', what: 'move a node', app: 'both' },
  {
    tab: 'graph',
    group: 'Mouse',
    keys: 'Right-drag',
    what: 'add an edge, with any tool',
    app: 'both',
  },
  {
    tab: 'graph',
    group: 'Mouse',
    keys: 'Right-click',
    what: 'the menu of a node, an edge or empty space',
    app: 'both',
  },
  {
    tab: 'graph',
    group: 'Mouse',
    keys: 'Long-press',
    what: 'the same menu on a touch screen',
    app: 'web',
  },
  { tab: 'graph', group: 'Mouse', keys: 'Middle-drag', what: 'move the view', app: 'both' },
  { tab: 'graph', group: 'Mouse', keys: 'Wheel', what: 'zoom at the mouse', app: 'both' },
  {
    tab: 'graph',
    group: 'Mouse',
    keys: 'Pinch',
    what: 'zoom and move the view with two fingers',
    app: 'web',
  },
  {
    tab: 'grid',
    group: 'Mouse',
    keys: 'Drag',
    what: 'use the tool; on the start or goal: move it',
    app: 'both',
  },
  { tab: 'grid', group: 'Mouse', keys: 'Right-drag', what: 'erase, with any tool', app: 'both' },
  {
    tab: 'grid',
    group: 'Mouse',
    keys: 'Right-click',
    what: 'the menu of a cell: start, goal, wall, weight',
    app: 'both',
  },
  {
    tab: 'grid',
    group: 'Mouse',
    keys: 'Long-press',
    what: 'the same menu on a touch screen',
    app: 'web',
  },
  { tab: '', group: 'Playback', keys: 'Space', what: 'play / pause', app: 'both' },
  { tab: '', group: 'Playback', keys: '← →', what: 'step back / forward', app: 'both' },
  {
    tab: '',
    group: 'Playback',
    keys: 'Shift+← Shift+→',
    what: 'a whole step (pass, merge, ...) back / forward; in a race 10 operations',
    app: 'both',
  },
  { tab: '', group: 'Playback', keys: 'Home End', what: 'restart / jump to the end', app: 'both' },
  { tab: '', group: 'Playback', keys: '+ -', what: 'faster / slower', app: 'both' },
  {
    tab: '',
    group: 'Quiz',
    keys: '1–4',
    what: 'answer the question while the quiz waits',
    app: 'both',
  },
  {
    tab: 'sort',
    group: 'General',
    keys: 'R',
    what: 'new random input; in the benchmark: measure again',
    app: 'both',
  },
  { tab: 'grid', group: 'General', keys: 'R', what: 'new maze', app: 'both' },
  { tab: 'graph', group: 'General', keys: 'R', what: 'new graph', app: 'both' },
  { tab: 'structures', group: 'General', keys: 'R', what: 'new random operations', app: 'both' },
  {
    tab: '',
    group: 'General',
    keys: '[ ]',
    what: 'hide / show the left and right panel (also with Ctrl)',
    app: 'both',
  },
  {
    tab: '',
    group: 'General',
    keys: 'Ctrl+K',
    what: 'search algorithms and actions',
    app: 'both',
  },
  {
    tab: '',
    group: 'General',
    keys: 'Z',
    what: 'focus mode: the drawing fills the window; Z or Esc leaves it',
    app: 'both',
  },
  { tab: '', group: 'General', keys: '?', what: 'this list', app: 'both' },
  {
    tab: '',
    group: 'General',
    keys: 'Tab',
    what: 'move through the buttons and fields',
    app: 'both',
  },
  { tab: '', group: 'General', keys: 'F1', what: 'about, view settings', app: 'desktop' },
  {
    tab: '',
    group: 'General',
    keys: 'Ctrl++ Ctrl+- Ctrl+0',
    what: 'larger / smaller / automatic interface size',
    app: 'desktop',
  },
  { tab: '', group: 'General', keys: 'Ctrl+Q', what: 'exit', app: 'desktop' },
];

/**
 * Every shortcut of a tab in the order of the list, grouped: its tools, its edits, the mouse,
 * playback, general
 */
export function shortcuts(tab: ShortcutTab, app: 'desktop' | 'web' = 'web'): Shortcut[] {
  const items = tab === 'graph' ? GRAPH_ITEMS : tab === 'grid' ? GRID_ITEMS : [];
  // Undo, redo, layout and fit are edits; "?" is in the general group
  const own = items
    .filter((i) => i.key && i.id !== 'help')
    .map((i): Shortcut => {
      const group = i.kind === 'tool' ? 'Tools' : 'Edit';
      return { tab, group, keys: i.key, what: i.tip, app: 'both' };
    });
  const rest = SHORTCUTS.filter(
    (s) => (s.tab === '' || s.tab === tab) && (s.app === 'both' || s.app === app),
  );
  return [...own, ...rest];
}

/** The single keys of a shortcut: "← →" gives two, "1–4" four */
export function singleKeys(keys: string): string[] {
  return keys
    .split(' ')
    .filter((k) => k)
    .flatMap((k) => {
      if (k.length !== 3 || k[1] !== '–') return [k];
      const first = k.charCodeAt(0);
      return Array.from({ length: k.charCodeAt(2) - first + 1 }, (_, i) =>
        String.fromCharCode(first + i),
      );
    });
}

/** Both tables as text, and a hash of it (FNV-1a): the two apps' tests expect the same number */
export function listing(): string {
  let text = '';
  const tables: [string, readonly ToolItem[]][] = [
    ['graph', GRAPH_ITEMS],
    ['grid', GRID_ITEMS],
  ];
  for (const [tab, items] of tables) {
    for (const i of items) {
      const fields = [tab, i.id, i.label, i.key, i.tip, i.icon, i.kind, i.group, i.keep];
      text += `${fields.join('|')}|${i.wide ? 1 : 0}\n`;
    }
  }
  for (const s of SHORTCUTS) text += `${s.tab}|${s.group}|${s.keys}|${s.what}|${s.app}\n`;
  return text;
}

export function listingHash(): number {
  let hash = 0x811c9dc5;
  for (const byte of new TextEncoder().encode(listing()))
    hash = Math.imul(hash ^ byte, 0x01000193) >>> 0;
  return hash;
}

/** The shortcut list (shortcut-list.ts) is open */
export const shortcutsOpen = signal(false);
