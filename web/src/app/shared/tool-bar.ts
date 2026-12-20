import {
  ChangeDetectionStrategy,
  Component,
  DestroyRef,
  ElementRef,
  afterNextRender,
  computed,
  forwardRef,
  inject,
  input,
  output,
  signal,
} from '@angular/core';
import { FOCUS_ICON, LEAVE_FOCUS_ICON, focusMode, setFocusMode } from './focus';
import { MORE_ICON, ToolItem, fitTools, iconPath, shortcutsOpen } from './toolbar';

/** Gap between neighbours, what a divider adds, and the bar's padding (px, as app_toolbar.cpp) */
const GAP = 2;
const DIVIDER = 14;
const PADDING = 12;

/** An icon of the toolbar's table, drawn as lines */
@Component({
  selector: 'app-tool-icon',
  changeDetection: ChangeDetectionStrategy.OnPush,
  host: { 'aria-hidden': 'true' },
  template: `<svg viewBox="-8 -8 16 16" focusable="false"><path [attr.d]="path()" /></svg>`,
  styles: `
    :host {
      display: inline-flex;
      flex: none;
      width: 16px;
      height: 16px;
    }
    svg {
      width: 100%;
      height: 100%;
      overflow: visible;
    }
    path {
      fill: none;
      stroke: currentColor;
      stroke-width: 1.5px;
      stroke-linecap: round;
      stroke-linejoin: round;
    }
  `,
})
export class ToolIcon {
  readonly icon = input.required<string>();
  protected readonly path = computed(() => iconPath(this.icon()));
}

const FOCUS_TIP = 'Focus mode: the drawing fills the window  (Z)';
const LEAVE_FOCUS_TIP = 'Leave focus mode: show the panels again  (Z or Esc)';

/** The look of the bar's buttons, shared by the bar and the buttons in the corner */
const BUTTON_STYLES = `
  button {
    display: inline-flex;
    align-items: center;
    justify-content: center;
    gap: 6px;
    flex: none;
    height: var(--tool-size);
    min-height: 0;
    min-width: var(--tool-size);
    padding: 0;
    white-space: nowrap;
    color: color-mix(in srgb, var(--text) 35%, var(--muted));
  }
  button:hover:not(:disabled) {
    color: var(--text);
  }
`;

/**
 * The toolbar above the drawing area, as the desktop app's (app_toolbar.cpp): the active tool is
 * filled and edged in the accent colour; labels show when there is room, and what does not fit goes
 * into the More menu (fitTools). In focus mode the bar closes and only its last two buttons are left, in
 * the drawing's corner.
 */
@Component({
  selector: 'app-tool-bar',
  changeDetection: ChangeDetectionStrategy.OnPush,
  imports: [ToolIcon, forwardRef(() => HelpButton)],
  host: {
    '[class.closed]': 'focus()',
    role: 'group',
    'aria-label': 'Edit tools',
    '(document:pointerdown)': 'outside($event)',
    '(keydown.escape)': 'escape($event)',
  },
  template: `
    @if (focus()) {
      <app-help-button [icon]="items().at(-1)!.icon" />
    }
    @for (item of focus() ? [] : items(); track item.id; let i = $index) {
      @if (item.id === 'help') {
        <span class="end"></span>
        @if (fit().overflow) {
          <span class="more">
            <button
              class="flat"
              [class.active]="menuOpen()"
              (click)="menuOpen.set(!menuOpen())"
              title="More"
              aria-label="More"
              aria-haspopup="true"
              [attr.aria-expanded]="menuOpen()"
            >
              <app-tool-icon [icon]="moreIcon" />
            </button>
            @if (menuOpen()) {
              <div class="menu" role="group" aria-label="More tools">
                @for (hidden of overflow(); track hidden.id) {
                  <button
                    class="flat"
                    [disabled]="disabled().includes(hidden.id)"
                    [title]="hidden.tip"
                    (click)="pick($event, hidden.id)"
                  >
                    <span
                      >{{ hidden.label }}{{ hidden.id === 'zoom' ? ' (' + zoom() + ')' : '' }}</span
                    >
                    <kbd>{{ hidden.key }}</kbd>
                  </button>
                }
              </div>
            }
          </span>
        }
        <button
          class="flat"
          [title]="focusTip"
          aria-label="Focus mode"
          (click)="enterFocus($event)"
        >
          <app-tool-icon [icon]="focusIcon" />
        </button>
      }
      @if (fit().shown[i] && (item.id !== 'brush' || active() === 'weight')) {
        @if (divided(i)) {
          <span class="divider"></span>
        }
        @if (item.id === 'brush') {
          <label class="brush" [title]="item.tip"
            ><input
              type="range"
              min="1"
              max="9"
              [attr.aria-label]="item.label"
              [value]="brush()"
              (input)="brushChange.emit($any($event.target).valueAsNumber)"
            /><output>{{ brush() }}</output></label
          >
        } @else {
          <button
            class="flat"
            [class.active]="item.kind === 'tool' && item.id === active()"
            [class.labelled]="fit().labels && item.wide"
            [class.value]="item.kind === 'value'"
            [disabled]="disabled().includes(item.id)"
            [title]="item.tip + (item.key ? '  (' + item.key + ')' : '')"
            [attr.aria-label]="item.kind === 'value' ? item.label + ', ' + zoom() : item.label"
            [attr.aria-pressed]="item.kind === 'tool' ? item.id === active() : null"
            (click)="pick($event, item.id)"
          >
            @if (item.kind === 'value') {
              {{ zoom() }}
            } @else {
              <app-tool-icon [icon]="item.icon" />
              @if (fit().labels && item.wide) {
                <span>{{ item.label }}</span>
              }
            }
          </button>
        }
      }
    }
  `,
  styles: [
    BUTTON_STYLES,
    `
      :host {
        --tool-size: calc(28px * max(1, 0.9 * var(--text-scale, 1)));
        flex: none;
        display: flex;
        align-items: center;
        gap: 2px;
        min-height: 40px;
        padding: 5px 12px;
        /* The More menu over the caption and the drawing */
        position: relative;
        z-index: 4;
        background: var(--panel);
        border-bottom: var(--border-width) solid var(--border);
        transition:
          min-height var(--motion-base) var(--ease-out),
          padding var(--motion-base) var(--ease-out);
      }
      /* Focus mode. Not positioned: the buttons go to the corner of the drawing area */
      :host(.closed) {
        position: static;
        min-height: 0;
        height: 0;
        padding-block: 0;
        border: none;
      }
      /* Fingers need bigger buttons */
      @media (pointer: coarse) {
        :host {
          --tool-size: calc(36px * max(1, 0.9 * var(--text-scale, 1)));
        }
      }
      .flat {
        background: transparent;
        border-color: transparent;
      }
      .flat:hover:not(:disabled) {
        background: var(--accent-dim);
        border-color: transparent;
      }
      .flat.active,
      .flat.active:hover {
        color: var(--text);
        background: var(--tab-selected);
        border-color: var(--accent);
      }
      .labelled,
      .value {
        padding: 0 var(--space-2);
      }
      .value {
        width: calc(var(--value-width) * 1px);
        font-variant-numeric: tabular-nums;
      }
      .divider {
        flex: none;
        width: 12px;
        height: calc(var(--tool-size) - var(--space-2));
        background: linear-gradient(var(--border), var(--border)) center / var(--border-width) 100%
          no-repeat;
      }
      .end {
        flex: 1;
      }
      /* Narrower than the tools themselves (a small phone): buttons and slider give way a little */
      :host > button:not(.labelled, .value),
      .more {
        flex: 0 1 var(--tool-size);
        min-width: 28px;
      }
      .more > button {
        flex: 1;
        min-width: 0;
      }
      .brush {
        flex: 0 1 96px;
        display: flex;
        align-items: center;
        gap: var(--space-1);
        min-width: 64px;
        padding: 0 var(--space-1);
      }
      .brush input {
        flex: 1;
        min-width: 0;
      }
      .brush output {
        width: 1.2em;
        text-align: right;
        font-variant-numeric: tabular-nums;
      }
      .more {
        position: relative;
        display: flex;
      }
      .menu {
        position: absolute;
        right: 0;
        top: calc(100% + var(--space-1));
        display: grid;
        width: max-content;
        padding: var(--space-1);
        background: var(--popup);
        border: var(--border-width) solid var(--border);
        border-radius: var(--radius-card);
        box-shadow: 0 6px 24px rgb(0 0 0 / 0.3);
        animation: appear var(--motion-fast) var(--ease-out);
      }
      .menu button {
        justify-content: space-between;
        gap: var(--space-5);
        padding: 0 var(--space-3);
        color: var(--text);
      }
      kbd {
        color: var(--muted);
        font: inherit;
        font-size: var(--font-caption);
      }
    `,
  ],
})
export class ToolBar {
  readonly items = input.required<readonly ToolItem[]>();
  /** The active tool's id */
  readonly active = input.required<string>();
  readonly disabled = input<readonly string[]>([]);
  /** The zoom as text, and the weight the grid's Weight tool paints */
  readonly zoom = input('');
  readonly brush = input(1);
  /** A tool to select or an action to do (the "?" button opens the list by itself) */
  readonly picked = output<string>();
  readonly brushChange = output<number>();

  protected readonly moreIcon = MORE_ICON;
  protected readonly focus = focusMode;
  protected readonly focusIcon = FOCUS_ICON;
  protected readonly focusTip = FOCUS_TIP;
  protected readonly menuOpen = signal(false);
  private readonly host = inject<ElementRef<HTMLElement>>(ElementRef).nativeElement;
  /** The bar's width, a button's size and the width of a text; changes with the window and text size */
  private readonly size = signal({ width: 1e4, button: 28, font: '' });

  protected readonly fit = computed(() => {
    const { width, button, font } = this.size();
    const text = textMeasure(font);
    const value = Math.ceil(text('1200%')) + 16;
    const compact = this.items().map((i) =>
      i.id === 'brush'
        ? this.active() === 'weight'
          ? 96
          : 0
        : i.kind === 'value'
          ? value
          : button,
    );
    const labelled = this.items().map((i, k) =>
      i.wide ? Math.ceil(text(i.label)) + 16 + 6 + 16 + 2 : compact[k],
    );
    this.host.style.setProperty('--value-width', String(value));
    // The focus button, beside the "?", is in every tab and so not one of the items
    const room = width - 2 * PADDING - button - GAP;
    return fitTools(this.items(), labelled, compact, room, GAP, DIVIDER, button);
  });
  protected readonly overflow = computed(() => this.items().filter((_, i) => !this.fit().shown[i]));

  constructor() {
    const destroy = inject(DestroyRef);
    afterNextRender(() => {
      const measure = (): void => {
        const help = this.host.querySelector<HTMLElement>('button');
        if (!help) return;
        this.size.set({
          width: this.host.clientWidth,
          button: help.offsetHeight,
          font: getComputedStyle(help).font,
        });
      };
      measure();
      if (typeof ResizeObserver === 'undefined') return;
      const observer = new ResizeObserver(measure);
      observer.observe(this.host);
      destroy.onDestroy(() => observer.disconnect());
    });
  }

  /** A divider before item i: the item shown before it is of another group */
  protected divided(i: number): boolean {
    const item = this.items()[i];
    if (item.id === 'help') return false;
    const before = this.items()
      .filter((_, k) => k < i && this.fit().shown[k])
      .at(-1);
    return !!before && before.group !== item.group;
  }

  protected pick(e: MouseEvent, id: string): void {
    this.menuOpen.set(false);
    // After a mouse click the focus goes back to the page, so Space still plays
    if (e.detail > 0) (e.currentTarget as HTMLElement).blur();
    if (id === 'help') shortcutsOpen.set(true);
    else this.picked.emit(id);
  }

  protected enterFocus(e: MouseEvent): void {
    this.menuOpen.set(false);
    if (e.detail > 0) (e.currentTarget as HTMLElement).blur();
    setFocusMode(true);
  }

  protected outside(e: PointerEvent): void {
    const more = this.host.querySelector('.more');
    if (this.menuOpen() && !more?.contains(e.target as Node)) this.menuOpen.set(false);
  }

  protected escape(e: Event): void {
    if (!this.menuOpen()) return;
    this.menuOpen.set(false);
    this.host.querySelector<HTMLElement>('.more > button')?.focus();
    e.stopPropagation(); // the page keeps its tool
  }
}

/**
 * The focus and "?" buttons alone, over the drawing's corner: in tabs without edit tools, and in every
 * tab in focus mode
 */
@Component({
  selector: 'app-help-button',
  changeDetection: ChangeDetectionStrategy.OnPush,
  imports: [ToolIcon],
  template: `<button
      [title]="focus() ? leaveTip : focusTip"
      [attr.aria-label]="focus() ? 'Leave focus mode' : 'Focus mode'"
      (click)="toggle($event)"
    >
      <app-tool-icon [icon]="focus() ? leaveIcon : focusIcon" /></button
    ><button title="Keyboard shortcuts  (?)" aria-label="Shortcuts" (click)="open($event)">
      <app-tool-icon [icon]="icon()" />
    </button>`,
  styles: [
    BUTTON_STYLES,
    `
      :host {
        --tool-size: 28px;
        position: absolute;
        top: var(--space-3);
        right: var(--space-3);
        z-index: 3;
        display: flex;
        gap: var(--space-1);
      }
      @media (pointer: coarse) {
        :host {
          --tool-size: 36px;
        }
      }
    `,
  ],
})
export class HelpButton {
  readonly icon = input.required<string>();
  protected readonly focus = focusMode;
  protected readonly focusIcon = FOCUS_ICON;
  protected readonly leaveIcon = LEAVE_FOCUS_ICON;
  protected readonly focusTip = FOCUS_TIP;
  protected readonly leaveTip = LEAVE_FOCUS_TIP;

  protected toggle(e: MouseEvent): void {
    if (e.detail > 0) (e.currentTarget as HTMLElement).blur();
    setFocusMode(!focusMode());
  }

  protected open(e: MouseEvent): void {
    if (e.detail > 0) (e.currentTarget as HTMLElement).blur();
    shortcutsOpen.set(true);
  }
}

let context: CanvasRenderingContext2D | null | undefined;

/** The width of a text in a CSS font; a rough estimate without a canvas (unit tests) */
function textMeasure(font: string): (text: string) => number {
  context ??=
    typeof document === 'undefined' ? null : document.createElement('canvas').getContext('2d');
  const ctx = context;
  if (!ctx || !font) return (text) => text.length * 8;
  ctx.font = font;
  return (text) => ctx.measureText(text).width;
}
