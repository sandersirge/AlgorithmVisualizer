// The toolbar above the drawing and the shortcut list: the same checks as testToolbar in
// tests/gui_logic_test.cpp
import { describe, expect, it } from 'vitest';
import {
  EdgeDraft,
  GRAPH_ITEMS,
  GRID_ITEMS,
  GraphTool,
  Press,
  ShortcutTab,
  byKey,
  fitTools,
  graphHint,
  gridHint,
  iconPath,
  isGraphTool,
  isGridTool,
  listingHash,
  pressAction,
  shortcuts,
  singleKeys,
} from './toolbar';

describe('toolbar', () => {
  it('does with a press what the tool says', () => {
    // On a node, on an edge, on empty space; the Select tool keeps every mouse gesture
    const cases: [GraphTool, Press, Press, Press][] = [
      ['select', 'dragNode', 'editEdge', 'addNode'],
      ['node', 'dragNode', 'addNode', 'addNode'],
      ['edge', 'draftEdge', 'draftEdge', 'draftEdge'],
      ['delete', 'deleteNode', 'deleteEdge', 'none'],
      ['start', 'setStart', 'none', 'none'],
      ['goal', 'setGoal', 'none', 'none'],
    ];
    for (const [tool, node, edge, empty] of cases) {
      expect(pressAction(tool, true, false, true), tool).toBe(node);
      expect(pressAction(tool, false, true, true), tool).toBe(edge);
      expect(pressAction(tool, false, false, true), tool).toBe(empty);
      expect(isGraphTool(tool)).toBe(true);
      expect(graphHint(tool)).not.toBe('');
    }
    // No node is added outside the frame, and an action is not a tool
    expect(pressAction('select', false, false, false)).toBe('none');
    expect(pressAction('node', false, false, false)).toBe('none');
    expect(isGraphTool('layout')).toBe(false);
  });

  it('makes an edge by dragging or by two taps', () => {
    const draft = new EdgeDraft();
    draft.press(2);
    expect([draft.active, draft.waiting, draft.from]).toEqual([true, false, 2]);
    expect(draft.release(5)).toBe(5);
    draft.cancel();
    draft.press(2);
    expect(draft.release(2)).toBe(-1);
    expect([draft.waiting, draft.from]).toEqual([true, 2]);
    draft.press(5);
    expect(draft.from).toBe(2);
    expect(draft.release(5)).toBe(5);
    draft.cancel();
    // The same node again, a tap beside the nodes and a drop beside them all cancel
    draft.press(2);
    draft.release(2);
    draft.press(2);
    expect([draft.release(2), draft.active]).toEqual([-1, false]);
    draft.press(2);
    draft.release(2);
    draft.press(-1);
    expect([draft.release(-1), draft.active]).toEqual([-1, false]);
    draft.press(2);
    expect([draft.release(-1), draft.active]).toEqual([-1, false]);
    draft.press(-1);
    expect([draft.release(3), draft.active]).toEqual([-1, false]);
  });

  it('moves the least important buttons of a narrow bar into the More menu', () => {
    for (const items of [GRAPH_ITEMS, GRID_ITEMS]) {
      const labelled = items.map(() => 70);
      const compact = items.map(() => 28);
      const wide = fitTools(items, labelled, compact, 5000, 2, 14, 28);
      expect([wide.labels, wide.overflow]).toEqual([true, false]);
      let last = 0;
      for (let width = 1200; width > 0; width -= 5) {
        const fit = fitTools(items, labelled, compact, width, 2, 14, 28);
        const shown = items.filter((_, i) => fit.shown[i]);
        const hidden = items.filter((_, i) => !fit.shown[i]);
        // Never a tool or the "?" button, and the lowest priority first
        expect(hidden.every((i) => i.keep > 0)).toBe(true);
        const hiddenKeep = Math.max(0, ...hidden.map((i) => i.keep));
        const shownKeep = Math.min(99, ...shown.filter((i) => i.keep > 0).map((i) => i.keep));
        expect(hiddenKeep).toBeLessThan(shownKeep);
        expect(hiddenKeep).toBeGreaterThanOrEqual(last);
        expect(fit.overflow).toBe(hiddenKeep > 0);
        const dividers = shown.filter((i, k) => k > 0 && shown[k - 1].group !== i.group).length;
        const used =
          shown.length * (fit.labels ? 70 : 28) +
          (shown.length - 1) * 2 +
          dividers * 14 +
          (fit.overflow ? 30 : 0);
        // Once only the tools are left nothing more can go
        if (shownKeep < 99) expect(used).toBeLessThanOrEqual(width);
        last = hiddenKeep;
      }
      expect(last).toBeGreaterThan(0);
    }
  });

  it('has the same tables as the desktop app', () => {
    // gui_logic_test.cpp has the same hash: change both tables together
    expect(listingHash()).toBe(0xa1d89da2);
  });

  it('gives no key two meanings in a tab', () => {
    const tabs: ShortcutTab[] = ['sort', 'grid', 'graph', 'structures'];
    for (const tab of tabs) {
      for (const app of ['desktop', 'web'] as const) {
        const rows = shortcuts(tab, app);
        expect(rows.every((s) => s.what && s.group)).toBe(true);
        // The quiz takes 1 to 4 while it waits, before the tab
        const of = (list: typeof rows): string[] => list.flatMap((s) => singleKeys(s.keys));
        const keys = of(rows.filter((s) => s.group !== 'Mouse' && s.group !== 'Quiz'));
        const mouse = rows.filter((s) => s.group === 'Mouse').map((s) => s.keys);
        expect(keys, tab).toContain('R');
        expect(keys, tab).toContain('?');
        expect(new Set(keys).size, `${tab}: ${keys.join(' ')}`).toBe(keys.length);
        expect(new Set(mouse).size).toBe(mouse.length);
      }
    }
    expect(singleKeys('1–4')).toEqual(['1', '2', '3', '4']);
    expect(singleKeys('Shift+← Shift+→')).toHaveLength(2);
  });

  it('finds the items by their keys and draws their icons', () => {
    for (const items of [GRAPH_ITEMS, GRID_ITEMS]) {
      for (const item of items) {
        expect(item.label && item.tip, item.id).toBeTruthy();
        if (item.kind !== 'value') expect(iconPath(item.icon)).toMatch(/^[ML0-9a. -]+$/);
        if (item.key.length === 1 && item.id !== 'help')
          expect(byKey(items, item.key.toLowerCase())).toBe(item);
      }
    }
    expect(iconPath('O0 0 6 M1 2 L3 4')).toBe('M-6 0 a6 6 0 1 0 12 0 a6 6 0 1 0 -12 0 M1 2 L3 4');
    for (const item of GRID_ITEMS.filter((i) => i.kind === 'tool')) {
      expect(isGridTool(item.id) && gridHint(item.id)).toBeTruthy();
    }
  });
});
