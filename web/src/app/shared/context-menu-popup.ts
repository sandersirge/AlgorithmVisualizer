import {
  ChangeDetectionStrategy,
  Component,
  ElementRef,
  OnDestroy,
  afterRenderEffect,
  computed,
  input,
  output,
  untracked,
  viewChild,
} from '@angular/core';
import {
  MENUS,
  MenuItem,
  MenuState,
  MenuTarget,
  menuByKey,
  menuEnabled,
  menuLabel,
} from './context-menu';

export interface OpenMenu {
  target: MenuTarget;
  /** The node, edge or cell, after the heading */
  name: string;
  state: MenuState;
  /** What the weight field shows */
  edgeWeight: number;
  /** Where it opens, in the window */
  x: number;
  y: number;
  /** Opened with a key: the first item gets the focus, else the menu itself */
  byKey: boolean;
}

export interface MenuPick {
  id: string;
  /** The weight */
  value: number;
}

/** Space between the menu and the window's edges (px) */
const MARGIN = 8;

/**
 * A context menu (context-menu.ts), as the desktop app's context_popup.cpp. Arrow keys, Home and End
 * move, Enter and Space pick, Escape and Tab close, and so do a press beside it, scrolling and a new
 * window size; then the focus goes back to where it was.
 */
@Component({
  selector: 'app-context-menu',
  changeDetection: ChangeDetectionStrategy.OnPush,
  template: `
    @if (menu(); as m) {
      <div
        #box
        class="box"
        role="menu"
        tabindex="-1"
        popover="manual"
        [attr.aria-label]="title() || 'Drawing'"
        (keydown)="key($event)"
        (contextmenu)="$event.preventDefault()"
      >
        @if (title(); as text) {
          <div class="title" role="presentation">{{ text }}</div>
        }
        @for (item of items(); track item.id; let i = $index) {
          @if (i > 0 && items()[i - 1].group !== item.group) {
            <div class="line" role="separator"></div>
          }
          @switch (item.kind) {
            @case ('number') {
              <label class="row number" data-row>
                <span>{{ item.label }}</span>
                <input
                  type="number"
                  min="-99"
                  max="999"
                  [value]="m.edgeWeight"
                  (change)="commitNumber()"
                />
              </label>
            }
            @case ('weights') {
              <div role="group" [attr.aria-label]="item.label">
                <div class="row label" aria-hidden="true">{{ item.label }}</div>
                <div class="weights" data-row>
                  @for (w of weights; track w) {
                    <button
                      role="menuitemradio"
                      tabindex="-1"
                      [attr.aria-checked]="m.state.weight === w"
                      [attr.aria-label]="item.label + ' ' + w"
                      (pointerenter)="hover($event)"
                      (click)="pick(item, w)"
                    >
                      {{ w }}
                    </button>
                  }
                </div>
              </div>
            }
            @default {
              <button
                class="row"
                data-row
                role="menuitem"
                tabindex="-1"
                [attr.aria-disabled]="enabled(item) ? null : true"
                [attr.aria-keyshortcuts]="item.key ? item.key.replace('Ctrl', 'Control') : null"
                (pointerenter)="hover($event)"
                (click)="pick(item)"
              >
                <span>{{ label(item) }}</span>
                <kbd aria-hidden="true">{{ item.key }}</kbd>
              </button>
            }
          }
        }
      </div>
    }
  `,
  styles: `
    .box {
      position: fixed;
      inset: auto;
      z-index: 20;
      box-sizing: border-box;
      width: max-content;
      min-width: 190px;
      max-width: calc(100vw - 16px);
      max-height: calc(100dvh - 16px);
      margin: 0;
      padding: var(--space-1);
      overflow-y: auto;
      color: var(--text);
      background: var(--popup);
      border: var(--border-width) solid var(--border);
      border-radius: var(--radius-card);
      box-shadow: 0 6px 24px rgb(0 0 0 / 0.3);
      outline: none;
      user-select: none;
      -webkit-user-select: none;
      -webkit-touch-callout: none;
      animation: appear var(--motion-fast) var(--ease-out);
    }
    .title {
      padding: var(--space-1) var(--space-3);
      color: var(--muted);
      font-size: var(--font-caption);
    }
    .line {
      height: var(--border-width);
      margin: var(--space-1) var(--space-2);
      background: var(--border);
    }
    .row {
      display: flex;
      align-items: center;
      justify-content: space-between;
      gap: var(--space-5);
      width: 100%;
      min-height: 30px;
      padding: 0 var(--space-3);
      text-align: left;
      white-space: nowrap;
    }
    .label {
      min-height: 26px;
    }
    button {
      color: var(--text);
      background: transparent;
      border-color: transparent;
    }
    button:hover,
    button:focus {
      background: var(--accent-dim);
      border-color: transparent;
    }
    button:focus-visible {
      outline: var(--border-width) solid var(--accent);
      outline-offset: calc(-1 * var(--border-width));
    }
    button[aria-disabled] {
      color: var(--muted);
      opacity: 0.55;
      cursor: default;
    }
    .weights {
      display: flex;
      padding: 0 var(--space-2) var(--space-1);
    }
    .weights button {
      flex: 1;
      min-width: 24px;
      min-height: 28px;
      padding: 0;
      text-align: center;
    }
    .weights button[aria-checked='true'] {
      background: var(--tab-selected);
      border-color: var(--accent);
    }
    .number input {
      width: 84px;
    }
    kbd {
      color: var(--muted);
      font: inherit;
      font-size: var(--font-caption);
    }
    /* Fingers need bigger rows */
    @media (pointer: coarse) {
      .row:not(.label),
      .weights button {
        min-height: 40px;
      }
    }
  `,
})
export class ContextMenuPopup implements OnDestroy {
  readonly menu = input.required<OpenMenu | null>();
  readonly picked = output<MenuPick>();
  readonly closed = output<void>();

  protected readonly weights = [1, 2, 3, 4, 5, 6, 7, 8, 9];
  protected readonly items = computed(() => {
    const menu = this.menu();
    return menu ? MENUS[menu.target].items : [];
  });
  protected readonly title = computed(() => {
    const menu = this.menu();
    const heading = menu ? MENUS[menu.target].heading : '';
    return menu && heading ? `${heading} ${menu.name}` : '';
  });
  private readonly box = viewChild<ElementRef<HTMLElement>>('box');
  /** What had the focus before the menu */
  private before: HTMLElement | null = null;
  /** Ends listening to the window, set while the menu is open */
  private stop: (() => void) | null = null;

  constructor() {
    // Each opening, also from one place to the next
    afterRenderEffect(() => {
      const menu = this.menu();
      const box = this.box()?.nativeElement;
      if (menu && box) untracked(() => this.opened(menu, box));
    });
  }

  ngOnDestroy(): void {
    this.stop?.();
  }

  protected enabled(item: MenuItem): boolean {
    return menuEnabled(item.id, this.menu()!.state);
  }

  protected label(item: MenuItem): string {
    return menuLabel(item, this.menu()!.state);
  }

  private opened(menu: OpenMenu, box: HTMLElement): void {
    if (!this.stop) {
      this.before = document.activeElement as HTMLElement | null;
      this.listen();
    }
    // Over everything else (the top layer), where the browser has it
    if (box.showPopover && !box.matches(':popover-open')) box.showPopover();
    this.place(menu, box);
    const field = this.field();
    if (field) {
      field.value = String(menu.edgeWeight);
      delete field.dataset['sent'];
    }
    (menu.byKey ? this.rows()[0] : box)?.focus({ preventScroll: true });
  }

  /** At the pointer, inside the window */
  private place(menu: OpenMenu, box: HTMLElement): void {
    const fit = (at: number, size: number, room: number): string =>
      `${Math.max(MARGIN, Math.min(at, room - size - MARGIN))}px`;
    const { clientWidth, clientHeight } = document.documentElement;
    box.style.left = fit(menu.x, box.offsetWidth, clientWidth || innerWidth);
    box.style.top = fit(
      menu.y,
      box.offsetHeight,
      Math.min(clientHeight || innerHeight, innerHeight),
    );
  }

  private listen(): void {
    const outside = (e: globalThis.Event): void => {
      const target = e.target; // the window itself for resize
      if (target instanceof Node && this.box()?.nativeElement.contains(target)) return;
      // Typing a weight on a phone: the keyboard that appears resizes or scrolls the page
      const typing = document.activeElement === this.field();
      if (typing && (e.type === 'scroll' || e.type === 'resize')) {
        const [menu, box] = [this.menu(), this.box()];
        if (menu && box) this.place(menu, box.nativeElement);
        return;
      }
      this.close();
      // A click on the drawing only closes the menu; the right button goes on, to open the next one
      const press = e.type === 'pointerdown' && (e as PointerEvent).button !== 2;
      if (press && target instanceof HTMLCanvasElement) e.stopPropagation();
    };
    const types = ['pointerdown', 'wheel', 'scroll', 'resize'];
    for (const type of types)
      window.addEventListener(type, outside, { capture: true, passive: true });
    this.stop = () => {
      for (const type of types) window.removeEventListener(type, outside, { capture: true });
      this.stop = null;
    };
  }

  private close(): void {
    this.commitNumber();
    this.stop?.();
    const before = this.before;
    this.before = null;
    if (before?.isConnected && before !== document.body) before.focus({ preventScroll: true });
    else this.box()?.nativeElement.blur();
    this.closed.emit();
  }

  protected pick(item: MenuItem, value = 0): void {
    if (!this.enabled(item)) return;
    this.close();
    this.picked.emit({ id: item.id, value });
  }

  private field(): HTMLInputElement | null {
    return this.box()?.nativeElement.querySelector('input') ?? null;
  }

  /** The weight typed, when it is another one */
  protected commitNumber(): void {
    const field = this.field();
    const menu = this.menu();
    if (!field || !menu) return;
    const value = field.valueAsNumber;
    if (!Number.isFinite(value) || value === Number(field.dataset['sent'] ?? menu.edgeWeight))
      return;
    field.dataset['sent'] = String(value);
    this.picked.emit({ id: 'weight', value });
  }

  /** The mouse marks one item, as the keys do */
  protected hover(e: PointerEvent): void {
    if (e.pointerType === 'mouse') (e.currentTarget as HTMLElement).focus({ preventScroll: true });
  }

  /** What Up and Down go through: the items, the weight field, of the weights the cell's own one */
  private rows(): HTMLElement[] {
    const box = this.box()?.nativeElement;
    return [...(box?.querySelectorAll<HTMLElement>('[data-row]') ?? [])].map((row) =>
      row.tagName === 'BUTTON'
        ? row
        : (row.querySelector<HTMLElement>('[aria-checked="true"], input') ??
          row.querySelector<HTMLElement>('button')!),
    );
  }

  protected key(e: KeyboardEvent): void {
    if (['Control', 'Shift', 'Alt', 'Meta'].includes(e.key)) return;
    const target = e.target as HTMLElement;
    const typing = target === this.field();
    const ctrl = e.ctrlKey || e.metaKey;
    if (ctrl || e.altKey) {
      const name = { z: e.shiftKey ? 'Ctrl+Y' : 'Ctrl+Z', y: 'Ctrl+Y' }[e.key.toLowerCase()] ?? '';
      const item = ctrl && !typing ? menuByKey(this.menu()!.target, name) : undefined;
      if (item) {
        this.pick(item);
        e.preventDefault();
        e.stopPropagation();
      } else if (!typing) this.close(); // another shortcut goes on without the menu
      return;
    }
    e.stopPropagation(); // the tab's shortcuts wait
    const rows = this.rows();
    const box = this.box()!.nativeElement;
    const row = rows.findIndex((r) => r.closest('[data-row]') === target.closest('[data-row]'));
    const go = (element: Element | null | undefined): void => {
      e.preventDefault();
      (element as HTMLElement | null)?.focus();
      if (element instanceof HTMLInputElement) element.select();
    };
    switch (e.key) {
      case 'ArrowDown':
        return go(rows[(row + 1) % rows.length]);
      case 'ArrowUp':
        return go(rows[(Math.max(row, 0) + rows.length - 1) % rows.length]);
      case 'Escape':
        {
          const field = this.field();
          if (typing && field)
            field.value = field.dataset['sent'] ?? String(this.menu()!.edgeWeight);
        }
        e.preventDefault();
        return this.close();
      case 'Tab':
        e.preventDefault();
        return this.close();
      case 'Enter':
        if (typing || target === box) {
          e.preventDefault();
          if (typing) this.close();
        }
        return;
    }
    if (typing) return; // the other keys edit the number
    switch (e.key) {
      case 'Home':
        return go(rows[0]);
      case 'End':
        return go(rows[rows.length - 1]);
      case 'ArrowLeft':
      case 'ArrowRight': {
        const step = e.key === 'ArrowRight' ? 'nextElementSibling' : 'previousElementSibling';
        return go(target.closest('.weights') ? (target[step] ?? target) : target);
      }
      case ' ':
        if (target === box) e.preventDefault();
        return;
    }
    const name =
      e.key === 'Backspace' ? 'Delete' : e.key.length === 1 ? e.key.toUpperCase() : e.key;
    const item = menuByKey(this.menu()!.target, name);
    if (item) {
      this.pick(item);
      e.preventDefault();
    }
  }
}
