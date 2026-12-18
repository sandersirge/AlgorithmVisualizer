// The code view (code.ts), as tests/code_test.cpp: every algorithm and data structure has a Python
// snippet, its markers point at existing pseudocode lines, and every pseudocode line a run uses is
// carried out by some code line. (code_test.cpp also checks that code-snippets.ts equals code/*.py.)
import { describe, expect, it } from 'vitest';
import { Event } from './event';
import { ALL_PRESETS, makeGraph } from './graph';
import { GRAPH_ALGORITHMS } from './graph-algorithms';
import { GraphTracer } from './graph-state';
import { ALL_MAZES, Grid, generateMaze } from './grid';
import { GridGraph } from './grid-graph';
import { MazeTracer, mazeInfo, mazeRun, prepareMaze } from './mazes';
import { GRID_ALGORITHMS, findPath } from './paths';
import { ALL_DISTRIBUTIONS, makeData } from './random';
import { SortTracer } from './sort-state';
import { SORT_ALGORITHMS } from './sorts';
import { StructureTracer } from './structure-state';
import { DATA_STRUCTURES, parseOperations, randomOperations } from './structures';
import { CodeSpan, codeLinesFor, codeSnippets, findCode, parseCodeSnippet } from './code';

interface Entry {
  id: string;
  pseudocode: readonly string[];
  used: Set<number>;
}

function addLines(used: Set<number>, run: Iterator<Event>): void {
  let count = 0;
  for (let next = run.next(); !next.done; next = run.next()) {
    if (next.value.line >= 0) used.add(next.value.line);
    if (++count >= 200_000) break; // bogo sort
  }
}

/**
 * The same inputs as the parity test: every distribution, maze and graph preset; the data structures
 * run random operation lists of several sizes and seeds, and a few typed ones for the rarer cases
 */
function allEntries(): Entry[] {
  const entries: Entry[] = [];
  for (const a of SORT_ALGORITHMS) {
    const entry: Entry = { id: a.id, pseudocode: a.pseudocode, used: new Set() };
    for (const d of ALL_DISTRIBUTIONS) {
      addLines(entry.used, a.run(new SortTracer(makeData(Math.min(16, a.maxSize ?? 300), d, 3))));
    }
    entries.push(entry);
  }
  for (const a of GRID_ALGORITHMS) {
    const entry: Entry = { id: a.id, pseudocode: a.pseudocode, used: new Set() };
    for (const maze of ALL_MAZES) {
      for (const diagonal of [true, false]) {
        const grid = new Grid(15, 11);
        grid.diagonal = diagonal;
        generateMaze(grid, maze, 5);
        const edges = a.cellGraph ? new GridGraph(grid).edgeCount() : 0;
        const tracer = new GraphTracer(grid.nodeCount(), edges);
        addLines(
          entry.used,
          a.run(tracer, { space: grid, grid, start: grid.start, goal: grid.goal }),
        );
      }
    }
    if (findPath(a.id) && !a.gridOnly) {
      for (const preset of ALL_PRESETS) {
        for (const directed of [false, true]) {
          const graph = makeGraph(preset, 8, directed, 2);
          const tracer = new GraphTracer(graph.nodeCount(), graph.edgeCount(), false);
          addLines(
            entry.used,
            a.run(tracer, { space: graph, start: graph.start(), goal: graph.goal() }),
          );
        }
      }
    }
    entries.push(entry);
  }
  for (const a of GRAPH_ALGORITHMS) {
    const entry: Entry = { id: a.id, pseudocode: a.pseudocode, used: new Set() };
    for (const preset of ALL_PRESETS) {
      for (const directed of [false, true]) {
        const graph = makeGraph(preset, 8, directed, 2);
        const tracer = new GraphTracer(graph.nodeCount(), graph.edgeCount(), !!a.usesMatrix);
        addLines(entry.used, a.run(tracer, graph));
      }
    }
    entries.push(entry);
  }
  for (const kind of ALL_MAZES) {
    const info = mazeInfo(kind);
    const entry: Entry = { id: info.id, pseudocode: info.pseudocode, used: new Set() };
    for (const [width, height] of [
      [15, 11],
      [20, 13],
    ]) {
      const grid = new Grid(width, height);
      prepareMaze(grid, kind);
      addLines(entry.used, mazeRun(new MazeTracer(grid), grid, kind, 5));
    }
    entries.push(entry);
  }
  for (const s of DATA_STRUCTURES) {
    const entry: Entry = { id: s.id, pseudocode: s.pseudocode, used: new Set() };
    for (const size of [2, 6, 16, 24]) {
      for (let seed = 1; seed <= 8; seed++) {
        addLines(entry.used, s.run(new StructureTracer(), randomOperations(s.kind, size, seed)));
      }
    }
    for (const text of [
      'extract, insert 5, extract, extract',
      '1 2 3 4 5 6 7, delete 4, find 9',
      'union 0 1, union 1 0, find 1',
    ]) {
      addLines(entry.used, s.run(new StructureTracer(), parseOperations(text, s.kind).operations));
    }
    entries.push(entry);
  }
  return entries;
}

describe('code view', () => {
  it('parses markers, aliases and colours', () => {
    const s = parseCodeSnippet(
      'demo',
      '# also: one two\r\n' +
        'def f(a):  # @1\n' +
        "    x = 'b # @9'  # see # @2,3\n" +
        '    """doc\n' +
        '    more""" + 12\n' +
        '    return len(a)  # done\n',
    );
    expect(s.ids).toEqual(['demo', 'one', 'two']);
    expect(s.lines.length).toBe(5);
    expect(s.lines[0]).toMatchObject({ text: 'def f(a):', pseudocode: [0] });
    expect(s.lines[1]).toMatchObject({ text: "    x = 'b # @9'  # see", pseudocode: [1, 2] });
    expect(s.lines[4]).toMatchObject({ text: '    return len(a)  # done', pseudocode: [] });
    const parts = (i: number): [string, string][] =>
      s.lines[i].spans.map((p: CodeSpan) => [s.lines[i].text.slice(p.begin, p.end), p.kind]);
    expect(parts(0)).toEqual([['def', 'keyword']]);
    expect(parts(1)).toEqual([
      ["'b # @9'", 'string'],
      ['# see', 'comment'],
    ]);
    expect(parts(2)).toEqual([['"""doc', 'string']]);
    expect(parts(3)).toEqual([
      ['    more"""', 'string'],
      ['12', 'number'],
    ]);
    expect(parts(4)).toEqual([
      ['return', 'keyword'],
      ['len', 'builtin'],
      ['# done', 'comment'],
    ]);
    expect(codeLinesFor(s, 1)).toEqual([1]);
    expect(codeLinesFor(s, 7)).toEqual([]);
    expect(findCode('weighted_astar')).toBe(findCode('astar'));
    expect(findCode('astar')).toBeDefined();
    expect(findCode('no such algorithm')).toBeUndefined();
  });

  it('has a snippet for every algorithm and data structure, with markers on the lines its runs use', () => {
    const entries = allEntries();
    const problems: string[] = [];
    for (const entry of entries) {
      const snippet = findCode(entry.id);
      if (!snippet) {
        problems.push(`${entry.id}: no snippet`);
        continue;
      }
      snippet.lines.forEach((line, i) => {
        for (const p of line.pseudocode) {
          if (p < 0 || p >= entry.pseudocode.length) {
            problems.push(`${entry.id}: code line ${i + 1} marks pseudocode line ${p + 1}`);
          }
        }
      });
      for (const line of entry.used) {
        if (codeLinesFor(snippet, line).length === 0) {
          problems.push(`${entry.id}: pseudocode line ${line + 1} has no code`);
        }
      }
    }
    const ids = new Set(entries.map((e) => e.id));
    for (const snippet of codeSnippets()) {
      for (const id of snippet.ids) {
        if (!ids.has(id)) problems.push(`code/${snippet.name}.py: ${id} is not an algorithm`);
      }
    }
    expect(problems).toEqual([]);
    expect(entries.length).toBeGreaterThanOrEqual(92);
  }, 60_000); // runs every algorithm on many inputs
});
