import { Routes } from '@angular/router';
import { Settings } from './shared/settings';

const TABS = ['sorting', 'grid', 'graph', 'structures'];
/** The tab from the last visit (the desktop app's app.tab) */
const lastTab = (): string => TABS[Settings.shared.getInt('app.tab', 0, 0, TABS.length - 1)];

export const routes: Routes = [
  { path: '', pathMatch: 'full', redirectTo: lastTab },
  {
    path: 'sorting',
    title: 'Sorting · Algorithm Visualizer',
    loadComponent: () => import('./sorting/sorting-page').then((m) => m.SortingPage),
  },
  {
    path: 'grid',
    title: 'Grid · Algorithm Visualizer',
    loadComponent: () => import('./grid/grid-page').then((m) => m.GridPage),
  },
  {
    path: 'graph',
    title: 'Graph · Algorithm Visualizer',
    loadComponent: () => import('./graph/graph-page').then((m) => m.GraphPage),
  },
  {
    path: 'structures',
    title: 'Data structures · Algorithm Visualizer',
    loadComponent: () => import('./structures/structures-page').then((m) => m.StructuresPage),
  },
  { path: '**', redirectTo: 'sorting' },
];
