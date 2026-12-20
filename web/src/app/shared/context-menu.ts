/**
 * The right-click menus of the graph and grid tabs: what each lists, in which order, when an item is
 * enabled, and when a press is a click that opens one. The same table and rules as the desktop app's
 * gui/context_menu.hpp: both apps' tests compare the hash of listing(). context-menu-popup.ts draws it.
 */

/** What the menu belongs to: a node, an edge or empty space of the graph, or a cell of the grid */
export type MenuTarget = 'node' | 'edge' | 'empty' | 'cell';

export interface MenuItem {
  id: string;
  label: string;
  /** The label while it is on (the cell is a wall); empty = the same */
  onLabel: string;
  /** The shortcut that does the same, as shown; empty = none */
  key: string;
  /** number: a field (the edge's weight); weights: a row of the weights 1 to 9 */
  kind: 'action' | 'number' | 'weights';
  /** A thin line separates groups */
  group: number;
}

/** Each menu's items, and the word before the name in its first line (empty = no such line) */
export const MENUS: Record<MenuTarget, { heading: string; items: readonly MenuItem[] }> = {
  node: {
    heading: 'Node',
    items: [
      action('start', 'Set as start', '', 0),
      action('goal', 'Set as goal', '', 0),
      action('edge', 'Add edge from here', '', 1),
      action('delete_node', 'Delete node', 'Delete', 2),
    ],
  },
  edge: {
    heading: 'Edge',
    items: [
      { id: 'weight', label: 'Weight', onLabel: '', key: '', kind: 'number', group: 0 },
      action('reverse', 'Reverse direction', '', 1),
      action('delete_edge', 'Delete edge', 'Delete', 2),
    ],
  },
  empty: {
    heading: '',
    items: [
      action('add_node', 'Add node here', '', 0),
      action('undo', 'Undo', 'Ctrl+Z', 1),
      action('redo', 'Redo', 'Ctrl+Y', 1),
      action('layout', 'Arrange nodes', 'L', 2),
      action('fit', 'Fit view', 'F', 2),
    ],
  },
  cell: {
    heading: 'Cell',
    items: [
      action('cell_start', 'Set start here', '', 0),
      action('cell_goal', 'Set goal here', '', 0),
      { ...action('wall', 'Make wall', '', 1), onLabel: 'Remove wall' },
      { id: 'cell_weight', label: 'Set weight', onLabel: '', key: '', kind: 'weights', group: 1 },
      action('clear_walls', 'Clear walls', '', 2),
      action('clear_weights', 'Clear weights', '', 2),
      action('undo', 'Undo', 'Ctrl+Z', 3),
      action('redo', 'Redo', 'Ctrl+Y', 3),
    ],
  },
};

function action(id: string, label: string, key: string, group: number): MenuItem {
  return { id, label, onLabel: '', key, kind: 'action', group };
}

/** What the rules look at; each menu uses its own part */
export interface MenuState {
  isStart: boolean;
  isGoal: boolean;
  canUndo: boolean;
  canRedo: boolean;
  // The graph
  directed: boolean;
  /** The point is where nodes may be */
  inside: boolean;
  /** No more nodes fit */
  full: boolean;
  nodes: number;
  // The grid
  wall: boolean;
  /** D* Lite's agent stands on the cell */
  agent: boolean;
  /** The cell's, 0 for a wall */
  weight: number;
  anyWalls: boolean;
  anyWeights: boolean;
}

export const NO_STATE: MenuState = {
  isStart: false,
  isGoal: false,
  canUndo: false,
  canRedo: false,
  directed: false,
  inside: false,
  full: false,
  nodes: 0,
  wall: false,
  agent: false,
  weight: 0,
  anyWalls: false,
  anyWeights: false,
};

export function menuEnabled(id: string, s: MenuState): boolean {
  switch (id) {
    case 'start':
      return !s.isStart;
    case 'goal':
      return !s.isGoal;
    case 'cell_start':
    case 'cell_goal':
      return !s.isStart && !s.isGoal; // the two never share a cell
    case 'edge':
      return s.nodes > 1;
    case 'reverse':
      return s.directed;
    case 'add_node':
      return s.inside && !s.full;
    case 'undo':
      return s.canUndo;
    case 'redo':
      return s.canRedo;
    case 'layout':
    case 'fit':
      return s.nodes > 0;
    case 'wall':
      // The start, the goal and the agent's cell stay open
      return s.wall || (!s.isStart && !s.isGoal && !s.agent);
    case 'clear_walls':
      return s.anyWalls;
    case 'clear_weights':
      return s.anyWeights;
  }
  return true;
}

export function menuLabel(item: MenuItem, s: MenuState): string {
  return item.id === 'wall' && s.wall ? item.onLabel : item.label;
}

/** The label of an item, for the same action elsewhere (the card of a node or edge) */
export function labelOf(target: MenuTarget, id: string): string {
  return MENUS[target].items.find((i) => i.id === id)!.label;
}

/** The item with this shortcut ("Delete", "Ctrl+Z", "L") */
export function menuByKey(target: MenuTarget, key: string): MenuItem | undefined {
  return key ? MENUS[target].items.find((i) => i.key === key) : undefined;
}

/** How far the mouse may move (px) between press and release of a click, and a finger */
export const SLOP = 4;
export const TOUCH_SLOP = 10;
/** A finger held still this long (ms) opens the menu */
export const LONG_PRESS = 500;

/** A press of the right button: a click when it comes up without having moved */
export class MenuPress {
  private from: [number, number] | null = null;

  down(x: number, y: number): void {
    this.from = [x, y];
  }

  /** Whether the pointer at this point has left the place of the press */
  far(x: number, y: number, slop = SLOP): boolean {
    return !!this.from && Math.hypot(x - this.from[0], y - this.from[1]) >= slop;
  }

  /** The button came up: true when it was a click. Either way the press is over. */
  up(): boolean {
    const click = this.active;
    this.from = null;
    return click;
  }

  cancel(): void {
    this.from = null;
  }

  get active(): boolean {
    return this.from !== null;
  }
}

/** Shift+F10 or the Menu key */
export function opensMenu(e: KeyboardEvent): boolean {
  if (e.ctrlKey || e.metaKey || e.altKey) return false;
  return e.key === 'ContextMenu' || (e.key === 'F10' && e.shiftKey);
}

/** The table with every rule as text, and a hash of it (FNV-1a): the two apps' tests expect the same */
export function menuListing(): string {
  // Each rule in an empty and in a full state, and with every part of them changed alone
  const full: MenuState = {
    ...NO_STATE,
    ...{ isStart: true, isGoal: true, canUndo: true, canRedo: true, directed: true, inside: true },
    ...{ full: true, nodes: 2, wall: true, agent: true, weight: 5 },
    ...{ anyWalls: true, anyWeights: true },
  };
  const flags = [
    ...(['isStart', 'isGoal', 'canUndo', 'canRedo', 'directed', 'inside'] as const),
    ...(['full', 'wall', 'agent', 'anyWalls', 'anyWeights'] as const),
  ];
  const states = [NO_STATE, full].flatMap((base) => [
    base,
    ...flags.map((flag) => ({ ...base, [flag]: !base[flag] })),
    ...[0, 1].map((nodes) => ({ ...base, nodes })),
  ]);
  let text = '';
  for (const [target, menu] of Object.entries(MENUS)) {
    text += `${target}|${menu.heading}\n`;
    for (const i of menu.items) {
      const rule = states.map((s) => (menuEnabled(i.id, s) ? '1' : '0')).join('');
      text += `${[i.id, i.label, i.onLabel, i.key, i.kind, i.group, rule].join('|')}\n`;
    }
  }
  return text;
}

export function menuListingHash(): number {
  let hash = 0x811c9dc5;
  for (const byte of new TextEncoder().encode(menuListing()))
    hash = Math.imul(hash ^ byte, 0x01000193) >>> 0;
  return hash;
}
