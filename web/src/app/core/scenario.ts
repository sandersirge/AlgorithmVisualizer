// Scenarios: one tab's whole input as JSON or as a short share code, as in the desktop app
// (inc/core/json.hpp, inc/core/scenario.hpp, src/core/json.cpp, src/core/scenario.cpp). The JSON
// writer and reader and the codes are ported line for line, so both apps write byte for byte the same
// text and codes and give the same messages (scenario.spec.ts and tests/scenario_test.cpp check
// the same expected strings).
//
//   sorting     the values (0..999), the algorithm and the Numbers view option
//   grid        size, walls, weights, start, goal, diagonal moves, the algorithm, heuristic and w
//   graph       nodes (names and positions), weighted edges, directed, start, goal, the algorithm
//   structures  the structure and its operation list
// plus the step to open at. See inc/core/scenario.hpp for the JSON layout and the code.
import { Graph } from './graph';
import { Grid } from './grid';
import { heuristicFromId, heuristicId } from './paths';
import { Heuristic } from './search-space';
import { StructOpKind } from './structure-state';
import {
  MAX_ELEMENTS,
  MAX_KEY,
  MAX_OPERATIONS,
  Operation,
  StructureKind,
} from './structures/common';
import { findDataStructure } from './structures/registry';

// ---- JSON -----------------------------------------------------------------------------------------

/** A JSON object that keeps its members in order (as the desktop Json class) */
export class JsonObject {
  readonly members: [string, Json][] = [];

  constructor(members: [string, Json][] = []) {
    this.members.push(...members);
  }

  /** The last member with that key, or undefined */
  find(key: string): Json | undefined {
    for (let i = this.members.length - 1; i >= 0; i--) {
      if (this.members[i][0] === key) return this.members[i][1];
    }
    return undefined;
  }

  set(key: string, value: Json): this {
    this.members.push([key, value]);
    return this;
  }
}

export type Json = null | boolean | number | string | Json[] | JsonObject;

/** Digits without trailing zeros and the decimal exponent: the value is 0.DIGITS * 10^point */
interface Decimal {
  digits: string;
  point: number;
}

/** A positive number as text ("0.00012", "123.5", "1.25e-5") as digits and exponent */
function fromText(text: string): Decimal {
  const e = text.indexOf('e');
  const mantissa = e < 0 ? text : text.slice(0, e);
  const exponent = e < 0 ? 0 : Number(text.slice(e + 1));
  const dot = mantissa.indexOf('.');
  const before = dot < 0 ? mantissa.length : dot;
  let digits = mantissa.replace('.', '');
  // Leading zeros move the point; trailing zeros go
  const zeros = digits.search(/[^0]/);
  if (zeros < 0) return { digits: '0', point: 1 };
  digits = digits.slice(zeros).replace(/(.)0+$/, '$1');
  return { digits, point: before - zeros + exponent };
}

/** The decimal value as text, as JavaScript's Number.prototype.toString lays it out */
function layout(negative: boolean, decimal: Decimal): string {
  const d = decimal.digits;
  const k = d.length;
  const n = decimal.point;
  let text = negative ? '-' : '';
  if (k <= n && n <= 21) text += d + '0'.repeat(n - k);
  else if (0 < n && n <= 21) text += d.slice(0, n) + '.' + d.slice(n);
  else if (-6 < n && n <= 0) text += '0.' + '0'.repeat(-n) + d;
  else {
    const exponent = n - 1;
    text += d.slice(0, 1);
    if (k > 1) text += '.' + d.slice(1);
    text += `e${exponent < 0 ? '-' : '+'}${Math.abs(exponent)}`;
  }
  return text;
}

/** The decimal rounded to p digits, halves up (as the desktop app rounds) */
function rounded(exact: Decimal, p: number): Decimal {
  if (exact.digits.length <= p) return exact;
  const digits = exact.digits.slice(0, p).split('');
  let point = exact.point;
  if (exact.digits[p] >= '5') {
    let i = p - 1;
    while (i >= 0 && digits[i] === '9') {
      digits[i] = '0';
      i--;
    }
    if (i < 0) {
      digits.unshift('1');
      digits.pop();
      point++;
    } else {
      digits[i] = String.fromCharCode(digits[i].charCodeAt(0) + 1);
    }
  }
  return { digits: digits.join('').replace(/(.)0+$/, '$1'), point };
}

function scientific(decimal: Decimal): string {
  let text = decimal.digits.slice(0, 1);
  if (decimal.digits.length > 1) text += '.' + decimal.digits.slice(1);
  return `${text}e${decimal.point - 1}`;
}

/**
 * A number as JSON writes it: integers in full ("120"), other values as the shortest text that reads
 * back as the same number ("0.25", "1e-7", "1.5e+21"). A value that is a 32-bit float (a graph node
 * position) gets the shortest text that reads back as the same float. NaN and infinities: "null".
 */
export function formatJsonNumber(value: number): string {
  if (!Number.isFinite(value)) return 'null';
  if (value === 0) return '0';
  const negative = value < 0;
  const magnitude = Math.abs(value);
  const single = Math.fround(magnitude);
  if (single === magnitude) {
    // The float's exact digits (at most 100 here), then the fewest that read back as the float.
    // Reading goes through a double, as the desktop app reads it.
    const exact = fromText(magnitude.toExponential(99));
    for (let p = 1; p <= 9; p++) {
      const candidate = rounded(exact, p);
      if (Math.fround(Number(scientific(candidate))) === single) return layout(negative, candidate);
    }
  }
  // The shortest text that reads back as the double
  return layout(negative, fromText(magnitude.toExponential()));
}

export type JsonStyle = 'compact' | 'pretty';

/** Pretty style: on one line when it holds no containers (and, for an array, no strings) */
function inlined(value: Json[] | JsonObject): boolean {
  if (Array.isArray(value)) {
    return value.every((item) => !isContainer(item) && typeof item !== 'string');
  }
  return value.members.every(([, member]) => !isContainer(member));
}

function isContainer(value: Json): value is Json[] | JsonObject {
  return Array.isArray(value) || value instanceof JsonObject;
}

function write(value: Json, style: JsonStyle, depth: number): string {
  if (value === null) return 'null';
  if (typeof value === 'boolean') return value ? 'true' : 'false';
  if (typeof value === 'number') return formatJsonNumber(value);
  if (typeof value === 'string') return JSON.stringify(value);
  const isArray = Array.isArray(value);
  const count = isArray ? value.length : value.members.length;
  let out = isArray ? '[' : '{';
  if (count > 0) {
    const pretty = style === 'pretty';
    const oneLine = pretty && depth > 0 && inlined(value);
    const indent = pretty && !oneLine ? '\n' + ' '.repeat((depth + 1) * 2) : '';
    for (let i = 0; i < count; i++) {
      if (i > 0) out += oneLine ? ', ' : ',';
      out += indent;
      if (isArray) out += write(value[i], style, depth + 1);
      else {
        const [key, member] = value.members[i];
        out += JSON.stringify(key) + (pretty ? ': ' : ':') + write(member, style, depth + 1);
      }
    }
    if (pretty && !oneLine) out += '\n' + ' '.repeat(depth * 2);
  }
  return out + (isArray ? ']' : '}');
}

/**
 * Compact: no spaces or newlines. Pretty: two spaces per level; arrays and objects that hold no arrays
 * or objects stay on one line ("[1, 2, 3]", {"x": 1, "y": 2}), except arrays of strings (one per line)
 */
export function writeJson(value: Json, style: JsonStyle = 'pretty'): string {
  return write(value, style, 0);
}

export interface JsonError {
  offset: number; // UTF-16 code units from the start (bytes in the desktop app)
  line: number; // counted from 1
  column: number;
  message: string;
}

/** "line 3, column 14: expected ',' or '}' in an object" */
export function jsonErrorText(error: JsonError): string {
  return `line ${error.line}, column ${error.column}: ${error.message}`;
}

export type JsonParse = { value: Json; error: null } | { value: null; error: JsonError };

const MAX_DEPTH = 100;

class ParseFailure {
  constructor(readonly error: JsonError) {}
}

class Parser {
  private at = 0;

  constructor(private readonly text: string) {}

  run(): JsonParse {
    try {
      this.skipSpace();
      const value = this.value(0);
      this.skipSpace();
      if (this.at < this.text.length) this.fail('text after the end of the value');
      return { value, error: null };
    } catch (e) {
      if (e instanceof ParseFailure) return { value: null, error: e.error };
      throw e;
    }
  }

  private fail(message: string): never {
    let line = 1;
    let lineStart = 0;
    for (let i = 0; i < this.at && i < this.text.length; i++) {
      if (this.text[i] === '\n') {
        line++;
        lineStart = i + 1;
      }
    }
    throw new ParseFailure({ offset: this.at, line, column: this.at - lineStart + 1, message });
  }

  private unexpected(): never {
    if (this.at >= this.text.length) this.fail('unexpected end of the text');
    const c = this.text.charCodeAt(this.at);
    this.fail(
      c >= 0x20 && c < 0x7f
        ? `unexpected character '${this.text[this.at]}'`
        : `unexpected character (code ${c})`,
    );
  }

  private skipSpace(): void {
    while (this.at < this.text.length && ' \t\n\r'.includes(this.text[this.at])) this.at++;
  }

  private literal(word: string): boolean {
    if (!this.text.startsWith(word, this.at)) return false;
    this.at += word.length;
    return true;
  }

  private value(depth: number): Json {
    if (this.at >= this.text.length) this.unexpected();
    const c = this.text[this.at];
    if (c === '{' || c === '[') {
      if (depth >= MAX_DEPTH) this.fail('nested too deeply');
      return c === '{' ? this.object(depth + 1) : this.array(depth + 1);
    }
    if (c === '"') return this.string();
    if (c === '-' || (c >= '0' && c <= '9')) return this.number();
    if (this.literal('true')) return true;
    if (this.literal('false')) return false;
    if (this.literal('null')) return null;
    this.unexpected();
  }

  private object(depth: number): JsonObject {
    this.at++; // {
    const result = new JsonObject();
    this.skipSpace();
    if (this.text[this.at] === '}') {
      this.at++;
      return result;
    }
    for (;;) {
      this.skipSpace();
      if (this.at >= this.text.length) this.unexpected();
      if (this.text[this.at] !== '"') this.fail('expected a string key');
      const keyAt = this.at;
      const key = this.string();
      if (result.find(key) !== undefined) {
        this.at = keyAt;
        this.fail(`duplicate key "${key}"`);
      }
      this.skipSpace();
      if (this.at >= this.text.length) this.unexpected();
      if (this.text[this.at] !== ':') this.fail("expected ':' after a key");
      this.at++;
      this.skipSpace();
      result.set(key, this.value(depth));
      this.skipSpace();
      if (this.text[this.at] === ',') {
        this.at++;
        continue;
      }
      if (this.text[this.at] === '}') {
        this.at++;
        return result;
      }
      if (this.at >= this.text.length) this.unexpected();
      this.fail("expected ',' or '}' in an object");
    }
  }

  private array(depth: number): Json[] {
    this.at++; // [
    const result: Json[] = [];
    this.skipSpace();
    if (this.text[this.at] === ']') {
      this.at++;
      return result;
    }
    for (;;) {
      this.skipSpace();
      result.push(this.value(depth));
      this.skipSpace();
      if (this.text[this.at] === ',') {
        this.at++;
        continue;
      }
      if (this.text[this.at] === ']') {
        this.at++;
        return result;
      }
      if (this.at >= this.text.length) this.unexpected();
      this.fail("expected ',' or ']' in an array");
    }
  }

  private number(): number {
    const start = this.at;
    const digit = (): boolean => this.at < this.text.length && /[0-9]/.test(this.text[this.at]);
    const digits = (): boolean => {
      const from = this.at;
      while (digit()) this.at++;
      return this.at > from;
    };
    const invalid = (): never => {
      this.at = start;
      this.fail('invalid number');
    };
    if (this.text[this.at] === '-') this.at++;
    if (this.text[this.at] === '0') this.at++;
    else if (!digits()) invalid();
    if (this.text[this.at] === '.') {
      this.at++;
      if (!digits()) invalid();
    }
    if (this.text[this.at] === 'e' || this.text[this.at] === 'E') {
      this.at++;
      if (this.text[this.at] === '+' || this.text[this.at] === '-') this.at++;
      if (!digits()) invalid();
    }
    if (digit() || this.text[this.at] === '.') invalid(); // "01", "1.2.3"
    const value = Number(this.text.slice(start, this.at));
    if (!Number.isFinite(value)) {
      this.at = start;
      this.fail('number out of range');
    }
    return value;
  }

  /** Four hex digits after "\u" (at is on the backslash); -1 when invalid */
  private unicodeEscape(): number {
    const hex = this.text.slice(this.at + 2, this.at + 6);
    return /^[0-9a-fA-F]{4}$/.test(hex) ? parseInt(hex, 16) : -1;
  }

  private string(): string {
    const start = this.at;
    this.at++; // "
    let out = '';
    for (;;) {
      if (this.at >= this.text.length) {
        this.at = start;
        this.fail('unterminated string');
      }
      const c = this.text.charCodeAt(this.at);
      if (c === 0x22) {
        this.at++;
        return out;
      }
      if (c < 0x20) this.fail('control character in a string');
      if (c !== 0x5c) {
        out += this.text[this.at];
        this.at++;
        continue;
      }
      if (this.at + 1 >= this.text.length) {
        this.at = start;
        this.fail('unterminated string');
      }
      const e = this.text[this.at + 1];
      const k = '"\\/bfnrt'.indexOf(e);
      if (k >= 0) {
        out += '"\\/\b\f\n\r\t'[k];
        this.at += 2;
        continue;
      }
      if (e !== 'u') {
        const code = e.charCodeAt(0);
        this.fail(code >= 0x20 && code < 0x7f ? `invalid escape '\\${e}'` : 'invalid escape');
      }
      const code = this.unicodeEscape();
      if (code < 0) this.fail('invalid \\u escape');
      if (code >= 0xdc00 && code <= 0xdfff) this.fail('lone surrogate in a \\u escape');
      if (code >= 0xd800 && code <= 0xdbff) {
        const high = this.at;
        this.at += 6;
        const low =
          this.text[this.at] === '\\' && this.text[this.at + 1] === 'u' ? this.unicodeEscape() : -1;
        if (low < 0xdc00 || low > 0xdfff) {
          this.at = high;
          this.fail('lone surrogate in a \\u escape');
        }
        out += String.fromCharCode(code, low);
        this.at += 6;
        continue;
      }
      out += String.fromCharCode(code);
      this.at += 6;
    }
  }
}

/** Strict JSON: one value, whitespace around it; duplicate keys are an error; at most 100 levels */
export function parseJson(text: string): JsonParse {
  return new Parser(text).run();
}

// ---- Scenarios ------------------------------------------------------------------------------------

export type ScenarioTab = 'sorting' | 'grid' | 'graph' | 'structures';
/** In this order in the codes */
export const SCENARIO_TABS: readonly ScenarioTab[] = ['sorting', 'grid', 'graph', 'structures'];
const TAB_NAMES = ['Sorting', 'Grid', 'Graph', 'Data structures'];

/** "Sorting", "Grid", "Graph", "Data structures" (the tab titles) */
export function scenarioTabName(tab: ScenarioTab): string {
  return TAB_NAMES[SCENARIO_TABS.indexOf(tab)];
}

export const SCENARIO_VERSION = 1;
export const MAX_SCENARIO_VALUE = 999;
export const MIN_SCENARIO_VALUES = 2;
export const MAX_SCENARIO_VALUES = 10_000;
export const MIN_SCENARIO_GRID = 5;
export const MAX_SCENARIO_WIDTH = 200;
export const MAX_SCENARIO_HEIGHT = 150;
export const MAX_SCENARIO_STEP = 999_999_999;
export const MAX_SCENARIO_WEIGHT = 999_999;

export interface SortInput {
  tab: 'sorting';
  values: number[];
  showNumbers: boolean;
}
export interface GridInput {
  tab: 'grid';
  grid: Grid;
  heuristic: Heuristic;
  /** weighted A*'s w: 10..50 in steps of 5 */
  weightTenths: number;
}
export interface GraphInput {
  tab: 'graph';
  graph: Graph;
}
export interface StructuresInput {
  tab: 'structures';
  operations: Operation[];
}

export interface Scenario {
  /** The algorithm id (data structures: the structure id); empty = keep the tab's */
  algorithm: string;
  /** The playback step to open at */
  step: number;
  input: SortInput | GridInput | GraphInput | StructuresInput;
}

export interface ScenarioRead {
  /** null: error says why */
  scenario: Scenario | null;
  error: string;
  /** Something was changed to fit (shown after loading) */
  notes: string[];
}

/** Same tab, algorithm, step and input (as the desktop operator==) */
export function scenarioEquals(a: Scenario, b: Scenario): boolean {
  if (a.algorithm !== b.algorithm || a.step !== b.step) return false;
  const x = a.input;
  const y = b.input;
  if (x.tab === 'sorting' && y.tab === 'sorting')
    return (
      x.showNumbers === y.showNumbers &&
      x.values.length === y.values.length &&
      x.values.every((v, i) => v === y.values[i])
    );
  if (x.tab === 'grid' && y.tab === 'grid')
    return (
      x.grid.equals(y.grid) && x.heuristic === y.heuristic && x.weightTenths === y.weightTenths
    );
  if (x.tab === 'graph' && y.tab === 'graph') return x.graph.equals(y.graph);
  if (x.tab === 'structures' && y.tab === 'structures')
    return (
      x.operations.length === y.operations.length &&
      x.operations.every(
        (op, i) =>
          op.kind === y.operations[i].kind &&
          op.a === y.operations[i].a &&
          op.b === y.operations[i].b &&
          op.keys.length === y.operations[i].keys.length &&
          op.keys.every((k, j) => k === y.operations[i].keys[j]),
      )
    );
  return false;
}

const FORMAT = 'algoviz-scenario';

/** Thrown inside the readers; the message is the error shown */
class ScenarioError {
  constructor(readonly message: string) {}
}

function fail(message: string): never {
  throw new ScenarioError(message);
}

// ---- Building and checking the input of each tab (shared by the JSON and the code reader) ----------

function buildSort(values: number[], showNumbers: boolean): SortInput {
  const count = values.length;
  if (count < MIN_SCENARIO_VALUES || count > MAX_SCENARIO_VALUES) {
    fail(
      `values: ${count} numbers; a scenario has ${MIN_SCENARIO_VALUES} to ${MAX_SCENARIO_VALUES}`,
    );
  }
  values.forEach((value, i) => {
    if (value < 0 || value > MAX_SCENARIO_VALUE)
      fail(`values[${i}]: ${value} is outside 0..${MAX_SCENARIO_VALUE}`);
  });
  return { tab: 'sorting', values: [...values], showNumbers };
}

function checkGridSize(width: number, height: number): void {
  if (width < MIN_SCENARIO_GRID || width > MAX_SCENARIO_WIDTH)
    fail(`width: ${width} is outside ${MIN_SCENARIO_GRID}..${MAX_SCENARIO_WIDTH}`);
  if (height < MIN_SCENARIO_GRID || height > MAX_SCENARIO_HEIGHT)
    fail(`height: ${height} is outside ${MIN_SCENARIO_GRID}..${MAX_SCENARIO_HEIGHT}`);
}

interface Cell {
  x: number;
  y: number;
}

function buildGrid(
  width: number,
  height: number,
  diagonal: boolean,
  heuristic: string,
  weight: number,
  start: Cell,
  goal: Cell,
  cells: number[],
  notes: string[],
): GridInput {
  const grid = new Grid(width, height);
  grid.diagonal = diagonal;
  for (const [cell, name] of [
    [start, 'start'],
    [goal, 'goal'],
  ] as const) {
    if (!grid.inside(cell.x, cell.y))
      fail(`${name}: (${cell.x}, ${cell.y}) is outside the ${width} x ${height} grid`);
  }
  const startCell = grid.index(start.x, start.y);
  const goalCell = grid.index(goal.x, goal.y);
  if (startCell === goalCell) fail('start and goal are the same cell');
  grid.setStartAndGoal(startCell, goalCell);
  for (let cell = 0; cell < grid.nodeCount(); cell++) grid.setWeight(cell, cells[cell]);
  let found = heuristicFromId(heuristic);
  if (found === undefined) {
    found = Heuristic.Default;
    notes.push(`Unknown heuristic "${heuristic}": using the default.`);
  }
  const clamped = Math.min(Math.max(weight, 0), 10);
  const tenths = Math.min(Math.max(5 * Math.floor(clamped * 2 + 0.5), 10), 50);
  if (tenths !== weight * 10) {
    notes.push(
      `The weight w = ${formatJsonNumber(weight)} became ${formatJsonNumber(tenths / 10)} (1 to 5 in steps of 0.5).`,
    );
  }
  return { tab: 'grid', grid, heuristic: found, weightTenths: tenths };
}

interface RawNode {
  name: string;
  x: number;
  y: number;
}

interface RawEdge {
  from: string;
  to: string;
  weight: number;
}

function buildGraph(
  directed: boolean,
  nodes: RawNode[],
  edges: RawEdge[],
  start: string | null,
  goal: string | null,
  notes: string[],
): GraphInput {
  if (nodes.length > Graph.MAX_NODES)
    fail(`nodes: ${nodes.length} nodes; at most ${Graph.MAX_NODES}`);
  const graph = new Graph();
  graph.setDirected(directed);
  let moved = false;
  nodes.forEach((node, i) => {
    if (node.name === '') fail(`nodes[${i}]: the name is empty`);
    for (let j = 0; j < i; j++) {
      if (nodes[j].name === node.name) fail(`nodes[${i}]: the name "${node.name}" is used twice`);
    }
    if (!Number.isFinite(node.x) || !Number.isFinite(node.y))
      fail(`nodes[${i}]: the position is not a number`);
    const x = Math.fround(node.x);
    const y = Math.fround(node.y);
    moved = moved || x < 0 || x > 1 || y < 0 || y > 1;
    graph.addNode(x, y);
  });
  if (moved) notes.push('Node positions outside 0..1 were moved to the edge.');
  const nodeOf = (name: string, where: string): number => {
    const index = nodes.findIndex((n) => n.name === name);
    if (index < 0) fail(`${where}: no node named "${name}"`);
    return index;
  };
  edges.forEach((edge, i) => {
    const where = `edges[${i}]`;
    const from = nodeOf(edge.from, where);
    const to = nodeOf(edge.to, where);
    if (from === to) fail(`${where}: an edge from ${edge.from} to itself`);
    if (edge.weight < -MAX_SCENARIO_WEIGHT || edge.weight > MAX_SCENARIO_WEIGHT) {
      fail(
        `${where}: the weight ${edge.weight} is outside -${MAX_SCENARIO_WEIGHT}..${MAX_SCENARIO_WEIGHT}`,
      );
    }
    if (graph.findEdge(from, to) >= 0)
      fail(`${where}: a second edge between ${edge.from} and ${edge.to}`);
    graph.addEdge(from, to, edge.weight);
  });
  const last = Math.max(0, graph.nodeCount() - 1);
  graph.setStart(start !== null ? nodeOf(start, 'start') : 0);
  graph.setGoal(goal !== null ? nodeOf(goal, 'goal') : last);
  return { tab: 'graph', graph };
}

function operationString(op: Operation): string {
  switch (op.kind) {
    case StructOpKind.Insert:
      return `insert ${op.a}`;
    case StructOpKind.Delete:
      return `delete ${op.a}`;
    case StructOpKind.Find:
      return `find ${op.a}`;
    case StructOpKind.ExtractMin:
      return 'extract';
    case StructOpKind.Build:
      return ['build', ...op.keys].join(' ');
    case StructOpKind.Union:
      return `union ${op.a} ${op.b}`;
    case StructOpKind.Create:
      return `make ${op.a} sets`;
  }
}

function buildStructures(operations: Operation[], structure: string): StructuresInput {
  const create = operations.length > 0 && operations[0].kind === StructOpKind.Create;
  if (operations.length === 0) fail('operations: the list is empty');
  if (operations.length > MAX_OPERATIONS + (create ? 1 : 0))
    fail(`operations: ${operations.length} operations; at most ${MAX_OPERATIONS}`);
  operations.forEach((op, i) => {
    const numbers = [...op.keys];
    if (op.kind !== StructOpKind.ExtractMin && op.kind !== StructOpKind.Build) numbers.push(op.a);
    if (op.kind === StructOpKind.Union) numbers.push(op.b);
    if (op.kind === StructOpKind.Build && op.keys.length === 0)
      fail(`operations[${i}]: build needs keys`);
    for (const number of numbers) {
      if (number < 0 || number > MAX_KEY)
        fail(`operations[${i}]: ${number} is outside 0..${MAX_KEY}`);
    }
  });
  const found = findDataStructure(structure);
  if (found) {
    const error = checkOperations(operations, found.kind);
    if (error) fail(error);
  }
  return { tab: 'structures', operations };
}

/**
 * The operation list for a structure: union-find lists get a Create of enough sets first when they
 * have none. Returns an error (empty = fine): an operation the structure does not have, an element
 * outside the sets.
 */
export function checkOperations(operations: Operation[], kind: StructureKind): string {
  const heap = kind === StructureKind.Heap;
  const sets = kind === StructureKind.UnionFind;
  const words = heap
    ? 'insert, extract or build'
    : sets
      ? 'union or find'
      : 'insert, delete or find';
  let made = -1; // union-find: the sets made by a Create first
  for (let i = 0; i < operations.length; i++) {
    const op = operations[i];
    const text = operationString(op);
    const allowed = sets
      ? op.kind === StructOpKind.Union ||
        op.kind === StructOpKind.Find ||
        op.kind === StructOpKind.Create
      : heap
        ? op.kind === StructOpKind.Insert ||
          op.kind === StructOpKind.ExtractMin ||
          op.kind === StructOpKind.Build
        : op.kind === StructOpKind.Insert ||
          op.kind === StructOpKind.Delete ||
          op.kind === StructOpKind.Find;
    if (!allowed) return `operations[${i}]: "${text}" does not work here: use ${words}.`;
    if (!sets) continue;
    if (op.kind === StructOpKind.Create) {
      if (i > 0) return `operations[${i}]: "${text}" can only come first`;
      if (op.a < 1 || op.a > MAX_ELEMENTS)
        return `operations[${i}]: "${text}": 1 to ${MAX_ELEMENTS} sets`;
      made = op.a;
      continue;
    }
    for (const element of [op.a, op.b]) {
      if (element >= MAX_ELEMENTS)
        return `operations[${i}]: "${text}": elements are 0..${MAX_ELEMENTS - 1}`;
      if (made > 0 && element >= made)
        return `operations[${i}]: "${text}": only ${made} sets are made`;
    }
  }
  if (sets && made < 0) {
    let largest = 1;
    for (const op of operations) largest = Math.max(largest, op.a, op.b);
    operations.unshift({ kind: StructOpKind.Create, a: largest + 1, b: -1, keys: [] });
  }
  return '';
}

// ---- JSON -----------------------------------------------------------------------------------------

function member(object: JsonObject, key: string): Json {
  const found = object.find(key);
  if (found === undefined) fail(`${key} is missing`);
  return found;
}

function wholeNumber(value: Json, path: string): number {
  if (
    typeof value !== 'number' ||
    Math.floor(value) !== value ||
    Math.abs(value) > 9_007_199_254_740_991
  )
    fail(`${path} must be a whole number`);
  return value;
}

function number(value: Json, path: string): number {
  if (typeof value !== 'number') fail(`${path} must be a number`);
  return value;
}

function boolean(value: Json, path: string): boolean {
  if (typeof value !== 'boolean') fail(`${path} must be true or false`);
  return value;
}

function text(value: Json, path: string): string {
  if (typeof value !== 'string') fail(`${path} must be text`);
  return value;
}

function array(value: Json, path: string): Json[] {
  if (!Array.isArray(value)) fail(`${path} must be a list`);
  return value;
}

function object(value: Json, path: string): JsonObject {
  if (!(value instanceof JsonObject)) fail(`${path} must be an object`);
  return value;
}

function cellOf(value: Json, path: string): Cell {
  const items = array(value, path);
  if (items.length !== 2) fail(`${path} must be [x, y]`);
  return { x: wholeNumber(items[0], `${path}[0]`), y: wholeNumber(items[1], `${path}[1]`) };
}

function toJson(scenario: Scenario): JsonObject {
  const json = new JsonObject();
  const input = scenario.input;
  json.set('format', FORMAT);
  json.set('version', SCENARIO_VERSION);
  json.set('tab', input.tab);
  if (scenario.algorithm !== '')
    json.set(input.tab === 'structures' ? 'structure' : 'algorithm', scenario.algorithm);
  switch (input.tab) {
    case 'sorting':
      json.set('values', [...input.values]);
      json.set('numbers', input.showNumbers);
      break;
    case 'grid': {
      const grid = input.grid;
      const cell = (c: number): Json[] => [grid.xOf(c), grid.yOf(c)];
      json.set('width', grid.width);
      json.set('height', grid.height);
      json.set('diagonal', grid.diagonal);
      json.set('heuristic', heuristicId(input.heuristic));
      json.set('weight', input.weightTenths / 10);
      json.set('start', cell(grid.start));
      json.set('goal', cell(grid.goal));
      const rows: Json[] = [];
      for (let y = 0; y < grid.height; y++) {
        let row = '';
        for (let x = 0; x < grid.width; x++) {
          const weight = grid.weight(grid.index(x, y));
          row += weight === Grid.WALL ? '#' : weight === 1 ? '.' : String(weight);
        }
        rows.push(row);
      }
      json.set('rows', rows);
      break;
    }
    case 'graph': {
      const graph = input.graph;
      json.set('directed', graph.directed());
      if (graph.nodeCount() > 0) {
        json.set('start', Graph.nodeName(graph.start()));
        json.set('goal', Graph.nodeName(graph.goal()));
      }
      json.set(
        'nodes',
        graph.nodes().map(
          (node, i) =>
            new JsonObject([
              ['name', Graph.nodeName(i)],
              ['x', node.x],
              ['y', node.y],
            ]),
        ),
      );
      json.set(
        'edges',
        graph.edges().map(
          (edge) =>
            new JsonObject([
              ['from', Graph.nodeName(edge.from)],
              ['to', Graph.nodeName(edge.to)],
              ['weight', edge.weight],
            ]),
        ),
      );
      break;
    }
    case 'structures':
      json.set('operations', input.operations.map(operationString));
      break;
  }
  if (scenario.step > 0) json.set('step', scenario.step);
  return json;
}

/** "insert 5", "build 4 8 1", "union 3 7", "make 12 sets", "extract" (any letter case and spacing) */
function parseOperation(line: string, index: number): Operation {
  const words = line
    .split(/[ \t\n\v\f\r]+/)
    .filter(Boolean)
    .map((w) => w.replace(/[A-Z]/g, (c) => c.toLowerCase()));
  const bad = (): never =>
    fail(
      `operations[${index}]: "${line}" is not an operation (insert N, delete N, find N, extract, build N ..., union A B, make N sets)`,
    );
  const numberAt = (i: number): number => {
    if (i >= words.length || !/^[0-9]{1,9}$/.test(words[i])) bad();
    return Number(words[i]);
  };
  if (words.length === 0) bad();
  const verb = words[0];
  const op: Operation = { kind: StructOpKind.Insert, a: 0, b: -1, keys: [] };
  if (verb === 'insert' || verb === 'delete' || verb === 'find') {
    op.kind =
      verb === 'insert'
        ? StructOpKind.Insert
        : verb === 'delete'
          ? StructOpKind.Delete
          : StructOpKind.Find;
    op.a = numberAt(1);
    if (words.length !== 2) bad();
  } else if (verb === 'extract' && words.length === 1) {
    op.kind = StructOpKind.ExtractMin;
  } else if (verb === 'build' && words.length >= 2) {
    op.kind = StructOpKind.Build;
    for (let i = 1; i < words.length; i++) op.keys.push(numberAt(i));
  } else if (verb === 'union' && words.length === 3) {
    op.kind = StructOpKind.Union;
    op.a = numberAt(1);
    op.b = numberAt(2);
  } else if (verb === 'make' && words.length === 3 && words[2] === 'sets') {
    op.kind = StructOpKind.Create;
    op.a = numberAt(1);
  } else {
    bad();
  }
  return op;
}

function fromJson(json: Json, notes: string[]): Scenario {
  if (!(json instanceof JsonObject)) fail('A scenario is a JSON object: { ... }');
  const format = json.find('format');
  if (format !== FORMAT) fail(`This is not an algoviz scenario: "format" must be "${FORMAT}"`);
  const version = wholeNumber(member(json, 'version'), 'version');
  if (version > SCENARIO_VERSION) {
    fail(
      `This scenario has format version ${version}; this app reads version ${SCENARIO_VERSION}. A newer version of the app can load it.`,
    );
  }
  if (version < 1) fail(`version must be ${SCENARIO_VERSION}`);
  const tabId = text(member(json, 'tab'), 'tab');
  const tab = SCENARIO_TABS.find((t) => t === tabId);
  if (!tab) fail(`Unknown tab "${tabId}": use sorting, grid, graph or structures`);
  const idKey = tab === 'structures' ? 'structure' : 'algorithm';
  const id = json.find(idKey);
  const algorithm = id !== undefined ? text(id, idKey) : '';
  let step = 0;
  const stepValue = json.find('step');
  if (stepValue !== undefined) {
    step = wholeNumber(stepValue, 'step');
    if (step < 0 || step > MAX_SCENARIO_STEP)
      fail(`step: ${step} is outside 0..${MAX_SCENARIO_STEP}`);
  }
  const optionalBool = (key: string, fallback: boolean): boolean => {
    const value = json.find(key);
    return value !== undefined ? boolean(value, key) : fallback;
  };
  switch (tab) {
    case 'sorting': {
      const values = array(member(json, 'values'), 'values').map((item, i) =>
        wholeNumber(item, `values[${i}]`),
      );
      return { algorithm, step, input: buildSort(values, optionalBool('numbers', true)) };
    }
    case 'grid': {
      const width = wholeNumber(member(json, 'width'), 'width');
      const height = wholeNumber(member(json, 'height'), 'height');
      checkGridSize(width, height);
      const diagonal = optionalBool('diagonal', true);
      const heuristic = json.find('heuristic');
      const heuristicText = heuristic !== undefined ? text(heuristic, 'heuristic') : 'default';
      const weight = json.find('weight');
      const w = weight !== undefined ? number(weight, 'weight') : 2;
      const start = cellOf(member(json, 'start'), 'start');
      const goal = cellOf(member(json, 'goal'), 'goal');
      const rows = array(member(json, 'rows'), 'rows');
      if (rows.length !== height) fail(`rows: ${rows.length} rows for a height of ${height}`);
      const cells: number[] = [];
      rows.forEach((item, y) => {
        const path = `rows[${y}]`;
        const row = text(item, path);
        if (row.length !== width) fail(`${path}: ${row.length} cells for a width of ${width}`);
        for (let x = 0; x < row.length; x++) {
          const c = row[x];
          if (c !== '#' && c !== '.' && (c < '1' || c > '9'))
            fail(`${path}: '${c}' at x = ${x} is not a cell ('#' wall, '.' open, 2..9 weight)`);
          cells.push(c === '#' ? Grid.WALL : c === '.' ? 1 : Number(c));
        }
      });
      return {
        algorithm,
        step,
        input: buildGrid(width, height, diagonal, heuristicText, w, start, goal, cells, notes),
      };
    }
    case 'graph': {
      const directed = optionalBool('directed', false);
      const nodes = array(member(json, 'nodes'), 'nodes').map((value, i): RawNode => {
        const path = `nodes[${i}]`;
        const item = object(value, path);
        const name = item.find('name');
        return {
          name: name !== undefined ? text(name, `${path}.name`) : Graph.nodeName(i),
          x: number(member(item, 'x'), `${path}.x`),
          y: number(member(item, 'y'), `${path}.y`),
        };
      });
      const edges = array(member(json, 'edges'), 'edges').map((value, i): RawEdge => {
        const path = `edges[${i}]`;
        const item = object(value, path);
        const weight = item.find('weight');
        return {
          from: text(member(item, 'from'), `${path}.from`),
          to: text(member(item, 'to'), `${path}.to`),
          weight: weight !== undefined ? wholeNumber(weight, `${path}.weight`) : 1,
        };
      });
      const start = json.find('start');
      const goal = json.find('goal');
      return {
        algorithm,
        step,
        input: buildGraph(
          directed,
          nodes,
          edges,
          start !== undefined ? text(start, 'start') : null,
          goal !== undefined ? text(goal, 'goal') : null,
          notes,
        ),
      };
    }
    case 'structures': {
      const operations = array(member(json, 'operations'), 'operations').map((item, i) =>
        parseOperation(text(item, `operations[${i}]`), i),
      );
      return { algorithm, step, input: buildStructures(operations, algorithm) };
    }
  }
}

// ---- Codes ----------------------------------------------------------------------------------------

const BASE64 = 'ABCDEFGHIJKLMNOPQRSTUVWXYZabcdefghijklmnopqrstuvwxyz0123456789-_';
const CODE_VERSION = 1;
/**
 * How the grid's cells are stored: runs of open and wall cells (open first), a bitmap of the walls
 * (bit i of byte i / 8), or one varint per run of equal cells: (length - 1) * 10 + weight
 */
const RUNS = 0;
const BITMAP = 1;
const WEIGHTED = 2;

class Writer {
  readonly bytes: number[] = [];
  byte(value: number): void {
    this.bytes.push(value & 0xff);
  }
  varint(value: number): void {
    while (value >= 0x80) {
      this.byte((value % 0x80) | 0x80);
      value = Math.floor(value / 0x80);
    }
    this.byte(value);
  }
  signedVarint(value: number): void {
    this.varint(value >= 0 ? value * 2 : -value * 2 - 1);
  }
  string(text: string): void {
    this.varint(text.length);
    for (let i = 0; i < text.length; i++) this.byte(text.charCodeAt(i));
  }
  float32(value: number): void {
    const view = new DataView(new ArrayBuffer(4));
    view.setFloat32(0, value, true);
    for (let k = 0; k < 4; k++) this.byte(view.getUint8(k));
  }
}

function notACode(): never {
  fail('This is not a scenario code.');
}

class Reader {
  private at = 0;
  constructor(private readonly bytes: number[]) {}
  byte(): number {
    if (this.at >= this.bytes.length) fail('The code is incomplete.');
    return this.bytes[this.at++];
  }
  /** At most 7 bytes (49 bits), read exactly as the desktop app reads them */
  varint(): number {
    let value = 0;
    for (let shift = 0; shift < 49; shift += 7) {
      const b = this.byte();
      value += (b & 0x7f) * 2 ** shift;
      if (b < 0x80) return value;
    }
    notACode();
  }
  signedVarint(): number {
    const zigzag = this.varint();
    return zigzag % 2 === 0 ? zigzag / 2 : -(zigzag + 1) / 2;
  }
  string(): string {
    const size = this.varint();
    if (size > 64) notACode();
    let text = '';
    for (let i = 0; i < size; i++) text += String.fromCharCode(this.byte());
    return text;
  }
  float32(): number {
    const view = new DataView(new ArrayBuffer(4));
    for (let k = 0; k < 4; k++) view.setUint8(k, this.byte());
    return view.getFloat32(0, true);
  }
  done(): boolean {
    return this.at === this.bytes.length;
  }
}

function fletcher16(bytes: number[], count: number): [number, number] {
  let sum1 = 0;
  let sum2 = 0;
  for (let i = 0; i < count; i++) {
    sum1 = (sum1 + bytes[i]) % 255;
    sum2 = (sum2 + sum1) % 255;
  }
  return [sum1, sum2];
}

function encodeCells(grid: Grid): number[] {
  const n = grid.nodeCount();
  if (grid.uniform()) {
    const runs = new Writer();
    let cell = 0;
    let wall = false;
    while (cell < n) {
      let length = 0;
      while (cell < n && grid.isWall(cell) === wall) {
        length++;
        cell++;
      }
      runs.varint(length);
      wall = !wall;
    }
    const bitmap = new Array<number>(Math.floor((n + 7) / 8)).fill(0);
    for (let c = 0; c < n; c++) {
      if (grid.isWall(c)) bitmap[Math.floor(c / 8)] |= 1 << (c % 8);
    }
    return runs.bytes.length <= bitmap.length ? [RUNS, ...runs.bytes] : [BITMAP, ...bitmap];
  }
  const out = new Writer();
  out.byte(WEIGHTED);
  let cell = 0;
  while (cell < n) {
    const weight = grid.weight(cell);
    let length = 0;
    while (cell < n && grid.weight(cell) === weight) {
      length++;
      cell++;
    }
    out.varint((length - 1) * 10 + weight);
  }
  return out.bytes;
}

function decodeCells(input: Reader, n: number): number[] {
  const cells: number[] = [];
  const coding = input.byte();
  const fill = (length: number, value: number): void => {
    for (let i = 0; i < length; i++) cells.push(value);
  };
  if (coding === RUNS) {
    let wall = false;
    while (cells.length < n) {
      const length = input.varint();
      if (length > n - cells.length) notACode();
      fill(length, wall ? Grid.WALL : 1);
      wall = !wall;
    }
  } else if (coding === BITMAP) {
    let bits = 0;
    for (let c = 0; c < n; c++) {
      if (c % 8 === 0) bits = input.byte();
      cells.push((bits >> (c % 8)) & 1 ? Grid.WALL : 1);
    }
  } else if (coding === WEIGHTED) {
    while (cells.length < n) {
      const token = input.varint();
      const length = Math.floor(token / 10) + 1;
      if (length > n - cells.length) notACode();
      fill(length, token % 10);
    }
  } else {
    notACode();
  }
  return cells;
}

function base64(bytes: number[]): string {
  let text = '';
  for (let i = 0; i < bytes.length; i += 3) {
    const count = Math.min(3, bytes.length - i);
    let chunk = bytes[i] << 16;
    if (count > 1) chunk |= bytes[i + 1] << 8;
    if (count > 2) chunk |= bytes[i + 2];
    for (let k = 0; k <= count; k++) text += BASE64[(chunk >> (18 - 6 * k)) & 0x3f];
  }
  return text;
}

function unbase64(text: string): number[] {
  if (text.length % 4 === 1) fail('The code is incomplete.');
  const bytes: number[] = [];
  let bits = 0;
  let count = 0;
  for (const c of text) {
    const value = BASE64.indexOf(c);
    if (value < 0) fail("A code has only the letters A-Z and a-z, the digits 0-9, '-' and '_'.");
    bits = ((bits << 6) | value) & 0xffffff;
    count += 6;
    if (count >= 8) {
      count -= 8;
      bytes.push((bits >> count) & 0xff);
    }
  }
  return bytes;
}

function fromCode(bytes: number[], notes: string[]): Scenario {
  if (bytes.length < 4) fail('The code is incomplete.');
  const [sum1, sum2] = fletcher16(bytes, bytes.length - 2);
  if (bytes[bytes.length - 2] !== sum1 || bytes[bytes.length - 1] !== sum2)
    fail('The code is damaged or incomplete (its checksum does not match).');
  const input = new Reader(bytes.slice(0, -2));
  const version = input.byte();
  if (version > CODE_VERSION)
    fail(`This code is from a newer version of the app (code version ${version}).`);
  if (version !== CODE_VERSION) notACode();
  const tabIndex = input.byte();
  if (tabIndex >= SCENARIO_TABS.length) notACode();
  const step = input.varint();
  if (step > MAX_SCENARIO_STEP) fail(`step: ${step} is outside 0..${MAX_SCENARIO_STEP}`);
  const algorithm = input.string();
  let scenario: Scenario;
  switch (SCENARIO_TABS[tabIndex]) {
    case 'sorting': {
      const showNumbers = (input.byte() & 1) !== 0;
      const count = input.varint();
      if (count > MAX_SCENARIO_VALUES) {
        fail(
          `values: ${count} numbers; a scenario has ${MIN_SCENARIO_VALUES} to ${MAX_SCENARIO_VALUES}`,
        );
      }
      const values: number[] = [];
      for (let i = 0; i < count; i++) values.push(input.varint());
      scenario = { algorithm, step, input: buildSort(values, showNumbers) };
      break;
    }
    case 'grid': {
      const width = input.varint();
      const height = input.varint();
      checkGridSize(width, height);
      const diagonal = (input.byte() & 1) !== 0;
      const start = input.varint();
      const goal = input.varint();
      const heuristic = input.string();
      const tenths = input.byte();
      const cells = decodeCells(input, width * height);
      const cellAt = (cell: number): Cell => ({ x: cell % width, y: Math.floor(cell / width) });
      scenario = {
        algorithm,
        step,
        input: buildGrid(
          width,
          height,
          diagonal,
          heuristic,
          tenths / 10,
          cellAt(start),
          cellAt(goal),
          cells,
          notes,
        ),
      };
      break;
    }
    case 'graph': {
      const directed = (input.byte() & 1) !== 0;
      const n = input.varint();
      if (n > Graph.MAX_NODES) fail(`nodes: ${n} nodes; at most ${Graph.MAX_NODES}`);
      const nodes: RawNode[] = [];
      for (let i = 0; i < n; i++) {
        const x = input.float32();
        const y = input.float32();
        nodes.push({ name: Graph.nodeName(i), x, y });
      }
      const nameOf = (node: number): string =>
        node <= Graph.MAX_NODES ? Graph.nodeName(node) : '?';
      const start = nameOf(input.varint());
      const goal = nameOf(input.varint());
      const m = input.varint();
      if (m > Graph.MAX_NODES * Graph.MAX_NODES) notACode();
      const edges: RawEdge[] = [];
      for (let i = 0; i < m; i++) {
        const from = nameOf(input.varint());
        const to = nameOf(input.varint());
        edges.push({ from, to, weight: input.signedVarint() });
      }
      scenario = {
        algorithm,
        step,
        input:
          n > 0
            ? buildGraph(directed, nodes, edges, start, goal, notes)
            : buildGraph(directed, nodes, edges, null, null, notes),
      };
      break;
    }
    case 'structures': {
      const count = input.varint();
      if (count > MAX_OPERATIONS + 1)
        fail(`operations: ${count} operations; at most ${MAX_OPERATIONS}`);
      const operations: Operation[] = [];
      for (let i = 0; i < count; i++) {
        const kind = input.byte();
        if (kind > StructOpKind.Create) notACode();
        const op: Operation = { kind: kind as StructOpKind, a: 0, b: -1, keys: [] };
        const value = (): number => Math.min(input.varint(), 1_000_000);
        if (op.kind === StructOpKind.Build) {
          const keys = input.varint();
          if (keys > MAX_OPERATIONS) notACode();
          for (let k = 0; k < keys; k++) op.keys.push(value());
        } else if (op.kind !== StructOpKind.ExtractMin) {
          op.a = value();
          if (op.kind === StructOpKind.Union) op.b = value();
        }
        operations.push(op);
      }
      scenario = { algorithm, step, input: buildStructures(operations, algorithm) };
      break;
    }
  }
  if (!input.done()) notACode();
  return scenario;
}

function guarded(read: (notes: string[]) => Scenario): ScenarioRead {
  const notes: string[] = [];
  try {
    return { scenario: read(notes), error: '', notes };
  } catch (e) {
    if (e instanceof ScenarioError) return { scenario: null, error: e.message, notes: [] };
    throw e;
  }
}

/** Pretty JSON (see writeJson), ending with a newline */
export function scenarioJson(scenario: Scenario): string {
  return writeJson(toJson(scenario), 'pretty') + '\n';
}

export function scenarioFromJson(textValue: string): ScenarioRead {
  const parsed = parseJson(textValue);
  if (parsed.error)
    return { scenario: null, error: `Not valid JSON: ${jsonErrorText(parsed.error)}`, notes: [] };
  return guarded((notes) => fromJson(parsed.value, notes));
}

export function scenarioCode(scenario: Scenario): string {
  const out = new Writer();
  const input = scenario.input;
  out.byte(CODE_VERSION);
  out.byte(SCENARIO_TABS.indexOf(input.tab));
  out.varint(scenario.step);
  out.string(scenario.algorithm);
  switch (input.tab) {
    case 'sorting':
      out.byte(input.showNumbers ? 1 : 0);
      out.varint(input.values.length);
      for (const value of input.values) out.varint(value);
      break;
    case 'grid': {
      const grid = input.grid;
      out.varint(grid.width);
      out.varint(grid.height);
      out.byte(grid.diagonal ? 1 : 0);
      out.varint(grid.start);
      out.varint(grid.goal);
      out.string(heuristicId(input.heuristic));
      out.byte(input.weightTenths);
      out.bytes.push(...encodeCells(grid));
      break;
    }
    case 'graph': {
      const graph = input.graph;
      out.byte(graph.directed() ? 1 : 0);
      out.varint(graph.nodeCount());
      for (const node of graph.nodes()) {
        out.float32(node.x);
        out.float32(node.y);
      }
      out.varint(graph.start());
      out.varint(graph.goal());
      out.varint(graph.edgeCount());
      for (const edge of graph.edges()) {
        out.varint(edge.from);
        out.varint(edge.to);
        out.signedVarint(edge.weight);
      }
      break;
    }
    case 'structures':
      out.varint(input.operations.length);
      for (const op of input.operations) {
        out.byte(op.kind);
        if (op.kind === StructOpKind.Build) {
          out.varint(op.keys.length);
          for (const key of op.keys) out.varint(key);
        } else if (op.kind !== StructOpKind.ExtractMin) {
          out.varint(op.a);
          if (op.kind === StructOpKind.Union) out.varint(op.b);
        }
      }
      break;
  }
  const [sum1, sum2] = fletcher16(out.bytes, out.bytes.length);
  out.byte(sum1);
  out.byte(sum2);
  return base64(out.bytes);
}

/** Also takes a whole link: the code after "scenario=" is used */
export function scenarioFromCode(code: string): ScenarioRead {
  let textValue = code.replace(/^[ \t\r\n]+|[ \t\r\n]+$/g, '');
  const at = textValue.indexOf('scenario=');
  if (at >= 0) {
    textValue = textValue.slice(at + 9);
    const end = textValue.search(/[&#]/);
    if (end >= 0) textValue = textValue.slice(0, end);
  }
  if (textValue === '') return { scenario: null, error: 'The code is empty.', notes: [] };
  return guarded((notes) => fromCode(unbase64(textValue), notes));
}

/** JSON text when it starts with '{' or '[' (after spaces), else a code or a link with a code */
export function readScenario(textValue: string): ScenarioRead {
  const trimmed = textValue.replace(/^[ \t\r\n]+|[ \t\r\n]+$/g, '');
  const json = trimmed.startsWith('{') || trimmed.startsWith('[');
  return json ? scenarioFromJson(trimmed) : scenarioFromCode(trimmed);
}
