import { describe, expect, it } from 'vitest';
import { GRAPH_ALGORITHMS } from '../core/graph-algorithms';
import { PATH_ALGORITHMS } from '../core/paths';
import { captionText } from '../shared/run-controller';
import { CAPTION_WORDS, captionWords, worded } from './graph-captions';

// The per-algorithm caption wording (the desktop app's table in src/gui/graph_mode_panels.cpp; its
// captions are checked in tests/gui_logic_test.cpp)
describe('graph caption wording', () => {
  it('every row names a registered algorithm or family', () => {
    const keys = new Set([
      ...GRAPH_ALGORITHMS.flatMap((a) => [a.id, a.family]),
      ...PATH_ALGORITHMS.map((a) => a.id),
    ]);
    for (const row of CAPTION_WORDS) expect(keys.has(row.key), row.key).toBe(true);
  });

  it('the algorithm row comes first, then the family row, else the defaults', () => {
    expect(captionWords('hopcroft_karp', 'Flow and matching').group?.after).toBe(
      ' is on the left side',
    );
    expect(captionWords('dinic', 'Flow and matching').group?.after).toBe(' is on the source side');
    expect(captionWords('dijkstra', 'Shortest path (start to goal)')).toEqual({ key: '' });
  });

  it('words the new algorithms', () => {
    const text = (id: string, family: string, field: 'group' | 'tree' | 'path', group = 0) => {
      const wording = captionWords(id, family)[field];
      return wording ? captionText(worded(wording, 'X', '#fff', group)) : '';
    };
    expect(text('kosaraju', 'Directed graphs', 'group', 1)).toBe('X belongs to component 2');
    expect(text('greedy_colouring', 'Colouring', 'group', 0)).toBe('X gets colour 1');
    expect(text('dsatur', 'Colouring', 'group', 2)).toBe('X gets colour 3');
    expect(text('bipartite', 'Colouring', 'group', 1)).toBe('X goes on side 2');
    expect(text('articulation', 'Connectivity', 'tree')).toBe('Edge X is a bridge');
    expect(text('hierholzer', 'Walks and tours', 'tree')).toBe('Edge X goes into the tour');
    expect(text('kosaraju', 'Directed graphs', 'tree')).toBe('Follow X backwards');
    expect(text('tsp_2opt', 'Walks and tours', 'tree')).toBe('Edge X is on the tour');
    expect(text('articulation', 'Connectivity', 'path')).toBe('X is a cut vertex');
    expect(captionWords('hierholzer', 'Walks and tours').pathDirected?.after).toBe(
      ' has out-degree != in-degree',
    );
    expect(captionWords('bipartite', 'Colouring').rejected?.after).toBe(' is on the odd cycle');
    expect(captionWords('greedy_colouring', 'Colouring').released?.before).toBe('Done with edge ');
  });
});
