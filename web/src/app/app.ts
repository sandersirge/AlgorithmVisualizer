import {
  ChangeDetectionStrategy,
  Component,
  DestroyRef,
  ElementRef,
  Injector,
  afterNextRender,
  computed,
  effect,
  inject,
  signal,
  viewChild,
} from '@angular/core';
import { NavigationEnd, Router, RouterLink, RouterLinkActive, RouterOutlet } from '@angular/router';
import { pageCommands, searchOpen, typeAhead } from './shared/commands';
import { SEARCH_ICON, focusMode, setFocusMode } from './shared/focus';
import { escapeLeaves } from './shared/panel-layout';
import { Panels, changePanels, panelState } from './shared/panels';
import { SearchPalette } from './shared/search-palette';
import { Settings, urlOptions } from './shared/settings';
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
import { ToolIcon } from './shared/tool-bar';
import {
  TOUR_DONE,
  TOUR_WORDS,
  showTour,
  storedSettings,
  tourOption,
  tourStarts,
  tourSteps,
} from './shared/tour';
import { TourCard } from './shared/tour-card';

/** A dialog or an open menu */
function popupOpen(): boolean {
  return document.querySelector('dialog[open], [role=menu]') !== null;
}

@Component({
  selector: 'app-root',
  changeDetection: ChangeDetectionStrategy.OnPush,
  imports: [
    RouterOutlet,
    RouterLink,
    RouterLinkActive,
    Panels,
    StatusFooter,
    ShortcutList,
    SearchPalette,
    ToolIcon,
    TourCard,
  ],
  host: {
    '[class.focus-mode]': 'focus()',
    '(document:keydown.escape)': 'escape($event)',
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
      <button
        class="search"
        type="button"
        title="Search algorithms and actions  (Ctrl+K)"
        aria-label="Search"
        aria-haspopup="dialog"
        aria-keyshortcuts="Control+K"
        (click)="openSearch($event)"
      >
        <app-tool-icon [icon]="searchIcon" /><span>Search</span><kbd>Ctrl+K</kbd>
      </button>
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
          <button type="button" title="What is where, in five short steps" (click)="startTour()">
            {{ tourWords.show }}
          </button>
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
    <app-tour />
    <!-- Loaded on its own: it knows every algorithm, the pages load only theirs -->
    @defer (when searchOpen(); prefetch on idle) {
      <app-search-palette (viewSettings)="showView()" />
    }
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
    .search {
      flex: none;
      display: inline-flex;
      align-items: center;
      gap: var(--space-2);
      margin-left: auto;
      color: var(--muted);
      border-color: var(--border);
    }
    .search:hover {
      color: var(--text);
    }
    .search kbd {
      margin-left: var(--space-3);
      font: inherit;
      font-size: var(--font-caption);
    }
    .view {
      position: relative;
    }
    /* Focus mode: the header slides shut, and is then out of the keyboard's way too */
    header {
      transition: height var(--motion-base) var(--ease-out);
    }
    :host(.focus-mode) header {
      height: 0;
      padding-block: 0;
      border: none;
      overflow: clip;
      visibility: hidden;
      transition:
        height var(--motion-base) var(--ease-out),
        visibility 0s linear var(--motion-base);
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
        gap: 0 var(--space-2);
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
      .search {
        min-width: var(--control-height);
        padding: 0;
        justify-content: center;
      }
      .search span,
      .search kbd {
        display: none;
      }
      .popup {
        top: calc(44px * var(--text-scale, 1));
        left: var(--space-3);
        right: var(--space-3);
        width: auto;
      }
    }
    /* The narrowest phones: room for the name, Search, View and Source in one row */
    @media (max-width: 370px) {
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

    this.launchTour();

    // Ctrl+K (Cmd+K) also while typing in a field, and never the browser's own search. Before the
    // palette's handler, which then takes every key.
    const key = (e: KeyboardEvent): void => {
      // The tour takes every key: no shortcut fires behind it
      if (this.tour().key(e)) return;
      const command = e.ctrlKey || e.metaKey;
      const search = command && !e.altKey && !e.shiftKey && e.key.toLowerCase() === 'k';
      // Asked for and not there yet: what is typed is for its field
      const early = searchOpen() && !popupOpen();
      if (!search && !early) return;
      e.preventDefault();
      e.stopImmediatePropagation();
      if (!search) {
        if (e.key === 'Escape') searchOpen.set(false);
        else if (e.key.length === 1 && !command) typeAhead(e.key);
        return;
      }
      if (searchOpen()) searchOpen.set(false);
      else if (!popupOpen()) {
        this.closeView(false);
        searchOpen.set(true);
      }
    };
    window.addEventListener('keydown', key, { capture: true });
    inject(DestroyRef).onDestroy(() =>
      window.removeEventListener('keydown', key, { capture: true }),
    );
  }

  private readonly tour = viewChild.required(TourCard);
  protected readonly tourWords = TOUR_WORDS;

  /** The tour by itself on the very first visit, or as ?tour= says, once the page is there */
  private launchTour(): void {
    const options = [...urlOptions().keys()].filter((name) => name !== 'tour');
    const asked = tourOption(tourSteps('', false).length);
    const done = Settings.shared.get(TOUR_DONE);
    const stored = storedSettings();
    const first = tourStarts({
      keeps: Settings.shared.persistent && stored !== null,
      saved: stored !== '',
      done: done === undefined ? null : done !== 'false',
      automated: navigator.webdriver,
      content: options.length > 0,
    });
    if (asked === -1 || (asked === null && !first)) return;
    const router = inject(Router);
    const loaded = router.events.subscribe((e) => {
      if (!(e instanceof NavigationEnd)) return;
      loaded.unsubscribe();
      // Closed before its end, it is there again next time; one that was asked for says nothing
      if (asked === null) Settings.shared.set(TOUR_DONE, false);
      showTour(asked ?? 0);
    });
  }

  /** From the View menu, which gets the focus back afterwards */
  protected startTour(): void {
    this.closeView(true);
    showTour();
  }

  private readonly injector = inject(Injector);
  protected readonly focus = focusMode;
  protected readonly searchOpen = searchOpen;
  protected readonly searchIcon = SEARCH_ICON;

  protected openSearch(e: MouseEvent): void {
    // After a mouse click the focus goes back to the page, so Space still plays
    if (e.detail > 0) (e.currentTarget as HTMLElement).blur();
    searchOpen.set(true);
  }

  /** View settings in the search palette: the menu of the header, which focus mode hides */
  protected showView(): void {
    setFocusMode(false);
    const menu = this.viewMenu().nativeElement;
    menu.open = true;
    // Once the header is there again and the menu has begun to unfold: before that it takes no focus
    const focus = () => menu.querySelector<HTMLElement>('input:checked')?.focus();
    afterNextRender(() => requestAnimationFrame(() => requestAnimationFrame(focus)), {
      injector: this.injector,
    });
  }

  /** Escape closes the View popup, then (nothing else being open or half done) leaves focus mode */
  protected escape(e: Event): void {
    if (this.viewMenu().nativeElement.open) return this.closeView(true);
    if (e.defaultPrevented) return;
    if (escapeLeaves(focusMode(), popupOpen(), pageCommands()?.escapeFirst?.() ?? false)) {
      setFocusMode(false);
      e.stopPropagation(); // the page keeps its tool
    }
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
