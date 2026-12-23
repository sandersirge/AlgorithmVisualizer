import { GRAPH_ALGORITHMS } from '../core/graph-algorithms';
import { ALL_PRESETS, presetName } from '../core/graph';
import { ALL_MAZES, mazeName } from '../core/mazes';
import { GRID_ALGORITHMS, PATH_ALGORITHMS } from '../core/paths';
import { SORT_ALGORITHMS } from '../core/sorts';
import { DATA_STRUCTURES } from '../core/structures';
import { Settings } from './settings';
import type { Shortcut, ShortcutTab } from './toolbar';

/**
 * The search palette (Ctrl+K): what can be found (every registered algorithm, the maze generators, the
 * graph presets and the app's actions), how a query matches and ranks it, and the recently chosen
 * algorithms. The same tables and rules as the desktop app's (src/gui/search.cpp); search.spec.ts
 * mirrors its tests in tests/gui_logic_test.cpp.
 */

export interface SearchEntry {
  /** "sort/quick", "grid/astar", "maze/3", "preset/0", "action/focus_on" */
  id: string;
  kind: 'algorithm' | 'maze' | 'preset' | 'action';
  /** Empty: an action */
  tab: ShortcutTab | '';
  /** "A*" */
  name: string;
  /** The tab's name and the family: "Grid · Informed (heuristic)" */
  detail: string;
  /** Other words it is found by: "mst" */
  aliases: string;
  /** Its description, searched last */
  text: string;
  /** The shortcut that does the same */
  key: string;
}

/** The app's state that decides which actions make sense now */
export interface SearchContext {
  tab: ShortcutTab;
  view: 'animation' | 'race' | 'benchmark';
  dark: boolean;
  standardPalette: boolean;
  reducedMotion: boolean;
  focus: boolean;
  canUndo: boolean;
  canRedo: boolean;
  app: 'web' | 'desktop';
}

/** A run of letters to highlight */
export interface Mark {
  at: number;
  length: number;
}

export interface SearchResult {
  entry: SearchEntry;
  score: number;
  /** The matched letters of the name and of the detail line */
  name: Mark[];
  detail: Mark[];
  /** Above this result (an empty query lists in groups) */
  heading: string;
}

const TABS: readonly { id: ShortcutTab; name: string }[] = [
  { id: 'sort', name: 'Sorting' },
  { id: 'grid', name: 'Grid' },
  { id: 'graph', name: 'Graph' },
  { id: 'structures', name: 'Data structures' },
];

/** The family the graph tab lists the path searches in */
const PATH_FAMILY = 'Shortest path (start to goal)';

/**
 * Other words for a family (first) or an algorithm: abbreviations and common names that its name,
 * family and description do not have
 */
const ALIASES: readonly [of: string, words: string][] = [
  ['Uninformed', 'shortest path pathfinding'],
  ['Informed (heuristic)', 'shortest path pathfinding'],
  ['Grid only', 'shortest path pathfinding'],
  ['Incremental (dynamic)', 'shortest path pathfinding replanning'],
  ['Maze solvers', 'pathfinding labyrinth'],
  ['Shortest path (start to goal)', 'shortest path pathfinding'],
  ['All pairs', 'shortest path apsp'],
  ['Minimum spanning tree', 'mst'],
  ['Directed graphs', 'digraph'],
  ['Walks and tours', 'route'],
  ['Colouring', 'coloring chromatic'],
  ['Flow and matching', 'network'],
  ['Heaps', 'priority queue'],
  ['Search trees', 'ordered set map'],
  ['Hash tables', 'hash map dictionary set'],
  ['Disjoint sets', 'dsu disjoint set'],
  ['Slow on purpose', 'joke'],
  ['bfs', 'bfs'],
  ['dfs', 'dfs'],
  ['greedy', 'gbfs'],
  ['jps', 'jps'],
  ['idastar', 'iterative deepening'],
  ['grid_prim', 'mst minimum'],
  ['grid_kruskal', 'mst minimum'],
  ['grid_boruvka', 'mst minimum'],
  ['grid_components', 'flood fill'],
  ['tarjan', 'strongly connected components'],
  ['kosaraju', 'strongly connected components'],
  ['topological', 'dag order'],
  ['articulation', 'cut vertex'],
  ['hierholzer', 'eulerian circuit'],
  ['bipartite', 'two coloring'],
  ['edmonds_karp', 'maximum flow min cut ford fulkerson'],
  ['dinic', 'maximum flow min cut'],
  ['hopcroft_karp', 'maximum'],
  ['tsp_nearest', 'travelling traveling salesman'],
  ['tsp_2opt', 'travelling traveling salesman two opt'],
  ['pdq', 'pdq'],
  ['intro', 'introspective'],
  ['cocktail', 'bidirectional bubble'],
];

/** The actions, in the order they are listed; search-palette.ts and the desktop app.cpp do them */
const ACTIONS: readonly {
  id: string;
  name: string;
  aliases: string;
  key: string;
  app: Shortcut['app'];
}[] = [
  { id: 'tab_sort', name: 'Go to Sorting', aliases: 'tab switch', key: '', app: 'both' },
  { id: 'tab_grid', name: 'Go to Grid', aliases: 'tab switch pathfinding', key: '', app: 'both' },
  { id: 'tab_graph', name: 'Go to Graph', aliases: 'tab switch', key: '', app: 'both' },
  {
    id: 'tab_structures',
    name: 'Go to Data structures',
    aliases: 'tab switch',
    key: '',
    app: 'both',
  },
  { id: 'play', name: 'Play or pause', aliases: 'start stop run', key: 'Space', app: 'both' },
  {
    id: 'restart',
    name: 'Restart',
    aliases: 'start beginning first rewind',
    key: 'Home',
    app: 'both',
  },
  { id: 'end', name: 'Jump to the end', aliases: 'finish last skip', key: 'End', app: 'both' },
  {
    id: 'random',
    name: 'New random input',
    aliases: 'shuffle seed generate',
    key: 'R',
    app: 'both',
  },
  { id: 'view_animation', name: 'Animation view', aliases: 'steps single', key: '', app: 'both' },
  { id: 'view_race', name: 'Race view', aliases: 'compare side by side', key: '', app: 'both' },
  {
    id: 'view_benchmark',
    name: 'Benchmark view',
    aliases: 'compare measure chart plot',
    key: '',
    app: 'both',
  },
  { id: 'undo', name: 'Undo', aliases: 'back', key: 'Ctrl+Z', app: 'both' },
  { id: 'redo', name: 'Redo', aliases: 'again', key: 'Ctrl+Y', app: 'both' },
  {
    id: 'theme_dark',
    name: 'Dark theme',
    aliases: 'appearance night mode colours colors',
    key: '',
    app: 'both',
  },
  {
    id: 'theme_light',
    name: 'Light theme',
    aliases: 'appearance day mode colours colors',
    key: '',
    app: 'both',
  },
  {
    id: 'palette_safe',
    name: 'Colour-blind safe palette',
    aliases: 'colorblind colors accessibility',
    key: '',
    app: 'both',
  },
  {
    id: 'palette_standard',
    name: 'Standard palette',
    aliases: 'colours colors',
    key: '',
    app: 'both',
  },
  {
    id: 'motion_off',
    name: 'Reduce motion',
    aliases: 'reduced animation accessibility off',
    key: '',
    app: 'both',
  },
  { id: 'motion_on', name: 'Full motion', aliases: 'animation reduce on', key: '', app: 'both' },
  {
    id: 'focus_on',
    name: 'Focus mode',
    aliases: 'full screen fullscreen hide panels zen',
    key: 'Z',
    app: 'both',
  },
  {
    id: 'focus_off',
    name: 'Leave focus mode',
    aliases: 'full screen fullscreen show panels zen exit',
    key: 'Z',
    app: 'both',
  },
  { id: 'fold', name: 'Collapse all sections', aliases: 'fold cards close', key: '', app: 'both' },
  { id: 'unfold', name: 'Expand all sections', aliases: 'unfold cards open', key: '', app: 'both' },
  { id: 'link', name: 'Copy link to this view', aliases: 'share url address', key: '', app: 'web' },
  { id: 'help', name: 'Keyboard shortcuts', aliases: 'keys help hotkeys', key: '?', app: 'both' },
  {
    id: 'tour',
    name: 'Show the tour',
    aliases: 'introduction guide tutorial walkthrough',
    key: '',
    app: 'both',
  },
  {
    id: 'about',
    name: 'About and view settings',
    aliases: 'version help preferences options text size',
    key: 'F1',
    app: 'desktop',
  },
  {
    id: 'about',
    name: 'View settings',
    aliases: 'preferences options text size status bar',
    key: '',
    app: 'web',
  },
];

function applies(id: string, c: SearchContext): boolean {
  const views = c.tab === 'sort' || c.tab === 'grid';
  if (id.startsWith('tab_')) return id.slice(4) !== c.tab;
  if (id.startsWith('view_'))
    return views && id.slice(5) !== c.view && (id !== 'view_benchmark' || c.tab === 'sort');
  if (id === 'restart' || id === 'end' || id === 'random') return c.view !== 'benchmark';
  if (id === 'undo') return c.canUndo;
  if (id === 'redo') return c.canRedo;
  if (id.startsWith('theme_')) return (id === 'theme_dark') !== c.dark;
  if (id.startsWith('palette_')) return (id === 'palette_standard') !== c.standardPalette;
  if (id.startsWith('motion_')) return (id === 'motion_off') !== c.reducedMotion;
  if (id.startsWith('focus_')) return (id === 'focus_on') !== c.focus;
  if (id === 'fold' || id === 'unfold') return !c.focus; // the panels are hidden
  return true;
}

function tabName(tab: string): string {
  return TABS.find((t) => t.id === tab)?.name ?? '';
}

interface Registered {
  id: string;
  name: string;
  family: string;
  description: string;
}

function algorithm(tab: ShortcutTab, a: Registered, family = a.family): SearchEntry {
  return {
    id: `${tab}/${a.id}`,
    kind: 'algorithm',
    tab,
    name: a.name,
    detail: `${tabName(tab)} · ${family}`,
    aliases: ALIASES.filter(([of]) => of === family || of === a.id)
      .map(([, words]) => words)
      .join(' '),
    text: a.description,
    key: '',
  };
}

/** The algorithms of a tab from its registry, as its list shows them */
function algorithms(tab: ShortcutTab): SearchEntry[] {
  const all = (registry: readonly Registered[]): SearchEntry[] =>
    registry.map((a) => algorithm(tab, a));
  switch (tab) {
    case 'sort':
      return all(SORT_ALGORITHMS);
    case 'grid':
      return all(GRID_ALGORITHMS);
    case 'graph':
      return [
        ...PATH_ALGORITHMS.filter((a) => !a.gridOnly).map((a) => algorithm(tab, a, PATH_FAMILY)),
        ...all(GRAPH_ALGORITHMS),
      ];
    default:
      return all(DATA_STRUCTURES);
  }
}

/**
 * Every entry: the algorithms of the current tab, then those of the other tabs, the maze generators,
 * the graph presets and the actions that apply
 */
export function searchEntries(context: SearchContext): SearchEntry[] {
  const others = TABS.filter((t) => t.id !== context.tab);
  return [
    ...algorithms(context.tab),
    ...others.flatMap((t) => algorithms(t.id)),
    ...ALL_MAZES.map((kind, i): SearchEntry => ({
      id: `maze/${i}`,
      kind: 'maze',
      tab: 'grid',
      name: mazeName(kind),
      detail: 'Grid · Maze generator',
      aliases: 'labyrinth',
      text: '',
      key: '',
    })),
    ...ALL_PRESETS.map((preset, i): SearchEntry => ({
      id: `preset/${i}`,
      kind: 'preset',
      tab: 'graph',
      name: presetName(preset),
      detail: 'Graph · Preset',
      aliases: 'example generate',
      text: '',
      key: '',
    })),
    ...ACTIONS.filter(
      (a) => (a.app === 'both' || a.app === context.app) && applies(a.id, context),
    ).map((a): SearchEntry => ({
      id: `action/${a.id}`,
      kind: 'action',
      tab: '',
      name: a.name,
      detail: 'Action',
      aliases: a.aliases,
      text: '',
      key: a.key,
    })),
  ];
}

/** Letters without accents for U+00C0 to U+017F ('.': none) */
const BASE_LETTERS =
  'aaaaaaaceeeeiiiidnooooo.ouuuuytsaaaaaaaceeeeiiiidnooooo.ouuuuyty' +
  'aaaaaaccccccccddddeeeeeeeeeegggggggghhhhiiiiiiiiiiiijjkkklllllll' +
  'lllnnnnnnnnnoooooooorrrrrrssssssssttttttuuuuuuuuuuuuwwyyyzzzzzzs';

/**
 * A text ready to be searched: the folded letters without the gaps, where each came from and which
 * start a word
 */
interface Folded {
  letters: string;
  from: number[];
  starts: boolean[];
}

function folded(text: string): Folded {
  const out: Folded = { letters: '', from: [], starts: [] };
  let gap = true;
  for (let i = 0; i < text.length; i++) {
    const code = text.charCodeAt(i);
    let letter = code < 0x80 ? text[i].toLowerCase() : (BASE_LETTERS[code - 0xc0] ?? '.');
    if (!/[a-z0-9*]/.test(letter)) letter = '.';
    if (letter !== '.') {
      out.letters += letter;
      out.from.push(i);
      out.starts.push(gap);
    }
    gap = letter === '.';
  }
  return out;
}

/** The letters with a space between the words */
const spaced = (text: Folded): string =>
  [...text.letters].map((letter, i) => (i > 0 && text.starts[i] ? ' ' : '') + letter).join('');

const startsAt = (text: Folded, i: number): boolean => text.starts[i] ?? true;

/** The words of a query. "star" alone belongs to the word before it: "theta star" is "Theta*". */
function words(query: string): string[] {
  const all = folded(query);
  const out: string[] = [];
  for (const word of spaced(all).split(' ')) {
    if (word === 'star' && out.length > 0) out[out.length - 1] += word;
    else if (word !== '') out.push(word);
  }
  return out;
}

/**
 * Text as it is compared: lower case, without accents, only letters, digits and '*'. Everything else
 * separates words.
 */
export function fold(text: string): string {
  return spaced(folded(text));
}

/** How a word fits a field, worst first */
enum Fit {
  None,
  Inside,
  Start,
  Word,
}

/**
 * The best place of a word in a text. Words of the text count as joined, so "quicksort" is found in
 * "Quick sort".
 */
function findWord(text: Folded, word: string): { fit: Fit; at: number } {
  let best = { fit: Fit.None, at: 0 };
  for (let at = text.letters.indexOf(word); at >= 0; at = text.letters.indexOf(word, at + 1)) {
    const fit = !startsAt(text, at)
      ? Fit.Inside
      : startsAt(text, at + word.length)
        ? Fit.Word
        : Fit.Start;
    if (fit > best.fit) best = { fit, at };
  }
  return best;
}

/** The letters of a word in order in a text, the first at the start of a word; null: not there */
function inOrder(text: Folded, word: string): number[] | null {
  for (let start = 0; start < text.letters.length; start++) {
    if (!text.starts[start] || text.letters[start] !== word[0]) continue;
    const at = [start];
    for (let i = start + 1; i < text.letters.length && at.length < word.length; i++) {
      if (text.letters[i] === word[at.length]) at.push(i);
    }
    if (at.length === word.length) return at;
  }
  return null;
}

/** Scores of one word, by where it was found */
const NAME_WORD = 90;
const NAME_START = 80;
const NAME_INSIDE = 60;
const NAME_FIRST = 5; // more when the name starts with it
const ALIAS_WORD = 92; // "bfs" is Breadth-first search before Bidirectional BFS
const ALIAS_START = 65;
const FAMILY = 50;
const TAB = 40;
const TEXT = 20;
const IN_ORDER = 10;
const WHOLE_NAME = 50; // more when the query is the whole name
const CURRENT_TAB = 60; // more for the algorithms of the tab shown now
/** Shorter words are not looked for in descriptions */
const TEXT_LETTERS = 4;

interface WordMatch {
  score: number;
  name: number[];
  detail: number[];
}

const run = (at: number, length: number): number[] => Array.from({ length }, (_, i) => at + i);

function matchName(name: Folded, word: string): WordMatch {
  const { fit, at } = findWord(name, word);
  if (fit === Fit.None || (fit === Fit.Inside && word.length < 2))
    return { score: 0, name: [], detail: [] };
  const score = fit === Fit.Word ? NAME_WORD : fit === Fit.Start ? NAME_START : NAME_INSIDE;
  return { score: score + (at === 0 ? NAME_FIRST : 0), name: run(at, word.length), detail: [] };
}

/** The source ranges of matched letters, neighbours joined */
function marks(text: Folded, letters: number[]): Mark[] {
  const out: Mark[] = [];
  for (const letter of [...letters].sort((a, b) => a - b)) {
    const at = text.from[letter];
    const last = out.at(-1);
    if (last && last.at + last.length >= at) last.length = Math.max(last.length, at + 1 - last.at);
    else out.push({ at, length: 1 });
  }
  return out;
}

/**
 * How well an entry matches a query; null = not. Every word of the query must match somewhere: the
 * name (a word, the start of one, inside one), an alias, the family, the tab, the description, or the
 * letters of the name in order. The worst word counts most. "star" at the end of a word, or as a word
 * of its own, also means "*".
 */
export function matchEntry(entry: SearchEntry, query: string): SearchResult | null {
  const wanted = words(query);
  if (wanted.length === 0) return null;
  const name = folded(entry.name);
  const detail = folded(entry.detail);
  const aliases = folded(entry.aliases);
  const text = folded(entry.text);
  const tabLetters = folded(tabName(entry.tab)).letters.length;
  const nameLetters: number[] = [];
  const detailLetters: number[] = [];
  let worst = 1000;
  let sum = 0;
  let joined = '';
  for (const word of wanted) {
    let best = matchName(name, word);
    let used = word;
    if (word.endsWith('star')) {
      const star = word.slice(0, -4) + '*'; // "dstar" for "D*"
      const other = matchName(name, star);
      if (other.score > best.score) {
        best = other;
        used = star;
      }
    }
    joined += used;
    // The letters found in the name stay marked
    const consider = (score: number): void => {
      best.score = Math.max(best.score, score);
    };
    const alias = findWord(aliases, word).fit;
    consider(alias === Fit.Word ? ALIAS_WORD : alias === Fit.Start ? ALIAS_START : 0);
    const found = findWord(detail, word);
    if (found.fit >= Fit.Start && best.name.length === 0) {
      consider(found.at >= tabLetters ? FAMILY : TAB);
      best.detail = run(found.at, word.length); // also when an alias counts more
    }
    if (word.length >= TEXT_LETTERS && findWord(text, word).fit >= Fit.Start) consider(TEXT);
    if (best.score === 0 && word.length >= 2) {
      const letters = inOrder(name, word);
      if (letters) best = { score: IN_ORDER, name: letters, detail: [] };
    }
    if (best.score === 0) return null;
    worst = Math.min(worst, best.score);
    sum += best.score;
    nameLetters.push(...best.name);
    detailLetters.push(...best.detail);
  }
  return {
    entry,
    score:
      10 * worst + Math.trunc(sum / wanted.length) + (joined === name.letters ? WHOLE_NAME : 0),
    name: marks(name, nameLetters),
    detail: marks(detail, detailLetters),
    heading: '',
  };
}

/**
 * The results for a query, best first (equal scores keep the order of the entries); the current tab's
 * algorithms go before equally good ones of other tabs. An empty query: the recently chosen
 * algorithms, then the current tab's.
 */
export function search(
  entries: readonly SearchEntry[],
  query: string,
  recent: readonly string[],
  tab: ShortcutTab,
): SearchResult[] {
  if (words(query).length === 0) {
    const listed = (group: SearchEntry[], heading: string): SearchResult[] =>
      group.map((entry, i) => ({
        entry,
        score: 0,
        name: [],
        detail: [],
        heading: i === 0 ? heading : '',
      }));
    const recents = recent
      .map((id) => entries.find((e) => e.id === id))
      .filter((e) => e !== undefined);
    const rest = entries.filter(
      (e) => e.kind === 'algorithm' && e.tab === tab && !recent.includes(e.id),
    );
    return [...listed(recents, 'Recent'), ...listed(rest, tabName(tab))];
  }
  return entries
    .map((entry) => matchEntry(entry, query))
    .filter((result) => result !== null)
    .map((result) => {
      const here = result.entry.kind === 'algorithm' && result.entry.tab === tab;
      return { ...result, score: result.score + (here ? CURRENT_TAB : 0) };
    })
    .sort((a, b) => b.score - a.score);
}

/** The recently chosen algorithms, newest first (setting search.recent: "grid/astar,sort/quick") */
export const MAX_RECENT = 5;

export function loadRecent(settings: Settings): string[] {
  const ids = settings.getString('search.recent', '').split(',');
  return [...new Set(ids.filter((id) => id !== ''))].slice(0, MAX_RECENT);
}
export function saveRecent(recent: readonly string[], settings: Settings): void {
  settings.set('search.recent', recent.join(','));
}
export function remember(recent: readonly string[], id: string): string[] {
  return [id, ...recent.filter((r) => r !== id)].slice(0, MAX_RECENT);
}

/**
 * The list's keys: the selection after moving by `step` (one line wraps around, a page stops at the
 * ends)
 */
export function moveSelection(selected: number, step: number, count: number): number {
  if (count <= 0) return 0;
  if (Math.abs(step) === 1) return (selected + step + count) % count;
  return Math.min(Math.max(selected + step, 0), count - 1);
}

/** The alias and action tables as text, and its FNV-1a hash: the same as the desktop app's */
export function searchListing(): string {
  let text = '';
  for (const [of, words] of ALIASES) text += `${of}|${words}\n`;
  for (const a of ACTIONS) text += `${a.id}|${a.name}|${a.aliases}|${a.key}|${a.app}\n`;
  return text;
}
export function searchListingHash(): number {
  let hash = 0x811c9dc5;
  for (const byte of new TextEncoder().encode(searchListing()))
    hash = Math.imul(hash ^ byte, 0x01000193) >>> 0;
  return hash;
}
