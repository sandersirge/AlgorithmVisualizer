import {
  ChangeDetectionStrategy,
  Component,
  DestroyRef,
  ElementRef,
  computed,
  effect,
  inject,
  signal,
} from '@angular/core';
import { NgTemplateOutlet } from '@angular/common';
import { RouterLink, RouterLinkActive } from '@angular/router';
import { focusMode, setFocusMode } from './focus';
import { Chevron } from './icons';
import {
  COLLAPSED,
  PanelState,
  Side,
  DEFAULT_WIDTH,
  drag,
  fit,
  isOpen,
  loadPanels,
  panelKey,
  savePanels,
  shownWidth,
  widthOf,
} from './panel-layout';
import { anySectionOpen, setAllSections } from './sections';
import { Settings, startSettings } from './settings';

/** The layout kept in settings (layout.*, app.reduced_motion), shared by the panels and the View menu */
const state = signal<PanelState>(loadPanels(startSettings({})));

export function panelState(): PanelState {
  return state();
}

/** Changes the layout and saves it */
export function changePanels(change: Partial<PanelState>): void {
  const next = { ...state(), ...change };
  state.set(next);
  savePanels(next, Settings.shared);
}

/** Below this width the page stacks the panels (the media query in styles.scss) */
const STACKED = '(max-width: 1100px)';
/** Keyboard resizing step of a focused edge */
const KEY_STEP = 16;

/**
 * The side panels' frame over a page (.page-grid): the hide / show button in each panel's top inner
 * corner (two chevrons that turn as the panel moves) and Collapse all beside it, the strip a
 * collapsed panel leaves (with the tabs on the left), and the drag
 * edges. It writes the widths as custom properties on the page element: --left-col / --right-col
 * (the grid columns, which ease with a CSS transition) and --left-open / --right-open (the panels'
 * own width, so their content slides instead of wrapping anew while they move). Keys: Ctrl+[ and
 * Ctrl+] (also [ and ]), and Z for focus mode (focus.ts), in which the panels leave nothing behind.
 * The same behaviour as the desktop app (gui/panel_layout.hpp, App).
 */
@Component({
  selector: 'app-panels',
  changeDetection: ChangeDetectionStrategy.OnPush,
  imports: [RouterLink, RouterLinkActive, NgTemplateOutlet, Chevron],
  host: {
    '[class.left-closed]': '!view().leftOpen',
    '[class.right-closed]': '!view().rightOpen',
    '[class.focus]': 'focus()',
    '[class.dragging]': 'dragging() !== null',
    '(window:keydown)': 'onKey($event)',
  },
  template: `
    <div class="bar left">
      <span class="label" aria-hidden="true">Controls</span>
      @if (view().leftOpen) {
        <ng-container *ngTemplateOutlet="foldAllButton; context: { $implicit: 'left' }" />
      }
      <button
        type="button"
        class="toggle"
        [attr.aria-expanded]="view().leftOpen"
        aria-keyshortcuts="Control+["
        [attr.aria-label]="view().leftOpen ? 'Hide the controls' : 'Show the controls'"
        [title]="(view().leftOpen ? 'Hide' : 'Show') + ' the controls (Ctrl+[)'"
        (click)="toggle('left')"
      >
        <app-chevron [double]="true" [turn]="view().leftOpen ? 180 : 0" />
      </button>
    </div>
    <nav class="strip left" aria-label="Tabs">
      @for (tab of tabs; track tab.route) {
        <a
          [routerLink]="tab.route"
          routerLinkActive="active"
          ariaCurrentWhenActive="page"
          [title]="tab.name"
          >{{ tab.short }}</a
        >
      }
    </nav>
    <div class="strip right"></div>
    <div class="bar right">
      <button
        type="button"
        class="toggle"
        [attr.aria-expanded]="view().rightOpen"
        aria-keyshortcuts="Control+]"
        [attr.aria-label]="view().rightOpen ? 'Hide the explanation' : 'Show the explanation'"
        [title]="(view().rightOpen ? 'Hide' : 'Show') + ' the explanation (Ctrl+])'"
        (click)="toggle('right')"
      >
        <app-chevron [double]="true" [turn]="view().rightOpen ? 0 : 180" />
      </button>
      <span class="label" aria-hidden="true">Explanation</span>
      @if (view().rightOpen) {
        <ng-container *ngTemplateOutlet="foldAllButton; context: { $implicit: 'right' }" />
      }
    </div>
    <!-- Collapse all / Expand all of a panel's sections -->
    <ng-template #foldAllButton let-side>
      <button
        type="button"
        class="toggle"
        [attr.aria-label]="anyOpen(side) ? 'Collapse all sections' : 'Expand all sections'"
        [title]="anyOpen(side) ? 'Collapse all sections' : 'Expand all sections'"
        (click)="foldAll(side)"
      >
        <app-chevron [double]="true" [turn]="anyOpen(side) ? -90 : 90" />
      </button>
    </ng-template>
    @for (side of sides; track side) {
      <div
        class="edge"
        [class.left]="side === 'left'"
        [class.right]="side === 'right'"
        [class.active]="dragging() === side"
        role="separator"
        tabindex="0"
        aria-orientation="vertical"
        [attr.aria-label]="side === 'left' ? 'Width of the controls' : 'Width of the explanation'"
        [attr.aria-valuenow]="width(side)"
        title="Drag to resize, double-click for the default width"
        (pointerdown)="startDrag(side, $event)"
        (pointermove)="moveDrag($event)"
        (pointerup)="endDrag($event)"
        (pointercancel)="endDrag($event)"
        (dblclick)="reset(side)"
        (keydown)="edgeKey(side, $event)"
      ></div>
    }
  `,
  styles: `
    :host {
      position: absolute;
      inset: 0;
      pointer-events: none;
      z-index: 5;
      --bar: 40px;
      --motion: var(--motion-base) var(--ease-out);
    }
    .bar,
    .strip,
    .edge {
      position: absolute;
      pointer-events: auto;
    }
    .bar {
      top: 0;
      height: var(--bar);
      display: flex;
      align-items: center;
      gap: 8px;
      overflow: hidden;
      background: var(--panel);
      transition: width var(--motion);
    }
    .bar.left {
      left: 0;
      width: var(--left-col);
      padding: 0 6px 0 16px;
      border-right: 1px solid var(--border);
    }
    .bar.right {
      right: 0;
      width: var(--right-col);
      padding: 0 16px 0 6px;
      border-left: 1px solid var(--border);
    }
    .label {
      /* Shrinks away as the bar narrows, so the button stays in the inner corner */
      flex: 1 1 0;
      min-width: 0;
      overflow: hidden;
      color: var(--muted);
      font-size: calc(12px * var(--text-scale, 1));
      text-transform: uppercase;
      letter-spacing: 0.06em;
      white-space: nowrap;
      transition: opacity var(--motion);
    }
    :host(.left-closed) .bar.left .label,
    :host(.right-closed) .bar.right .label {
      opacity: 0;
    }
    /* Icon buttons (28 px, as the desktop app's ui::iconButton): filled and bordered, the chevrons
       drawn as lines; hover and press as every button's */
    .toggle {
      flex: 0 0 auto;
      display: inline-flex;
      align-items: center;
      justify-content: center;
      width: 28px;
      height: 28px;
      min-height: 0;
      padding: 0;
      color: var(--muted);
      --icon-size: 12px;
    }
    .toggle:hover,
    .toggle:focus-visible {
      color: var(--text);
      border-color: color-mix(in srgb, var(--border) 40%, var(--accent));
    }
    .strip {
      top: var(--bar);
      bottom: 0;
      width: 62px; /* COLLAPSED */
      background: var(--panel);
      display: flex;
      flex-direction: column;
      gap: 6px;
      padding: 10px 7px;
      /* Shown once a closing panel has slid away, hidden at once when it opens */
      visibility: hidden;
    }
    .strip.left {
      left: 0;
      border-right: 1px solid var(--border);
    }
    .strip.right {
      right: 0;
      border-left: 1px solid var(--border);
    }
    :host(.left-closed) .strip.left,
    :host(.right-closed) .strip.right {
      visibility: visible;
      transition: visibility 0s linear var(--motion-base);
    }
    .strip a {
      display: block;
      padding: 6px 0;
      text-align: center;
      border-radius: 6px;
      color: var(--muted);
      text-decoration: none;
      font-size: calc(12px * var(--text-scale, 1));
      background: var(--button);
    }
    .strip a:hover {
      color: var(--text);
    }
    .strip a.active {
      color: var(--text);
      background: var(--tab-selected);
    }
    .edge {
      top: 0;
      bottom: 0;
      width: 6px; /* HANDLE */
      cursor: col-resize;
      touch-action: none;
      transition:
        left var(--motion),
        right var(--motion);
    }
    .edge.left {
      left: calc(var(--left-col) - 3px);
    }
    .edge.right {
      right: calc(var(--right-col) - 3px);
    }
    /* A thin accent line on the edge while pointed at, focused or dragged */
    .edge::after {
      content: '';
      position: absolute;
      top: 0;
      bottom: 0;
      left: 2px;
      width: 2px;
      background: var(--accent);
      opacity: 0;
      transition: opacity 0.12s;
    }
    .edge:hover::after,
    .edge:focus-visible::after {
      opacity: 0.6;
    }
    .edge.active::after {
      opacity: 1;
    }
    .edge:focus-visible {
      outline: none;
    }
    :host(.dragging) .bar,
    :host(.dragging) .edge {
      transition: none;
    }
    /* Focus mode: the bars slide shut with their panels, and nothing stays, also not for the keyboard */
    :host(.focus) .bar {
      padding-inline: 0;
      border-width: 0;
      visibility: hidden;
      transition:
        width var(--motion),
        visibility 0s linear var(--motion-base);
    }
    :host(.focus) .strip.left,
    :host(.focus) .strip.right,
    :host(.focus) .edge {
      visibility: hidden;
      transition: none;
    }
    @media (max-width: 1100px) {
      :host {
        display: none;
      }
    }
  `,
})
export class Panels {
  protected readonly sides: Side[] = ['left', 'right'];
  protected readonly tabs = [
    { route: '/sorting', short: 'Sort', name: 'Sorting' },
    { route: '/grid', short: 'Grid', name: 'Grid' },
    { route: '/graph', short: 'Graph', name: 'Graph' },
    { route: '/structures', short: 'Data', name: 'Data structures' },
  ];
  protected readonly view = state.asReadonly();
  protected readonly focus = focusMode;
  /** The panel whose edge is being dragged */
  protected readonly dragging = signal<Side | null>(null);
  private readonly pageWidth = signal(typeof window === 'undefined' ? 1500 : window.innerWidth);
  private readonly host = inject<ElementRef<HTMLElement>>(ElementRef).nativeElement;
  private drag: { side: Side; x: number; shown: number; width: number; pointer: number } | null =
    null;

  /** Both shown widths times this keep the drawing area its share */
  private readonly fitFactor = computed(() => {
    const s = state();
    const focus = focusMode();
    return fit(shownWidth(s, 'left', focus), shownWidth(s, 'right', focus), this.pageWidth());
  });

  constructor() {
    const page = this.host.parentElement;
    effect(() => {
      const s = state();
      const f = this.fitFactor();
      const focus = focusMode();
      const target = page ?? this.host;
      const px = (n: number) => `${Math.round(n * f)}px`;
      target.style.setProperty('--left-col', px(shownWidth(s, 'left', focus)));
      target.style.setProperty('--right-col', px(shownWidth(s, 'right', focus)));
      target.style.setProperty('--left-open', px(s.leftWidth));
      target.style.setProperty('--right-open', px(s.rightWidth));
      target.classList.toggle('left-closed', !s.leftOpen || focus);
      target.classList.toggle('right-closed', !s.rightOpen || focus);
      // No easing while an open panel follows the mouse (a snap shut still eases)
      const side = this.dragging();
      target.classList.toggle('panels-dragging', side !== null && isOpen(s, side));
    });
    if (page && typeof ResizeObserver !== 'undefined') {
      const observer = new ResizeObserver(([entry]) => this.pageWidth.set(entry.contentRect.width));
      observer.observe(page);
      inject(DestroyRef).onDestroy(() => observer.disconnect());
    }
  }

  protected width(side: Side): number {
    return Math.round(widthOf(state(), side));
  }

  protected anyOpen(side: Side): boolean {
    return anySectionOpen(side);
  }

  protected foldAll(side: Side): void {
    setAllSections(side, !anySectionOpen(side));
  }

  protected toggle(side: Side): void {
    changePanels(
      side === 'left' ? { leftOpen: !state().leftOpen } : { rightOpen: !state().rightOpen },
    );
  }

  /** Double-click: the default width, open (eased) */
  protected reset(side: Side): void {
    changePanels(
      side === 'left'
        ? { leftWidth: DEFAULT_WIDTH.left, leftOpen: true }
        : { rightWidth: DEFAULT_WIDTH.right, rightOpen: true },
    );
  }

  protected startDrag(side: Side, e: PointerEvent): void {
    if (e.button !== 0) return;
    const s = state();
    this.drag = {
      side,
      x: e.clientX,
      shown: shownWidth(s, side) * this.fitFactor(),
      width: widthOf(s, side),
      pointer: e.pointerId,
    };
    (e.target as HTMLElement).setPointerCapture(e.pointerId);
    this.dragging.set(side);
    document.body.style.userSelect = 'none';
    e.preventDefault();
  }

  protected moveDrag(e: PointerEvent): void {
    const d = this.drag;
    if (!d || e.pointerId !== d.pointer || e.clientX === d.x) return;
    const moved = e.clientX - d.x;
    this.resizeTo(d.side, d.shown + (d.side === 'left' ? moved : -moved), d.width);
  }

  protected endDrag(e: PointerEvent): void {
    if (!this.drag || e.pointerId !== this.drag.pointer) return;
    this.drag = null;
    this.dragging.set(null);
    document.body.style.userSelect = '';
  }

  /** A focused edge: arrows resize, Enter hides or shows the panel */
  protected edgeKey(side: Side, e: KeyboardEvent): void {
    const s = state();
    let step = e.key === 'ArrowRight' ? KEY_STEP : e.key === 'ArrowLeft' ? -KEY_STEP : 0;
    if (e.key === 'Enter') {
      this.toggle(side);
    } else if (step !== 0) {
      if (side === 'right') step = -step;
      const from = isOpen(s, side) ? widthOf(s, side) : COLLAPSED;
      this.resizeTo(side, from + step, widthOf(s, side));
    } else {
      return;
    }
    e.preventDefault();
    e.stopPropagation(); // not also the page's step keys
  }

  private resizeTo(side: Side, wanted: number, before: number): void {
    const s = state();
    const other = shownWidth(s, side === 'left' ? 'right' : 'left');
    const result = drag(side, wanted, before, other, this.pageWidth());
    changePanels(
      side === 'left'
        ? { leftOpen: result.open, leftWidth: result.width }
        : { rightOpen: result.open, rightWidth: result.width },
    );
  }

  protected onKey(e: KeyboardEvent): void {
    if (e.defaultPrevented) return;
    const target = e.target as HTMLElement | null;
    const tag = target?.tagName;
    if (tag === 'INPUT' || tag === 'SELECT' || tag === 'TEXTAREA' || target?.isContentEditable)
      return;
    if ((e.key === 'z' || e.key === 'Z') && !e.ctrlKey && !e.metaKey && !e.altKey) {
      setFocusMode(!focusMode());
      e.preventDefault();
      return;
    }
    if (matchMedia(STACKED).matches) return;
    // The [ and ] keys, also where a layout types other letters there (with Ctrl)
    const ctrl = (e.ctrlKey || e.metaKey) && !e.altKey;
    const left = e.key === '[' || (ctrl && e.code === 'BracketLeft');
    const right = e.key === ']' || (ctrl && e.code === 'BracketRight');
    if (!left && !right) return;
    // In focus mode they leave it with that panel open
    const next = panelKey(state(), focusMode(), left ? 'left' : 'right');
    setFocusMode(next.focus);
    changePanels(next.state);
    e.preventDefault();
  }
}
