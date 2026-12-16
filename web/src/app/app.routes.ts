import { Routes } from '@angular/router';

export const routes: Routes = [
  { path: '', pathMatch: 'full', redirectTo: 'sorting' },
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
  { path: '**', redirectTo: 'sorting' },
];
