import {
  ChangeDetectionStrategy,
  Component,
  ElementRef,
  computed,
  effect,
  signal,
  viewChild,
} from '@angular/core';
import { RouterLink, RouterLinkActive, RouterOutlet } from '@angular/router';
import { Panels, changePanels, panelState } from './shared/panels';
import { Settings } from './shared/settings';
import { ShortcutList } from './shared/shortcut-list';
import { StatusFooter, statusBarSetting } from './shared/status-footer';
import {
  Look,
  Palette,
  TEXT_SIZES,
  View,
  changeView,
  currentView,
  setReducedMotion,
  startTheme,
  themeVersion,
} from './shared/theme';

@Component({
  selector: 'app-root',
  changeDetection: ChangeDetectionStrategy.OnPush,
  imports: [RouterOutlet, RouterLink, RouterLinkActive, Panels, StatusFooter, ShortcutList],
  host: {
    '(document:keydown.escape)': 'closeView(true)',
    '(document:pointerdown)': 'outside($event)',
  },
  template: `
    <header>
      <div class="brand"><span class="logo" aria-hidden="true">▮▯▮</span> Algorithm Visualizer</div>
      <nav aria-label="Tabs">
        <a routerLink="/sorting" routerLinkActive="active" ariaCurrentWhenActive="page">Sorting</a>
        <a routerLink="/grid" routerLinkActive="active" ariaCurrentWhenActive="page">Grid</a>
        <a routerLink="/graph" routerLinkActive="active" ariaCurrentWhenActive="page">Graph</a>
        <a routerLink="/structures" routerLinkActive="active" ariaCurrentWhenActive="page"
          >Data structures</a
        >
      </nav>
      <details class="view" #viewMenu>
        <summary>View</summary>
        <div class="popup" role="group" aria-label="View settings">
          <fieldset>
            <legend>Theme</legend>
            @for (look of looks; track look.value) {
              <label
                ><input
                  type="radio"
                  name="app-theme"
                  [checked]="view().look === look.value"
                  (change)="set({ look: look.value })"
                />{{ look.label }}</label
              >
            }
          </fieldset>
          <fieldset>
            <legend>Palette</legend>
            @for (palette of palettes; track palette.value) {
              <label
                ><input
                  type="radio"
                  name="app-palette"
                  [checked]="view().palette === palette.value"
                  (change)="set({ palette: palette.value })"
                />{{ palette.label }}</label
              >
            }
          </fieldset>
          <fieldset>
            <legend>Text size</legend>
            @for (size of sizes; track size) {
              <label
                ><input
                  type="radio"
                  name="app-text-size"
                  [checked]="view().textSize === size"
                  (change)="set({ textSize: size })"
                />{{ size }}%</label
              >
            }
          </fieldset>
          <label
            class="patterns"
            title="Hatching and dots inside marked bars, cells and nodes; dashed and dotted edges"
            ><input
              type="checkbox"
              [checked]="view().patterns"
              (change)="set({ patterns: $any($event.target).checked })"
            />Patterns as well as colours</label
          >
          <label
            title="Side panels open and close at once (also when the system asks for less motion)"
            ><input
              type="checkbox"
              [checked]="panels().reducedMotion"
              (change)="reduceMotion($any($event.target).checked)"
            />Reduce motion</label
          >
          <label title="State, step, speed, input and messages along the bottom of the window"
            ><input
              type="checkbox"
              [checked]="statusBar()"
              (change)="showStatusBar($any($event.target).checked)"
            />Status bar</label
          >
        </div>
      </details>
      <a
        class="source"
        href="https://github.com/sandersirge/AlgorithmVisualizer"
        target="_blank"
        rel="noopener"
        >Source</a
      >
    </header>
    <div class="page"><app-panels /><router-outlet /></div>
    @if (statusBar()) {
      <app-status-bar />
    }
    <app-shortcut-list />
  `,
  styles: `
    :host {
      display: flex;
      flex-direction: column;
      height: 100vh;
      height: 100dvh; /* a phone's address bar does not push the status bar off the screen */
    }
    header {
      position: relative;
      z-index: 20; /* the View popup over the page */
      display: flex;
      align-items: center;
      gap: var(--space-5);
      padding: 0 var(--space-4);
      height: calc(48px * var(--text-scale, 1));
      flex: 0 0 auto;
      background: var(--shell);
      border-bottom: var(--border-width) solid var(--border);
    }
    .brand {
      font-weight: 600;
      letter-spacing: 0.02em;
    }
    .logo {
      color: var(--accent);
      letter-spacing: -2px;
      margin-right: var(--space-2);
    }
    /* Tabs, as the desktop app's ui::tabs: muted names, the selected one underlined in the accent */
    nav {
      display: flex;
      gap: var(--space-1);
      height: 100%;
      min-width: 0;
      overflow-x: auto;
      scrollbar-width: none;
    }
    nav a {
      flex: none;
      display: flex;
      align-items: center;
      padding: 0 var(--space-3);
      color: var(--muted);
      text-decoration: none;
      border-bottom: var(--focus-ring) solid transparent;
      transition:
        color var(--motion-fast) var(--ease-out),
        border-color var(--motion-fast) var(--ease-out);
    }
    nav a:hover {
      color: var(--text);
    }
    nav a.active {
      color: var(--text);
      border-bottom-color: var(--accent);
    }
    nav a:focus-visible {
      outline-offset: -2px;
    }
    .view {
      margin-left: auto;
      position: relative;
    }
    .view summary {
      cursor: pointer;
      color: var(--muted);
      padding: var(--space-1) var(--space-3);
      border: var(--border-width) solid var(--border);
      border-radius: var(--radius-control);
      list-style: none;
      transition:
        color var(--motion-fast) var(--ease-out),
        background-color var(--motion-fast) var(--ease-out);
    }
    .view summary::-webkit-details-marker {
      display: none;
    }
    .view summary::after {
      content: ' ▾';
    }
    .view[open] summary,
    .view summary:hover {
      color: var(--text);
      background: var(--button);
    }
    /* A dialog card (the desktop app's About dialog): fades in when it opens */
    .popup {
      position: absolute;
      right: 0;
      top: calc(100% + var(--space-2));
      z-index: 20;
      width: max-content;
      padding: var(--space-3) var(--space-4);
      background: var(--popup);
      border: var(--border-width) solid var(--border);
      border-radius: var(--radius-card);
      box-shadow: 0 6px 24px rgb(0 0 0 / 0.3);
      display: grid;
      gap: var(--space-2);
      animation: pop-in var(--motion-base) var(--ease-out);
    }
    @keyframes pop-in {
      from {
        opacity: 0;
        transform: translateY(calc(-1 * var(--space-1)));
      }
    }
    fieldset {
      border: none;
      margin: 0;
      padding: 0;
      display: flex;
      flex-wrap: wrap;
      gap: var(--space-1) var(--space-3);
    }
    legend {
      padding: 0;
      margin-bottom: var(--space-1);
      color: var(--muted);
      font-size: var(--font-caption);
    }
    label {
      display: inline-flex;
      align-items: center;
      gap: var(--space-2);
      min-height: calc(var(--control-height) - var(--space-1));
      cursor: pointer;
    }
    .patterns {
      padding-top: var(--space-2);
      border-top: var(--border-width) solid var(--border);
    }
    .source {
      color: var(--muted);
      font-size: var(--font-caption);
    }
    .page {
      flex: 1;
      min-height: 0;
      /* app-panels sits over the page; panels sliding out are cut off at its sides */
      position: relative;
      overflow-x: clip;
    }
    /* Stacked panels scroll here, so the header and the status bar stay on the screen */
    @media (max-width: 1100px) {
      .page {
        overflow-y: auto;
      }
    }
    /* Phones: the tabs in a row of their own (it scrolls when they do not fit) */
    @media (max-width: 720px) {
      header {
        flex-wrap: wrap;
        height: auto;
        gap: 0 var(--space-3);
        padding: var(--space-2) var(--space-3) 0;
      }
      nav {
        order: 1;
        flex: 1 0 100%;
        height: calc(40px * var(--text-scale, 1));
      }
      nav a {
        padding: 0 var(--space-2);
      }
      .view {
        position: static;
      }
      .popup {
        top: calc(44px * var(--text-scale, 1));
        left: var(--space-3);
        right: var(--space-3);
        width: auto;
      }
    }
    /* The narrowest phones: room for the name, View and Source in one row */
    @media (max-width: 360px) {
      .logo {
        display: none;
      }
    }
  `,
})
export class App {
  protected readonly looks: { value: Look; label: string }[] = [
    { value: 'dark', label: 'Dark' },
    { value: 'light', label: 'Light' },
  ];
  protected readonly palettes: { value: Palette; label: string }[] = [
    { value: 'standard', label: 'Standard' },
    { value: 'colour-blind', label: 'Colour-blind safe' },
  ];
  protected readonly sizes = TEXT_SIZES;
  protected readonly view = computed(() => {
    themeVersion();
    return currentView();
  });
  private readonly viewMenu = viewChild.required<ElementRef<HTMLDetailsElement>>('viewMenu');

  constructor() {
    // The saved look, palette, patterns and text size (or the system's light or dark)
    startTheme();
    // Reduce motion (View) also ends the fades of buttons, tabs and pages (styles.scss)
    effect(() => setReducedMotion(this.panels().reducedMotion));
  }

  protected readonly panels = panelState;
  /** The setting app.status_bar */
  protected readonly statusBar = signal(statusBarSetting());

  protected showStatusBar(on: boolean): void {
    this.statusBar.set(on);
    Settings.shared.set('app.status_bar', on);
  }

  protected reduceMotion(on: boolean): void {
    changePanels({ reducedMotion: on });
  }

  protected set(change: Partial<View>): void {
    changeView(change);
  }

  /** Escape closes the View popup and gives the focus back to its button */
  protected closeView(focus: boolean): void {
    const menu = this.viewMenu().nativeElement;
    if (!menu.open) return;
    menu.open = false;
    if (focus) menu.querySelector('summary')?.focus();
  }

  /** A click outside the View popup closes it */
  protected outside(e: PointerEvent): void {
    if (!this.viewMenu().nativeElement.contains(e.target as Node)) this.closeView(false);
  }
}
