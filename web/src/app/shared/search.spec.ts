// The search palette: what is found for a query, the order, the highlighted letters, the recent list and
// the actions. Mirrors testSearch in tests/gui_logic_test.cpp (the same table and hash).
import { describe, expect, it } from 'vitest';
import { GRAPH_ALGORITHMS } from '../core/graph-algorithms';
import { ALL_PRESETS } from '../core/graph';
import { ALL_MAZES } from '../core/mazes';
import { GRID_ALGORITHMS, PATH_ALGORITHMS } from '../core/paths';
import { SORT_ALGORITHMS } from '../core/sorts';
import { DATA_STRUCTURES } from '../core/structures';
import {
  Mark,
  SearchContext,
  fold,
  loadRecent,
  moveSelection,
  remember,
  saveRecent,
  search,
  searchEntries,
  searchListingHash,
} from './search';
import { Settings } from './settings';
import type { ShortcutTab } from './toolbar';

const context = (change: Partial<SearchContext> = {}): SearchContext => ({
  tab: 'sort',
  view: 'animation',
  dark: true,
  standardPalette: true,
  reducedMotion: false,
  focus: false,
  canUndo: false,
  canRedo: false,
  app: 'desktop',
  ...change,
});

/** Tab, query and the first results (all of them when there are no more) */
const CASES: [ShortcutTab, string, string][] = [
  ['sort', 'a*', 'grid/astar graph/astar grid/weighted_astar'],
  ['graph', 'a*', 'graph/astar grid/astar graph/weighted_astar'],
  ['sort', 'astar', 'grid/astar graph/astar'],
  ['sort', 'dstar', 'grid/dstar_lite graph/dstar_lite'],
  ['sort', 'D star LITE', 'grid/dstar_lite graph/dstar_lite'],
  ['sort', 'theta star', 'grid/theta_star'],
  ['sort', 'boruvka', 'graph/boruvka grid/grid_boruvka'],
  ['graph', 'Borůvka', 'graph/boruvka grid/grid_boruvka'],
  ['grid', 'prim', 'grid/grid_prim graph/prim maze/1'],
  ['sort', 'quick 3', 'sort/quick3'],
  ['sort', '3 QUICK', 'sort/quick3'],
  ['grid', 'quicksort', 'sort/quick sort/quick3 sort/dual_pivot_quick sort/pdq'],
  ['sort', 'sort merge', 'sort/merge sort/inplace_merge'],
  ['sort', 'sel', 'sort/selection'],
  ['sort', 'bidir dij', 'grid/bidijkstra graph/bidijkstra'],
  ['graph', 'dijkstra', 'graph/dijkstra grid/dijkstra graph/bidijkstra'],
  ['sort', 'bfs', 'grid/bfs graph/bfs grid/bidirectional_bfs'],
  ['graph', 'mst', 'graph/prim graph/kruskal graph/boruvka grid/grid_prim'],
  ['sort', 'shortest path', 'grid/bfs grid/dfs'],
  ['graph', 'shortest path', 'graph/bfs graph/dfs'],
  ['sort', 'max flow', 'graph/edmonds_karp graph/dinic'],
  ['sort', 'salesman', 'graph/tsp_nearest graph/tsp_2opt'],
  ['sort', 'priority queue', 'structures/binary_heap'],
  ['structures', 'heap', 'structures/binary_heap sort/heap'],
  ['sort', 'grid a*', 'grid/astar grid/weighted_astar'],
  ['sort', 'qsrt', 'sort/quick sort/quick3'],
  ['sort', 'eller', 'maze/11'],
  ['sort', 'bipartite', 'preset/7 graph/bipartite'],
  ['sort', 'race', 'action/view_race'],
  ['sort', 'light', 'action/theme_light'],
  ['sort', 'fullscreen', 'action/focus_on'],
  ['sort', 'tour', 'action/tour'],
  ['sort', 'go to', 'action/tab_grid action/tab_graph action/tab_structures'],
  ['sort', 'xyzzy', ''],
];

const ids = (tab: ShortcutTab, query: string, recent: string[] = []): string[] =>
  search(searchEntries(context({ tab })), query, recent, tab).map((r) => r.entry.id);

describe('search', () => {
  it('has the tables of the desktop app', () => {
    expect(searchListingHash().toString(16)).toBe('81daf4ac');
  });

  it.each(CASES)('in %s: "%s"', (tab, query, first) => {
    const got = ids(tab, query);
    expect(got.slice(0, Math.max(1, first.split(' ').length)).join(' ')).toBe(first);
  });

  it('lists every registered algorithm once per tab, mazes and presets', () => {
    const entries = searchEntries(context());
    const count = (kind: string): number => entries.filter((e) => e.kind === kind).length;
    expect(new Set(entries.map((e) => e.id)).size).toBe(entries.length);
    expect(count('algorithm')).toBe(
      SORT_ALGORITHMS.length +
        GRID_ALGORITHMS.length +
        PATH_ALGORITHMS.filter((a) => !a.gridOnly).length +
        GRAPH_ALGORITHMS.length +
        DATA_STRUCTURES.length,
    );
    expect(count('maze')).toBe(ALL_MAZES.length);
    expect(count('preset')).toBe(ALL_PRESETS.length);
    // Every algorithm is the first result for its whole name in its tab
    for (const e of entries.filter((x) => x.kind === 'algorithm'))
      expect(ids(e.tab as ShortcutTab, e.name)[0], e.id).toBe(e.id);
  });

  it('marks the matched letters', () => {
    const marks = (query: string, id: string): { name: Mark[]; detail: Mark[] } => {
      const r = search(searchEntries(context()), query, [], 'sort').find((x) => x.entry.id === id)!;
      return { name: r.name, detail: r.detail };
    };
    const mark = (at: number, length: number): Mark => ({ at, length });
    expect(marks('quick 3', 'sort/quick3').name).toEqual([mark(0, 1), mark(6, 5)]);
    expect(marks('quicksort', 'sort/quick').name).toEqual([mark(0, 5), mark(6, 4)]);
    expect(marks('dstar', 'grid/dstar_lite').name).toEqual([mark(0, 2)]);
    expect(marks('flow', 'graph/edmonds_karp').name).toEqual([mark(18, 4)]); // an alias too
    expect(marks('path', 'graph/dijkstra').detail).toEqual([mark(17, 4)]);
    expect(marks('qsrt', 'sort/quick').name).toEqual([mark(0, 1), mark(6, 1), mark(8, 2)]);
    expect(marks('bubble exch', 'sort/bubble')).toEqual({
      name: [mark(0, 6)],
      detail: [mark(10, 4)],
    });
  });

  it('folds case, accents and punctuation', () => {
    expect(fold('  Borůvka–ŽÁK  D* (Lite)_2')).toBe('boruvka zak d* lite 2');
    expect(fold('×÷ …')).toBe('');
  });

  it('starts with the recent algorithms, then the current tab', () => {
    const list = search(
      searchEntries(context()),
      '  ',
      ['grid/astar', 'sort/quick', 'grid/gone'],
      'sort',
    );
    expect(list.slice(0, 3).map((r) => r.entry.id)).toEqual([
      'grid/astar',
      'sort/quick',
      'sort/bubble',
    ]);
    expect(list.slice(0, 4).map((r) => r.heading)).toEqual(['Recent', '', 'Sorting', '']);
    expect(list.length).toBe(1 + SORT_ALGORITHMS.length);
  });

  it('remembers five, newest first', () => {
    let recent: string[] = [];
    for (const id of ['a/1', 'a/2', 'a/3', 'a/4', 'a/5', 'a/6', 'a/3'])
      recent = remember(recent, id);
    expect(recent.join(' ')).toBe('a/3 a/6 a/5 a/4 a/2');
    const settings = Settings.parse(null, false);
    saveRecent(recent, settings);
    expect(settings.get('search.recent')).toBe('a/3,a/6,a/5,a/4,a/2');
    expect(loadRecent(settings)).toEqual(recent);
    settings.set('search.recent', ',x/1,,x/1,x/2,x/3,x/4,x/5,x/6');
    expect(loadRecent(settings).join(' ')).toBe('x/1 x/2 x/3 x/4 x/5');
  });

  it('offers the actions that apply', () => {
    const has = (change: Partial<SearchContext>): string =>
      searchEntries(context(change))
        .filter((e) => e.kind === 'action')
        .map((e) => e.id.slice(7))
        .join(' ');
    expect(has({})).toBe(
      'tab_grid tab_graph tab_structures play restart end random view_race view_benchmark ' +
        'theme_light palette_safe motion_off focus_on fold unfold help tour about',
    );
    expect(
      has({
        tab: 'graph',
        dark: false,
        standardPalette: false,
        reducedMotion: true,
        focus: true,
        canUndo: true,
        canRedo: true,
        app: 'web',
      }),
    ).toBe(
      'tab_sort tab_grid tab_structures play restart end random undo redo theme_dark ' +
        'palette_standard motion_on focus_off link help tour about',
    );
    expect(has({ view: 'benchmark' })).toContain('play view_animation view_race theme');
    expect(has({ tab: 'grid', view: 'race' })).toContain('random view_animation theme');
  });

  it('moves the selection', () => {
    expect(moveSelection(0, -1, 5)).toBe(4);
    expect(moveSelection(4, 1, 5)).toBe(0);
    expect(moveSelection(1, 8, 5)).toBe(4);
    expect(moveSelection(3, -8, 5)).toBe(0);
    expect(moveSelection(0, 1, 0)).toBe(0);
  });
});
