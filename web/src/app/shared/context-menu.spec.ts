// The right-click menus: the same checks as testContextMenuTable and testContextMenus in
// tests/gui_logic_test.cpp, and the web menu's own keys, focus and long press
import { ComponentFixture, TestBed } from '@angular/core/testing';
import { afterEach, beforeEach, describe, expect, it, vi } from 'vitest';
import { Graph } from '../core/graph';
import { Grid } from '../core/grid';
import { GraphPage } from '../graph/graph-page';
import { GridPage } from '../grid/grid-page';
import { Scenario } from '../core/scenario';
import {
  LONG_PRESS,
  MENUS,
  MenuPress,
  MenuState,
  MenuTarget,
  NO_STATE,
  menuByKey,
  menuEnabled,
  menuLabel,
  menuListingHash,
} from './context-menu';

describe('context menu table', () => {
  it('is the same as the desktop app', () => {
    // gui_logic_test.cpp has the same hash: change both tables together
    expect(menuListingHash()).toBe(0x4e8c3b04);
  });

  it('lists and enables what applies', () => {
    const labels = (target: MenuTarget, state: Partial<MenuState>): string => {
      const s = { ...NO_STATE, ...state };
      return MENUS[target].items
        .map((i) => (menuEnabled(i.id, s) ? '' : '-') + menuLabel(i, s))
        .join(', ');
    };
    expect(labels('node', { isStart: true, nodes: 3 })).toBe(
      '-Set as start, Set as goal, Add edge from here, Delete node',
    );
    expect(labels('edge', {})).toBe('Weight, -Reverse direction, Delete edge');
    expect(labels('empty', { canUndo: true, inside: true })).toBe(
      'Add node here, Undo, -Redo, -Arrange nodes, -Fit view',
    );
    expect(labels('cell', { wall: true, anyWalls: true })).toBe(
      'Set start here, Set goal here, Remove wall, Set weight, Clear walls, -Clear weights, -Undo, -Redo',
    );
    expect(labels('cell', { agent: true, weight: 1 })).toBe(
      'Set start here, Set goal here, -Make wall, Set weight, -Clear walls, -Clear weights, -Undo, -Redo',
    );
    expect(menuByKey('edge', 'Delete')?.id).toBe('delete_edge');
    expect(menuByKey('cell', 'Delete') ?? menuByKey('node', '')).toBeUndefined();
  });

  it('takes a press that did not move as a click', () => {
    const press = new MenuPress();
    expect(press.up()).toBe(false);
    press.down(10, 10);
    expect([press.active, press.far(12, 12), press.far(14, 10)]).toEqual([true, false, true]);
    expect([press.up(), press.active, press.up()]).toEqual([true, false, false]);
    press.down(10, 10);
    press.cancel();
    expect(press.up()).toBe(false);
  });
});

/** What the tests reach into of either page */
interface Page {
  loadScenario(scenario: Scenario, notes: string[]): string;
  scenario(): Scenario | null;
  canUndo(): boolean;
  setView?(view: 'race'): void;
}

describe('context menus of the tabs', () => {
  let fixture: ComponentFixture<unknown>;

  // A 1000x700 drawing in a DOM without layout
  beforeEach(() => {
    vi.useFakeTimers({ toFake: ['setTimeout', 'clearTimeout'] });
    vi.stubGlobal(
      'ResizeObserver',
      class {
        observe(): void {}
        disconnect(): void {}
      },
    );
    const rect = {
      x: 0,
      y: 0,
      left: 0,
      top: 0,
      right: 1000,
      bottom: 700,
      width: 1000,
      height: 700,
    };
    vi.spyOn(HTMLCanvasElement.prototype, 'getBoundingClientRect').mockReturnValue(rect as DOMRect);
    vi.spyOn(HTMLCanvasElement.prototype, 'getContext').mockReturnValue(null);
    vi.spyOn(HTMLCanvasElement.prototype, 'clientWidth', 'get').mockReturnValue(1000);
    vi.spyOn(HTMLCanvasElement.prototype, 'clientHeight', 'get').mockReturnValue(700);
  });
  afterEach(() => {
    fixture.destroy();
    vi.useRealTimers();
    vi.unstubAllGlobals();
    vi.restoreAllMocks();
  });

  const root = (): HTMLElement => fixture.nativeElement as HTMLElement;
  const pointer = (
    type: string,
    [x, y]: [number, number],
    button = 2,
    pointerType = 'mouse',
    pointerId = 1,
  ): void => {
    const init = { clientX: x, clientY: y, button, pointerType, pointerId, bubbles: true };
    root().querySelector('canvas')!.dispatchEvent(new PointerEvent(type, init));
    fixture.detectChanges();
  };
  const finger = (type: string, at: [number, number], id = 1): void =>
    pointer(type, at, 0, 'touch', id);
  const menu = (): HTMLElement | null => root().querySelector('[role="menu"]');
  const item = (label: string): HTMLElement =>
    [...menu()!.querySelectorAll<HTMLElement>('button')].find(
      (b) => b.querySelector('span')?.textContent === label || b.ariaLabel === label,
    )!;
  const choose = (label: string): void => {
    item(label).click();
    fixture.detectChanges();
  };
  const key = (name: string, init: KeyboardEventInit = {}): void => {
    const target = document.activeElement ?? document.body;
    target.dispatchEvent(new KeyboardEvent('keydown', { key: name, bubbles: true, ...init }));
    fixture.detectChanges();
  };
  const open = (type: typeof GraphPage | typeof GridPage, scenario: Scenario): Page => {
    fixture = TestBed.createComponent<unknown>(type);
    document.body.append(root());
    fixture.detectChanges();
    const page = fixture.componentInstance as Page;
    expect(page.loadScenario(scenario, [])).toBe('');
    fixture.detectChanges();
    return page;
  };

  describe('graph', () => {
    let page: Page;
    const graph = (): Graph => {
      const input = page.scenario()!.input;
      return input.tab === 'graph' ? input.graph : new Graph();
    };
    const a: [number, number] = [300, 350];
    const b: [number, number] = [700, 350];
    const middle: [number, number] = [500, 350];
    const empty: [number, number] = [500, 600];

    beforeEach(() => {
      const start = new Graph();
      start.setDirected(true);
      page = open(GraphPage, { algorithm: 'bfs', step: 0, input: { tab: 'graph', graph: start } });
      for (const at of [a, b]) {
        pointer('pointerdown', at, 0);
        pointer('pointerup', at, 0);
      }
      expect(graph().nodeCount()).toBe(2);
    });

    it('keeps the right-drag and opens a menu on a right click', () => {
      pointer('pointerdown', a);
      pointer('pointermove', middle);
      pointer('pointerup', b);
      expect([graph().edgeCount(), menu()]).toEqual([1, null]);
      pointer('pointerdown', a);
      pointer('pointermove', middle);
      pointer('pointerup', a);
      expect([graph().edgeCount(), menu()]).toEqual([1, null]);
      pointer('pointerdown', middle);
      expect(menu()).toBeNull();
      pointer('pointerup', middle);
      expect(menu()!.querySelector('.title')!.textContent).toBe('Edge A → B');
      const field = menu()!.querySelector('input')!;
      field.value = '2000';
      field.dispatchEvent(new Event('change'));
      expect(graph().edges()[0].weight).toBe(999);
      choose('Reverse direction');
      expect(
        graph()
          .edges()
          .map((e) => [e.from, e.to]),
      ).toEqual([[1, 0]]);
      expect(menu()).toBeNull();
    });

    it('carries out the items of a node and of empty space', () => {
      pointer('pointerdown', b);
      pointer('pointerup', [702, 351]);
      expect(menu()!.querySelector('.title')!.textContent).toBe('Node B');
      choose('Set as goal');
      expect(graph().goal()).toBe(1);
      pointer('pointerdown', b);
      pointer('pointerup', b);
      expect(item('Set as goal').getAttribute('aria-disabled')).toBe('true');
      choose('Add edge from here');
      pointer('pointerdown', a, 0);
      pointer('pointerup', a, 0);
      expect(
        graph()
          .edges()
          .map((e) => [e.from, e.to]),
      ).toEqual([[1, 0]]);
      pointer('pointerdown', empty);
      pointer('pointerup', empty);
      expect(menu()!.querySelector('.title')).toBeNull();
      expect(item('Redo').getAttribute('aria-disabled')).toBe('true');
      choose('Add node here');
      expect(graph().nodeCount()).toBe(3);
      pointer('pointerdown', empty);
      pointer('pointerup', empty);
      key('Delete'); // the shortcut beside Delete node
      expect([graph().nodeCount(), menu()]).toEqual([2, null]);
    });

    it('closes the click card, and is closed by a click that adds no node', () => {
      pointer('pointerdown', a, 0);
      pointer('pointerup', a, 0);
      expect(root().querySelector('.popover')).not.toBeNull();
      pointer('pointerdown', a);
      pointer('pointerup', a);
      expect(root().querySelector('.popover')).toBeNull();
      expect(menu()).not.toBeNull();
      pointer('pointerdown', empty, 0);
      pointer('pointerup', empty, 0);
      expect([menu(), graph().nodeCount()]).toEqual([null, 2]);
    });

    it('moves with the keys and gives the focus back', () => {
      const button = document.createElement('button');
      root().append(button);
      button.focus();
      pointer('pointermove', a);
      key('F10', { shiftKey: true });
      expect(document.activeElement).toBe(item('Set as start'));
      key('ArrowDown');
      expect(document.activeElement).toBe(item('Set as goal'));
      key('End');
      expect(document.activeElement).toBe(item('Delete node'));
      key('ArrowDown');
      expect(document.activeElement).toBe(item('Set as start'));
      key('ArrowUp');
      key('Home');
      expect(document.activeElement).toBe(item('Set as start'));
      key('Escape');
      expect([menu(), document.activeElement]).toEqual([null, button]);
    });

    it('closes when the window changes or the page scrolls', () => {
      const changes: [EventTarget, string][] = [
        [window, 'resize'],
        [document, 'scroll'],
        [root().querySelector('canvas')!, 'wheel'],
      ];
      for (const [target, type] of changes) {
        pointer('pointerdown', a);
        pointer('pointerup', a);
        expect(menu(), type).not.toBeNull();
        target.dispatchEvent(new Event(type, { bubbles: true }));
        fixture.detectChanges();
        expect(menu(), type).toBeNull();
      }
    });

    it('opens on a long press, which adds no node', () => {
      finger('pointerdown', empty);
      finger('pointermove', [504, 603]);
      vi.advanceTimersByTime(LONG_PRESS - 1);
      fixture.detectChanges();
      expect(menu()).toBeNull();
      vi.advanceTimersByTime(1);
      fixture.detectChanges();
      expect(item('Add node here')).toBeDefined();
      finger('pointermove', b);
      finger('pointerup', b);
      expect([graph().nodeCount(), menu() !== null]).toEqual([2, true]);
      key('Escape');
      // Moved, or with a second finger: none
      finger('pointerdown', empty);
      finger('pointermove', [520, 600]);
      vi.advanceTimersByTime(LONG_PRESS);
      finger('pointerup', [520, 600]);
      finger('pointerdown', empty);
      finger('pointerdown', a, 2);
      vi.advanceTimersByTime(LONG_PRESS);
      finger('pointerup', empty);
      finger('pointerup', a, 2);
      expect([graph().nodeCount(), menu()]).toEqual([2, null]);
    });
  });

  describe('grid', () => {
    let page: Page;
    let before: Grid;
    const grid = (): Grid => {
      const input = page.scenario()!.input;
      return input.tab === 'grid' ? input.grid : new Grid(2, 2);
    };
    // The corner cell of the 11x7 grid and its right neighbour
    const first: [number, number] = [60, 90];
    const second: [number, number] = [150, 90];
    const load = (algorithm: string, step = 0): void => {
      before = new Grid(11, 7);
      before.setWeight(0, 5);
      before.setWeight(1, Grid.WALL);
      const input = { tab: 'grid' as const, grid: before, heuristic: 0, weightTenths: 20 };
      page = open(GridPage, { algorithm, step, input });
      (page as unknown as { undoStack: Grid[] }).undoStack = [];
      (page as unknown as { updateHistory(): void }).updateHistory();
    };
    const rightClick = (at = first): void => {
      pointer('pointerdown', at);
      pointer('pointerup', at);
    };

    it('edits nothing on a right press and opens the menu', () => {
      load('bfs');
      pointer('pointerdown', first);
      pointer('pointermove', [66, 90]);
      expect(grid().equals(before)).toBe(true);
      pointer('pointerup', [66, 90]);
      expect([grid().equals(before), page.canUndo()]).toEqual([true, false]);
      expect(menu()!.querySelector('.title')!.textContent).toBe('Cell (0, 0)');
      expect(menu()!.querySelector('[aria-checked="true"]')!.textContent!.trim()).toBe('5');
      choose('Make wall');
      expect([grid().isWall(0), page.canUndo()]).toEqual([true, true]);
      rightClick();
      choose('Remove wall');
      expect(grid().weight(0)).toBe(1);
      rightClick();
      choose('Set weight 7');
      expect(grid().weight(0)).toBe(7);
      rightClick();
      choose('Set start here');
      expect(grid().start).toBe(0);
      rightClick();
      expect(item('Make wall').getAttribute('aria-disabled')).toBe('true');
      choose('Clear walls');
      rightClick();
      choose('Clear weights');
      expect([grid().uniform(), grid().isWall(1)]).toEqual([true, false]);
    });

    it('erases on a right-drag, from the cell it began on, as one undo step', () => {
      load('bfs');
      pointer('pointerdown', first);
      pointer('pointermove', second);
      expect([grid().weight(0), grid().weight(1)]).toEqual([1, 1]);
      pointer('pointerup', second);
      expect(menu()).toBeNull();
      key('z', { ctrlKey: true });
      expect([grid().equals(before), page.canUndo()]).toEqual([true, false]);
    });

    it('opens on a long press, which paints nothing; a tap and a drag paint', () => {
      load('bfs');
      finger('pointerdown', first);
      vi.advanceTimersByTime(LONG_PRESS);
      fixture.detectChanges();
      expect(menu()).not.toBeNull();
      finger('pointermove', second);
      finger('pointerup', second);
      expect([grid().equals(before), page.canUndo()]).toEqual([true, false]);
      key('Escape');
      finger('pointerdown', first);
      finger('pointerdown', second, 2);
      vi.advanceTimersByTime(LONG_PRESS);
      finger('pointerup', first);
      finger('pointerup', second, 2);
      expect([grid().equals(before), menu()]).toEqual([true, null]);
      finger('pointerdown', first);
      finger('pointerup', first);
      expect([grid().isWall(0), page.canUndo()]).toEqual([true, true]);
      finger('pointerdown', [150, 190]);
      finger('pointermove', [330, 190]);
      finger('pointerup', [330, 190]);
      expect([1, 2, 3].map((x) => grid().isWall(grid().index(x, 1)))).toEqual([true, true, true]);
    });

    it('puts a wall into a running D* Lite, and has no menu in the race', () => {
      load('dstar_lite', 40);
      rightClick();
      choose('Make wall');
      expect(grid().isWall(0)).toBe(true);
      expect(page.scenario()!.step).toBe(40); // it runs on
      page.setView!('race');
      fixture.detectChanges();
      rightClick();
      expect(menu()).toBeNull();
    });
  });
});
