import { ChangeDetectionStrategy, Component } from '@angular/core';
import { RouterLink, RouterLinkActive, RouterOutlet } from '@angular/router';

@Component({
  selector: 'app-root',
  changeDetection: ChangeDetectionStrategy.OnPush,
  imports: [RouterOutlet, RouterLink, RouterLinkActive],
  template: `
    <header>
      <div class="brand"><span class="logo">▮▯▮</span> Algorithm Visualizer</div>
      <nav>
        <a routerLink="/sorting" routerLinkActive="active">Sorting</a>
        <a routerLink="/grid" routerLinkActive="active">Grid</a>
        <a routerLink="/graph" routerLinkActive="active">Graph</a>
        <a routerLink="/structures" routerLinkActive="active">Data structures</a>
      </nav>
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
      height: 48px;
      flex: 0 0 48px;
      background: #14161b;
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
    .source {
      margin-left: auto;
      color: var(--muted);
      font-size: 13px;
    }
    .page {
      flex: 1;
      min-height: 0;
    }
  `,
})
export class App {}
