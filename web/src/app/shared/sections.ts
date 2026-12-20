import { InjectionToken, signal } from '@angular/core';
import { Tween } from './panel-layout';
import { Settings, startSettings } from './settings';

/**
 * The side panels' sections (cards that fold): which are open, kept in settings as
 * section.<tab>.<id> = open | closed, and how a card folds. The same keys and numbers as the desktop
 * app's gui/sections.hpp (tests/gui_logic_test.cpp testSections and sections.spec.ts check the same).
 */

/** Sections start open, except the Complexity cards */
export const DEFAULT_OPEN = true;

/** Whether a section is open before it was ever folded or unfolded (a saved state wins) */
export function defaultOpen(key: string): boolean {
  return key.endsWith('.complexity') ? false : DEFAULT_OPEN;
}

/** A section's id from its title: lower case, runs of other characters as one '_' */
export function slug(title: string): string {
  return title
    .toLowerCase()
    .split(/[^a-z0-9]+/)
    .filter((part) => part !== '')
    .join('_');
}

/** Its settings key: "section.sort.current_step" */
export function sectionKey(tab: string, id: string): string {
  return `section.${tab}.${id}`;
}

function parseState(text: string | undefined): boolean | null {
  if (text === 'open' || text === 'on' || text === 'true' || text === '1') return true;
  if (text === 'closed' || text === 'off' || text === 'false' || text === '0') return false;
  return null;
}

/** The open state of every section by key; keys not set: the loaded settings, else defaultOpen() */
export class SectionStore {
  private readonly states = new Map<string, boolean>();

  constructor(private readonly loaded: Settings = Settings.parse(null, false)) {}

  open(key: string): boolean {
    return this.states.get(key) ?? parseState(this.loaded.get(key)) ?? defaultOpen(key);
  }
  set(key: string, open: boolean): void {
    this.states.set(key, open);
  }
  toggle(key: string): void {
    this.set(key, !this.open(key));
  }
  /** Collapse all / Expand all of a panel */
  setAll(keys: readonly string[], open: boolean): void {
    for (const key of keys) this.set(key, open);
  }
  anyOpen(keys: readonly string[]): boolean {
    return keys.some((key) => this.open(key));
  }
  /** Writes the sections set since loading */
  save(settings: Settings): void {
    for (const [key, open] of this.states) settings.set(key, open ? 'open' : 'closed');
  }
}

/** section.<tab>.<id>: the settings keys work as page options (?section.sort.keys=closed) */
export function isSectionOption(name: string): boolean {
  return /^section\.[^.]+\.[^.]+$/.test(name);
}
export function setSectionOption(store: SectionStore, name: string, value: string): boolean {
  const state = parseState(value);
  if (!isSectionOption(name) || state === null) return false;
  store.set(name, state);
  return true;
}

/**
 * How far a card is unfolded (0 closed .. 1 open): it eases over DURATION (the motion-base token) with
 * the panels' ease-out curve, reaches its target exactly and never passes it. The page animates the
 * card with a CSS transition of the same length and curve; this is the model the tests check.
 */
export class Fold {
  private readonly tween: Tween;

  constructor(open = DEFAULT_OPEN) {
    this.tween = new Tween(open ? 1 : 0);
  }
  /** Advances dt seconds towards open or closed (at once with reduced motion); returns the progress */
  step(open: boolean, dt: number, reduced: boolean): number {
    const target = open ? 1 : 0;
    if (reduced) {
      this.tween.jump(target);
    } else {
      this.tween.retarget(target);
      this.tween.step(dt);
    }
    return this.tween.value;
  }
  get progress(): number {
    return this.tween.value;
  }
  get moving(): boolean {
    return this.tween.moving;
  }
}

// The app's sections ------------------------------------------------------------------------------

/** The tab a page's sections belong to ('sort', 'grid', 'graph', 'structures'): pages provide it */
export const SECTION_TAB = new InjectionToken<string>('section tab', { factory: () => 'app' });

export type Panel = 'left' | 'right';

let shared: SectionStore | null = null;
/** Bumped on every change, so templates that read the store update */
const version = signal(0);
/** The sections shown in each panel (their keys), for Collapse all */
const shown = signal<Record<Panel, string[]>>({ left: [], right: [] });

function store(): SectionStore {
  // The saved settings with the address's options (?section.grid.maze=closed)
  shared ??= new SectionStore(startSettings({}));
  return shared;
}

export function isSectionOpen(key: string): boolean {
  version();
  return store().open(key);
}

export function setSectionOpen(key: string, open: boolean): void {
  if (store().open(key) === open) return;
  store().set(key, open);
  store().save(Settings.shared);
  version.update((v) => v + 1);
}

export function showSection(panel: Panel, key: string): void {
  shown.update((s) => ({ ...s, [panel]: [...s[panel], key] }));
}
export function hideSection(panel: Panel, key: string): void {
  shown.update((s) => {
    const keys = [...s[panel]];
    const at = keys.indexOf(key);
    if (at >= 0) keys.splice(at, 1);
    return { ...s, [panel]: keys };
  });
}

/** Whether any section of the panel is open (the Collapse all / Expand all button) */
export function anySectionOpen(panel: Panel): boolean {
  version();
  return store().anyOpen(shown()[panel]);
}
export function setAllSections(panel: Panel, open: boolean): void {
  store().setAll(shown()[panel], open);
  store().save(Settings.shared);
  version.update((v) => v + 1);
}
