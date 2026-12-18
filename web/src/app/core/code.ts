/**
 * The code view: a short Python implementation of every algorithm and data structure, shown next to
 * the pseudocode with the lines of the current pseudocode line highlighted (as core/code.hpp). The
 * snippets are the files code/<id>.py, copied into code-snippets.ts by `npm run code`. A line that
 * carries out pseudocode line k ends with the marker "# @k" (several: "# @2,3"); the markers are not
 * shown. A first line "# also: id id ..." names more algorithms that show the same snippet.
 */
import { CODE_SNIPPETS } from './code-snippets';

/** What a part of a code line is, for the syntax colours */
export type CodeToken = 'keyword' | 'builtin' | 'string' | 'number' | 'comment';

export interface CodeSpan {
  /** Characters [begin, end) of the line */
  begin: number;
  end: number;
  kind: CodeToken;
}

export interface CodeLine {
  /** Without the marker */
  text: string;
  /** The pseudocode lines it carries out (0-based, as Event.line) */
  pseudocode: number[];
  /** The coloured parts (the rest is plain) */
  spans: CodeSpan[];
}

export interface CodeSnippet {
  /** The file name without ".py": the first algorithm id */
  name: string;
  /** Every algorithm id that shows it (name first) */
  ids: string[];
  lines: CodeLine[];
}

const KEYWORDS = new Set(
  (
    'False None True and as assert break class continue def del elif else except finally for from ' +
    'global if import in is lambda nonlocal not or pass raise return try while with yield async await'
  ).split(' '),
);
const BUILTINS = new Set(
  (
    'abs all any dict enumerate float frozenset int isinstance iter len list map max min next print ' +
    'range reversed round self set sorted str sum super tuple zip'
  ).split(' '),
);

const identChar = (c: string): boolean => /[A-Za-z0-9_]/.test(c);

/** The line without its marker ("  # @3", "  # @2,3") and the lines it names (0-based) */
function stripMarker(line: string): [string, number[]] {
  const at = line.lastIndexOf('# @');
  if (at < 0) return [line, []];
  const rest = line.slice(at + 3).replace(/ +$/, '');
  if (!/^\d+(,\d+)*$/.test(rest)) return [line, []];
  return [line.slice(0, at).replace(/ +$/, ''), rest.split(',').map((n) => Number(n) - 1)];
}

/**
 * Colours one line. `state.quote` is the triple quote of a string still open from an earlier line
 * ('' = none); it is updated for the next line.
 */
function colour(line: string, state: { quote: string }): CodeSpan[] {
  const spans: CodeSpan[] = [];
  const n = line.length;
  let i = 0;
  if (state.quote) {
    const close = line.indexOf(state.quote);
    const end = close < 0 ? n : close + state.quote.length;
    spans.push({ begin: 0, end, kind: 'string' });
    if (close >= 0) state.quote = '';
    i = end;
  }
  while (i < n) {
    const c = line[i];
    if (c === '#') {
      spans.push({ begin: i, end: n, kind: 'comment' });
      break;
    }
    if (c === '"' || c === "'") {
      const triple = c.repeat(3);
      if (line.startsWith(triple, i)) {
        const close = line.indexOf(triple, i + 3);
        const end = close < 0 ? n : close + 3;
        if (close < 0) state.quote = triple;
        spans.push({ begin: i, end, kind: 'string' });
        i = end;
        continue;
      }
      let j = i + 1;
      while (j < n && line[j] !== c) j += line[j] === '\\' ? 2 : 1;
      const end = Math.min(j + 1, n);
      spans.push({ begin: i, end, kind: 'string' });
      i = end;
      continue;
    }
    if (identChar(c)) {
      let j = i;
      while (j < n && identChar(line[j])) j++;
      const word = line.slice(i, j);
      if (/[0-9]/.test(c)) spans.push({ begin: i, end: j, kind: 'number' });
      else if (KEYWORDS.has(word)) spans.push({ begin: i, end: j, kind: 'keyword' });
      else if (BUILTINS.has(word)) spans.push({ begin: i, end: j, kind: 'builtin' });
      i = j;
      continue;
    }
    i++;
  }
  return spans;
}

/** Splits a snippet's text into lines with their markers and colours (carriage returns are ignored) */
export function parseCodeSnippet(name: string, text: string): CodeSnippet {
  const snippet: CodeSnippet = { name, ids: [name], lines: [] };
  const state = { quote: '' };
  text.split('\n').forEach((raw, index) => {
    const line = raw.endsWith('\r') ? raw.slice(0, -1) : raw;
    if (index === 0 && line.startsWith('# also:')) {
      snippet.ids.push(...line.slice(7).split(' ').filter(Boolean));
      return;
    }
    const [code, pseudocode] = stripMarker(line);
    snippet.lines.push({ text: code, pseudocode, spans: colour(code, state) });
  });
  // The text ends with a newline: no empty last line
  while (snippet.lines.length && snippet.lines[snippet.lines.length - 1].text === '') {
    snippet.lines.pop();
  }
  return snippet;
}

let parsed: CodeSnippet[] | null = null;

/** All snippets, parsed once */
export function codeSnippets(): readonly CodeSnippet[] {
  parsed ??= Object.entries(CODE_SNIPPETS)
    .sort(([a], [b]) => (a < b ? -1 : a > b ? 1 : 0))
    .map(([name, text]) => parseCodeSnippet(name, text));
  return parsed;
}

/** The snippet an algorithm shows (by its registry id, e.g. "bubble" or "maze_eller") */
export function findCode(algorithmId: string): CodeSnippet | undefined {
  return codeSnippets().find((s) => s.ids.includes(algorithmId));
}

/** The code lines that carry out a pseudocode line (0-based), in order */
export function codeLinesFor(snippet: CodeSnippet, pseudocodeLine: number): number[] {
  const result: number[] = [];
  snippet.lines.forEach((line, i) => {
    if (line.pseudocode.includes(pseudocodeLine)) result.push(i);
  });
  return result;
}
