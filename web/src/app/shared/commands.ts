import { signal } from '@angular/core';
import { urlOptions } from './settings';
import type { ShortcutTab } from './toolbar';

/**
 * What the app around a page can ask of it: the search palette (search-palette.ts) selects algorithms
 * and presets through the same code as the page's own lists. Like the hooks of the desktop app's
 * gui/mode.hpp. A page provides them once it is ready (at the end of ngOnInit).
 */
export interface PageCommands {
  tab: ShortcutTab;
  view(): 'animation' | 'race' | 'benchmark';
  setView?(view: 'animation' | 'race' | 'benchmark'): void;
  /** An algorithm or data structure by its id, as the list at the top of the controls */
  select(id: string): void;
  /** A maze generator or graph preset by its place in the list: generates it */
  preset?(index: number): void;
  canUndo?(): boolean;
  canRedo?(): boolean;
  undo?(redo: boolean): void;
  /** The address of the current view (the Copy link button) */
  link(): string;
  /** Something half done that Escape ends before it leaves focus mode (a drag, an edge being drawn) */
  escapeFirst?(): boolean;
}

let current: PageCommands | null = null;
let waiting: { tab: ShortcutTab; run: (page: PageCommands) => void } | null = null;

/** The page shown now; null while it loads */
export function pageCommands(): PageCommands | null {
  return current;
}

/** Returns the function that takes them back (for ngOnDestroy) */
export function provideCommands(commands: PageCommands): () => void {
  current = commands;
  const next = waiting;
  waiting = null;
  if (next?.tab === commands.tab) next.run(commands);
  return () => {
    if (current === commands) current = null;
  };
}

/** Runs on that tab's page: now when it is shown, else when it is ready (the caller navigates) */
export function onPage(tab: ShortcutTab, run: (page: PageCommands) => void): void {
  waiting = null;
  if (current?.tab === tab) run(current);
  else waiting = { tab, run };
}

/** A key as if it were typed on the page: the action is then exactly the shortcut's */
export function pressKey(key: string): void {
  document.body.dispatchEvent(
    new KeyboardEvent('keydown', { key, bubbles: true, cancelable: true }),
  );
}

/** The search palette is open; ?search=TEXT opens it at the start with that text */
export const searchOpen = signal(urlOptions().has('search'));

let ahead = urlOptions().get('search') ?? '';

/** Text typed after the palette was asked for and before it is on the screen (it loads on its own) */
export function typeAhead(text: string): void {
  ahead += text;
}
export function takeTypedAhead(): string {
  const text = ahead;
  ahead = '';
  return text;
}
