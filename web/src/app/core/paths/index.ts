import { ANY_ANGLE_SEARCHES } from './any-angle';
import { CELL_GRAPH_ALGORITHMS } from './cell-graph';
import { PathAlgorithm } from './common';
import { INCREMENTAL_SEARCHES } from './incremental';
import { BEAM_SEARCHES, INFORMED_SEARCHES } from './informed';
import { GRID_SEARCHES } from './jump-point';
import { MAZE_SOLVERS, WALL_FOLLOWERS } from './maze-solvers';
import { NEGATIVE_WEIGHT_SEARCHES } from './negative';
import { UNINFORMED_SEARCHES } from './uninformed';

export * from './common';

/**
 * The single-pair path searches (grid and graph views), in the desktop app's order. All of them
 * find a path whenever there is one, so they can race each other.
 */
export const PATH_ALGORITHMS: readonly PathAlgorithm[] = [
  ...UNINFORMED_SEARCHES,
  ...NEGATIVE_WEIGHT_SEARCHES,
  ...INFORMED_SEARCHES,
  ...GRID_SEARCHES,
  ...ANY_ANGLE_SEARCHES,
  ...INCREMENTAL_SEARCHES,
  ...MAZE_SOLVERS,
];

export function findPath(id: string): PathAlgorithm | undefined {
  return PATH_ALGORITHMS.find((a) => a.id === id);
}

/** The path searches, each extra after the last entry of its family (or at the end) */
function buildGridRegistry(): PathAlgorithm[] {
  const all = [...PATH_ALGORITHMS];
  for (const extra of [...BEAM_SEARCHES, ...WALL_FOLLOWERS, ...CELL_GRAPH_ALGORITHMS]) {
    let at = all.length;
    for (let i = all.length - 1; i >= 0; i--) {
      if (all[i].family === extra.family) {
        at = i + 1;
        break;
      }
    }
    all.splice(at, 0, extra);
  }
  return all;
}

/**
 * Everything the grid tab offers: the path searches plus grid-only algorithms that are not complete
 * searches (beam search, the wall followers) and graph algorithms on the grid's cells, each joining
 * its family (new families at the end)
 */
export const GRID_ALGORITHMS: readonly PathAlgorithm[] = buildGridRegistry();

export function findGridAlgorithm(id: string): PathAlgorithm | undefined {
  return GRID_ALGORITHMS.find((a) => a.id === id);
}
