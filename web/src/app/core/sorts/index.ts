import { SortAlgorithm } from './common';
import { distributionSorts } from './distribution';
import { divideSorts } from './divide';
import { exchangeSorts } from './exchange';
import { insertionSorts } from './insertion';
import { noveltySorts } from './novelty';
import { selectionSorts } from './selection';

export type { SortAlgorithm } from './common';

/** All sorting algorithms in the order the app lists them (as the desktop registry) */
export const SORT_ALGORITHMS: readonly SortAlgorithm[] = [
  ...exchangeSorts,
  ...selectionSorts,
  ...insertionSorts,
  ...divideSorts,
  ...distributionSorts,
  ...noveltySorts,
];

export function findSort(id: string): SortAlgorithm | undefined {
  return SORT_ALGORITHMS.find((a) => a.id === id);
}
