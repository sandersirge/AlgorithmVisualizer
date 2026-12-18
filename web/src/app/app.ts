import { ChangeDetectionStrategy, Component, ElementRef, computed, viewChild } from '@angular/core';
import { RouterLink, RouterLinkActive, RouterOutlet } from '@angular/router';
import {
  Look,
  Palette,
  TEXT_SIZES,
  View,
  changeView,
  currentView,
  startTheme,
  themeVersion,
} from './shared/theme';

@Component({
  selector: 'app-root',
  changeDetection: ChangeDetectionStrategy.OnPush,
  imports: [RouterOutlet, RouterLink, RouterLinkActive],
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
    <div class="page"><router-outlet /></div>
  `,
  styles: `
    :host {
      display: flex;
      flex-direction: column;
      height: 100vh;
    }
    header {
      display: flex;
      align-items: center;
      gap: 24px;
      padding: 0 16px;
      height: calc(48px * var(--text-scale, 1));
      flex: 0 0 auto;
      background: var(--shell);
      border-bottom: 1px solid var(--border);
    }
    .brand {
      font-weight: 600;
      letter-spacing: 0.02em;
    }
    .logo {
      color: var(--accent);
      letter-spacing: -2px;
      margin-right: 6px;
    }
    nav {
      display: flex;
      gap: 4px;
      height: 100%;
    }
    nav a {
      display: flex;
      align-items: center;
      padding: 0 16px;
      color: var(--muted);
      text-decoration: none;
      border-bottom: 2px solid transparent;
      transition:
        color 0.15s,
        border-color 0.15s;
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
      padding: 4px 10px;
      border: 1px solid var(--border);
      border-radius: 6px;
      list-style: none;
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
    }
    .popup {
      position: absolute;
      right: 0;
      top: calc(100% + 6px);
      z-index: 20;
      width: max-content;
      padding: 10px 14px;
      background: var(--popup);
      border: 1px solid var(--border);
      border-radius: 8px;
      box-shadow: 0 6px 24px rgb(0 0 0 / 0.3);
      display: grid;
      gap: 8px;
    }
    fieldset {
      border: none;
      margin: 0;
      padding: 0;
      display: flex;
      flex-wrap: wrap;
      gap: 4px 14px;
    }
    legend {
      padding: 0;
      margin-bottom: 4px;
      color: var(--muted);
      font-size: calc(12px * var(--text-scale, 1));
    }
    label {
      display: inline-flex;
      align-items: center;
      gap: 6px;
      cursor: pointer;
    }
    .patterns {
      padding-top: 6px;
      border-top: 1px solid var(--border);
    }
    .source {
      color: var(--muted);
      font-size: calc(13px * var(--text-scale, 1));
    }
    .page {
      flex: 1;
      min-height: 0;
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
