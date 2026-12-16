import { PathAlgorithm } from './common';
import { INCREMENTAL_SEARCHES } from './incremental';
import { INFORMED_SEARCHES } from './informed';
import { GRID_SEARCHES } from './jump-point';
import { NEGATIVE_WEIGHT_SEARCHES } from './negative';
import { UNINFORMED_SEARCHES } from './uninformed';

export * from './common';

/** The single-pair path searches (grid and graph views), in the desktop app's order */
export const PATH_ALGORITHMS: readonly PathAlgorithm[] = [
  ...UNINFORMED_SEARCHES,
  ...NEGATIVE_WEIGHT_SEARCHES,
  ...INFORMED_SEARCHES,
  ...GRID_SEARCHES,
  ...INCREMENTAL_SEARCHES,
];

export function findPath(id: string): PathAlgorithm | undefined {
  return PATH_ALGORITHMS.find((a) => a.id === id);
}
