// Scenarios and the JSON reader/writer under them, as tests/scenario_test.cpp: the same codes, JSON
// texts and messages are expected here, so both apps write and read scenarios alike.
import { describe, expect, it } from 'vitest';
import { Event } from './event';
import {
  ALL_PRESETS,
  Graph,
  GraphPreset,
  LARGE_RANDOM_NODES,
  makeGraph,
  presetName,
} from './graph';
import { GRAPH_ALGORITHMS, findGraphAlgorithm } from './graph-algorithms';
import { GraphTracer } from './graph-state';
import { ALL_MAZES, Grid, MazeKind, generateMaze } from './grid';
import { GridGraph } from './grid-graph';
import { mazeName } from './mazes';
import {
  ALL_HEURISTICS,
  GRID_ALGORITHMS,
  PATH_ALGORITHMS,
  findGridAlgorithm,
  findPath,
} from './paths';
import { Distribution, Rng, makeData } from './random';
import {
  Json,
  JsonObject,
  MAX_SCENARIO_HEIGHT,
  MAX_SCENARIO_VALUE,
  MAX_SCENARIO_WIDTH,
  MIN_SCENARIO_GRID,
  MIN_SCENARIO_VALUES,
  Scenario,
  formatJsonNumber,
  jsonErrorText,
  parseJson,
  readScenario,
  scenarioCode,
  scenarioEquals,
  scenarioFromCode,
  scenarioFromJson,
  scenarioJson,
  writeJson,
} from './scenario';
import { Heuristic } from './search-space';
import { SortTracer } from './sort-state';
import { SORT_ALGORITHMS, findSort } from './sorts';
import { StructOpKind, StructureTracer } from './structure-state';
import {
  DATA_STRUCTURES,
  MAX_SIZE,
  MIN_SIZE,
  Operation,
  StructureKind,
  findDataStructure,
  parseOperations,
  randomOperations,
} from './structures';

const f32 = Math.fround;

// ---- JSON -------------------------------------------------------------------------------------------

describe('JSON numbers', () => {
  const cases: [number, string][] = [
    [0, '0'],
    [-0, '0'],
    [1, '1'],
    [-15, '-15'],
    [120, '120'],
    [999_999, '999999'],
    [9_007_199_254_740_991, '9007199254740991'],
    [1e20, '100000000000000000000'],
    [1e21, '1e+21'],
    [123456789012345680000, '123456789012345680000'],
    [0.5, '0.5'],
    [2.5, '2.5'],
    [0.1, '0.1'],
    [f32(0.1), '0.1'],
    [1 / 3, '0.3333333333333333'],
    [f32(1 / 3), '0.33333334'],
    [f32(0.7), '0.7'],
    [f32(0.123456789), '0.12345679'],
    [1e-7, '1e-7'],
    [1.5e-7, '1.5e-7'],
    [0.000001, '0.000001'],
    [-0.25, '-0.25'],
    [0.0001220703125, '0.00012207031'], // 2^-13: ten exact digits
    [0.001953125, '0.001953125'], // 2^-9: all seven digits are needed
    [1e300, '1e+300'],
    [5e-324, '5e-324'],
    [1.7976931348623157e308, '1.7976931348623157e+308'],
  ];
  it.each(cases)('writes %s as %s', (value, expected) => {
    const text = formatJsonNumber(value);
    expect(text).toBe(expected);
    const back = parseJson(text).value as number;
    expect(back === value || f32(back) === f32(value)).toBe(true);
  });
});

function sampleValue(): JsonObject {
  return new JsonObject([
    ['name', 'Grid "A"\\\n\t\x01 é'],
    ['list', [1, 2.5, -3, true, false, null]],
    ['words', ['a', 'b']],
    [
      'point',
      new JsonObject([
        ['x', 0.25],
        ['y', -0.125],
      ]),
    ],
    ['nested', [[1, 2], new JsonObject(), []]],
    ['empty', ''],
  ]);
}

const SAMPLE_PRETTY = `{
  "name": "Grid \\"A\\"\\\\\\n\\t\\u0001 é",
  "list": [1, 2.5, -3, true, false, null],
  "words": [
    "a",
    "b"
  ],
  "point": {"x": 0.25, "y": -0.125},
  "nested": [
    [1, 2],
    {},
    []
  ],
  "empty": ""
}`;

const SAMPLE_COMPACT =
  '{"name":"Grid \\"A\\"\\\\\\n\\t\\u0001 é","list":[1,2.5,-3,true,false,null],"words":["a","b"],' +
  '"point":{"x":0.25,"y":-0.125},"nested":[[1,2],{},[]],"empty":""}';

/** Plain values for comparing (JsonObject keeps its members in order, as arrays here) */
function plain(value: Json): unknown {
  if (value instanceof JsonObject) return value.members.map(([k, v]) => [k, plain(v)]);
  if (Array.isArray(value)) return value.map(plain);
  return value;
}

describe('JSON', () => {
  it('writes pretty and compact text and reads it back', () => {
    const value = sampleValue();
    const pretty = writeJson(value, 'pretty');
    const compact = writeJson(value, 'compact');
    expect(pretty).toBe(SAMPLE_PRETTY);
    expect(compact).toBe(SAMPLE_COMPACT);
    for (const text of [pretty, compact]) {
      const back = parseJson(text);
      expect(back.error).toBeNull();
      expect(plain(back.value!)).toEqual(plain(value));
      expect(writeJson(back.value!, 'pretty')).toBe(pretty);
    }
  });

  it('reads escapes, whitespace and numbers', () => {
    expect(parseJson('"\\u0041\\u00e9\\ud83d\\ude00\\/\\b\\f\\r"').value).toBe('Aé😀/\b\f\r');
    const spaced = parseJson(' \n\t{ "a" : [ 1 , 2 ] } \r\n').value as JsonObject;
    expect((spaced.find('a') as Json[]).length).toBe(2);
    expect(parseJson('-0.5e2').value).toBe(-50);
    expect(parseJson('[]').value).toEqual([]);
    expect((parseJson('{}').value as JsonObject).members).toEqual([]);
  });

  // Each text and the error both apps report for it
  const errors: [string, string][] = [
    ['', 'line 1, column 1: unexpected end of the text'],
    ['{', 'line 1, column 2: unexpected end of the text'],
    ['[1,]', "line 1, column 4: unexpected character ']'"],
    ['[1 2]', "line 1, column 4: expected ',' or ']' in an array"],
    ['{"a" 1}', "line 1, column 6: expected ':' after a key"],
    ['{"a":1 "b":2}', "line 1, column 8: expected ',' or '}' in an object"],
    ['{"a":1,"a":2}', 'line 1, column 8: duplicate key "a"'],
    ['{1:2}', 'line 1, column 2: expected a string key'],
    ['01', 'line 1, column 1: invalid number'],
    ['-', 'line 1, column 1: invalid number'],
    ['1.', 'line 1, column 1: invalid number'],
    ['1e999', 'line 1, column 1: number out of range'],
    ['"abc', 'line 1, column 1: unterminated string'],
    ['"a\\qb"', "line 1, column 3: invalid escape '\\q'"],
    ['"\\u12"', 'line 1, column 2: invalid \\u escape'],
    ['"\\ud800"', 'line 1, column 2: lone surrogate in a \\u escape'],
    ['"a\tb"', 'line 1, column 3: control character in a string'],
    ['[1]x', 'line 1, column 4: text after the end of the value'],
    ['tru', "line 1, column 1: unexpected character 't'"],
    ['\n\n  @', "line 3, column 3: unexpected character '@'"],
    ['{"a":[1,\n  {"b":}]}', "line 2, column 8: unexpected character '}'"],
  ];
  it.each(errors)('reports the error in %j', (text, expected) => {
    const parsed = parseJson(text);
    expect(parsed.error ? jsonErrorText(parsed.error) : 'no error').toBe(expected);
  });

  it('limits the nesting', () => {
    const parsed = parseJson('['.repeat(101));
    expect(parsed.error && jsonErrorText(parsed.error)).toBe(
      'line 1, column 101: nested too deeply',
    );
    expect(parseJson('['.repeat(100) + ']'.repeat(100)).error).toBeNull();
  });
});

// ---- Scenarios --------------------------------------------------------------------------------------

function sortScenario(
  values: number[],
  algorithm: string,
  showNumbers: boolean,
  step: number,
): Scenario {
  return { algorithm, step, input: { tab: 'sorting', values, showNumbers } };
}

function gridScenario(
  grid: Grid,
  algorithm: string,
  heuristic: Heuristic,
  weightTenths: number,
  step: number,
): Scenario {
  return { algorithm, step, input: { tab: 'grid', grid, heuristic, weightTenths } };
}

function graphScenario(graph: Graph, algorithm: string, step: number): Scenario {
  return { algorithm, step, input: { tab: 'graph', graph } };
}

function structuresScenario(operations: Operation[], structure: string, step: number): Scenario {
  return { algorithm: structure, step, input: { tab: 'structures', operations } };
}

function op(kind: StructOpKind, a = 0, b = -1, keys: number[] = []): Operation {
  return { kind, a, b, keys };
}

/** The fixed scenarios whose codes both test files know */
function fixtures(): [string, Scenario][] {
  const maze = new Grid(15, 11);
  maze.diagonal = false;
  generateMaze(maze, MazeKind.RecursiveBacktracker, 5);
  const walls = new Grid(20, 12);
  generateMaze(walls, MazeKind.RandomWalls, 4);
  const weights = new Grid(12, 8);
  generateMaze(weights, MazeKind.RandomWeights, 2);
  return [
    ['sorting', sortScenario(makeData(12, Distribution.Random, 5), 'quick', false, 7)],
    ['grid maze', gridScenario(maze, 'astar', Heuristic.Manhattan, 25, 3)],
    ['grid walls', gridScenario(walls, 'bfs', Heuristic.Default, 20, 0)],
    ['grid weights', gridScenario(weights, 'dijkstra', Heuristic.Octile, 50, 0)],
    ['graph', graphScenario(makeGraph(GraphPreset.Random, 6, false, 2), 'dijkstra', 4)],
    [
      'graph negative',
      graphScenario(makeGraph(GraphPreset.NegativeEdges, 5, true, 3), 'bellman_ford', 0),
    ],
    ['heap', structuresScenario(randomOperations(StructureKind.Heap, 5, 3), 'binary_heap', 2)],
    [
      'union-find',
      structuresScenario(randomOperations(StructureKind.UnionFind, 6, 3), 'union_find', 0),
    ],
  ];
}

/** What tests/scenario_test.cpp --print wrote */
const EXPECTED_CODES: Record<string, string> = {
  sorting: 'AQAHBXF1aWNrAAwIAgkLBwoBBgwEBQOG-g',
  'grid maze': 'AQEDBWFzdGFyDwsAEJQBCW1hbmhhdHRhbhkB__-g4Fc1itp9LYLWfYuKXfWA4P8fqEU',
  'grid walls': 'AQEAA2JmcxQMAX2GAQdkZWZhdWx0FAEAAaqQghwgjIYOKBEoS0TIFrBbgskUwAPIGQiEJEBaSQ',
  'grid weights':
    'AQEACGRpamtzdHJhDAgBMzgGb2N0aWxlMgIEDwYHBgUDIgYHBhwGLDoHBSI6BgUiHAYHCAcGBRgGBwYHHAcGBA0EBQYHHAcGBA0CBAYHHAcGBAIBazg',
  graph:
    'AQIECGRpamtzdHJhAAas3QY_E2MBP-_-QD_IsU0_U1ylPsoTSD6-2WY_gq0yPj7Q2j5UOVU_opdRPVbRrz4FAwgABBIAAhIBBBABABICBRADABoDAhwFABpHaA',
  'graph negative':
    'AQIADGJlbGxtYW5fZm9yZAEFcMmxPcjU3T590IM-2gDsPfz7HD9E-k0-qrwdPg8uVT8gey0_MNdCPwAEBgEAAQADKAIBFgIEFAQCJAMEDuWq',
  heap: 'AQMCC2JpbmFyeV9oZWFwBgQDUkwoADMAAQMDA6i7',
  'union-find': 'AQMACnVuaW9uX2ZpbmQIBgYFAwMFAwUFAAEFAAQCAgIAAgB-kw',
};

/** A small scenario of each tab and its file text */
function smallFiles(): [Scenario, string][] {
  const grid = new Grid(5, 5);
  grid.diagonal = false;
  grid.setStartAndGoal(grid.index(0, 2), grid.index(4, 2));
  for (let y = 0; y < 4; y++) grid.setWeight(grid.index(2, y), Grid.WALL);
  grid.setWeight(grid.index(1, 1), 3);
  grid.setWeight(grid.index(3, 4), 9);
  const graph = new Graph();
  graph.setDirected(true);
  graph.addNode(f32(0.1), f32(0.5));
  graph.addNode(f32(0.5), f32(0.25));
  graph.addNode(f32(0.9), f32(f32(1) / f32(3)));
  graph.addEdge(0, 1, 4);
  graph.addEdge(1, 2, -2);
  graph.addEdge(0, 2, 7);
  graph.setStart(0);
  graph.setGoal(2);
  return [
    [
      sortScenario([5, 3, 8, 1], 'bubble', true, 0),
      `{
  "format": "algoviz-scenario",
  "version": 1,
  "tab": "sorting",
  "algorithm": "bubble",
  "values": [5, 3, 8, 1],
  "numbers": true
}
`,
    ],
    [
      gridScenario(grid, 'weighted_astar', Heuristic.Default, 35, 12),
      `{
  "format": "algoviz-scenario",
  "version": 1,
  "tab": "grid",
  "algorithm": "weighted_astar",
  "width": 5,
  "height": 5,
  "diagonal": false,
  "heuristic": "default",
  "weight": 3.5,
  "start": [0, 2],
  "goal": [4, 2],
  "rows": [
    "..#..",
    ".3#..",
    "..#..",
    "..#..",
    "...9."
  ],
  "step": 12
}
`,
    ],
    [
      graphScenario(graph, 'bellman_ford', 0),
      `{
  "format": "algoviz-scenario",
  "version": 1,
  "tab": "graph",
  "algorithm": "bellman_ford",
  "directed": true,
  "start": "A",
  "goal": "C",
  "nodes": [
    {"name": "A", "x": 0.1, "y": 0.5},
    {"name": "B", "x": 0.5, "y": 0.25},
    {"name": "C", "x": 0.9, "y": 0.33333334}
  ],
  "edges": [
    {"from": "A", "to": "B", "weight": 4},
    {"from": "B", "to": "C", "weight": -2},
    {"from": "A", "to": "C", "weight": 7}
  ]
}
`,
    ],
    [
      structuresScenario(
        [op(StructOpKind.Create, 4), op(StructOpKind.Union, 0, 1), op(StructOpKind.Find, 1)],
        'union_find',
        3,
      ),
      `{
  "format": "algoviz-scenario",
  "version": 1,
  "tab": "structures",
  "structure": "union_find",
  "operations": [
    "make 4 sets",
    "union 0 1",
    "find 1"
  ],
  "step": 3
}
`,
    ],
  ];
}

function same(read: { scenario: Scenario | null }, scenario: Scenario): boolean {
  return read.scenario !== null && scenarioEquals(read.scenario, scenario);
}

function checkRoundTrip(scenario: Scenario, name: string): void {
  const json = scenarioJson(scenario);
  const fromJson = scenarioFromJson(json);
  expect(fromJson.error, name).toBe('');
  expect(same(fromJson, scenario), `${name}: JSON round trip`).toBe(true);
  expect(fromJson.notes, name).toEqual([]);
  expect(scenarioJson(fromJson.scenario!), name).toBe(json);
  const code = scenarioCode(scenario);
  expect(same(scenarioFromCode(code), scenario), `${name}: code round trip`).toBe(true);
  expect(same(readScenario(json), scenario) && same(readScenario(code), scenario), name).toBe(true);
}

// ---- The same events from the loaded input ----------------------------------------------------------

/** FNV-1a over the event fields (compared only between the runs of one test) */
function summary(run: Iterator<Event>): string {
  let hash = 2166136261;
  let count = 0;
  for (let next = run.next(); !next.done; next = run.next()) {
    const e = next.value;
    for (const x of [e.type, e.flags, e.begins ? 1 : 0, e.line, e.a, e.b, e.c, e.value, e.old]) {
      hash = Math.imul(hash ^ (Number.isFinite(x) ? x | 0 : 7), 16777619) >>> 0;
    }
    if (++count >= 20_000) break;
  }
  return `${count} ${hash.toString(16)}`;
}

function runEvents(scenario: Scenario): string {
  const input = scenario.input;
  switch (input.tab) {
    case 'sorting':
      return summary(findSort(scenario.algorithm)!.run(new SortTracer(input.values)));
    case 'grid': {
      const grid = input.grid;
      const algorithm = findGridAlgorithm(scenario.algorithm)!;
      const cells = new GridGraph(grid);
      const tracer = new GraphTracer(grid.nodeCount(), algorithm.cellGraph ? cells.edgeCount() : 0);
      const problem = {
        space: grid,
        grid,
        start: grid.start,
        goal: grid.goal,
        heuristic: input.heuristic,
        weightTenths: input.weightTenths,
      };
      return summary(algorithm.run(tracer, problem));
    }
    case 'graph': {
      const graph = input.graph;
      const path = findPath(scenario.algorithm);
      if (path) {
        const tracer = new GraphTracer(graph.nodeCount(), graph.edgeCount(), false);
        return summary(
          path.run(tracer, { space: graph, start: graph.start(), goal: graph.goal() }),
        );
      }
      const algorithm = findGraphAlgorithm(scenario.algorithm)!;
      const tracer = new GraphTracer(graph.nodeCount(), graph.edgeCount(), !!algorithm.usesMatrix);
      return summary(algorithm.run(tracer, graph));
    }
    case 'structures':
      return summary(
        findDataStructure(scenario.algorithm)!.run(new StructureTracer(), [...input.operations]),
      );
  }
}

function checkSameEvents(scenario: Scenario, name: string): void {
  const original = runEvents(scenario);
  for (const read of [
    scenarioFromJson(scenarioJson(scenario)),
    scenarioFromCode(scenarioCode(scenario)),
  ]) {
    expect(read.scenario && runEvents(read.scenario), name).toBe(original);
  }
}

describe('scenarios', () => {
  it('write the files both apps write', () => {
    for (const [scenario, expected] of smallFiles()) {
      expect(scenarioJson(scenario)).toBe(expected);
      expect(same(scenarioFromJson(expected), scenario)).toBe(true);
    }
  });

  it('round-trip random arrays with the same events', () => {
    const rng = new Rng(11);
    for (let round = 0; round < 40; round++) {
      const size = rng.uniform(MIN_SCENARIO_VALUES, round < 30 ? 60 : 3000);
      const values: number[] = [];
      for (let i = 0; i < size; i++) values.push(rng.uniform(0, MAX_SCENARIO_VALUE));
      const algorithm = SORT_ALGORITHMS[round % SORT_ALGORITHMS.length];
      const scenario = sortScenario(values, algorithm.id, round % 2 === 0, rng.uniform(0, 500));
      checkRoundTrip(scenario, `sorting round ${round}`);
      if (size <= (algorithm.maxSize ?? 300)) checkSameEvents(scenario, `sorting ${algorithm.id}`);
    }
  });

  it('round-trip grids of every maze with the same events', () => {
    const rng = new Rng(12);
    let index = 0;
    for (const kind of ALL_MAZES) {
      for (const diagonal of [true, false]) {
        const grid = new Grid(
          rng.uniform(MIN_SCENARIO_GRID, 60),
          rng.uniform(MIN_SCENARIO_GRID, 40),
        );
        grid.diagonal = diagonal;
        generateMaze(grid, kind, rng.uniform(1, 999));
        const algorithm = GRID_ALGORITHMS[index++ % GRID_ALGORITHMS.length];
        const heuristic = ALL_HEURISTICS[index % ALL_HEURISTICS.length];
        const scenario = gridScenario(grid, algorithm.id, heuristic, 10 + 5 * (index % 9), index);
        const name = `grid ${mazeName(kind)} ${diagonal ? 'diagonal' : 'straight'}`;
        checkRoundTrip(scenario, name);
        checkSameEvents(scenario, `${name} ${algorithm.id}`);
      }
    }
    const biggest = new Grid(MAX_SCENARIO_WIDTH, MAX_SCENARIO_HEIGHT);
    generateMaze(biggest, MazeKind.RandomWeights, 9);
    checkRoundTrip(gridScenario(biggest, 'astar', Heuristic.Default, 20, 0), 'the biggest grid');
  });

  it('round-trip every graph preset with the same events', () => {
    const rng = new Rng(13);
    const ids = [
      ...PATH_ALGORITHMS.filter((a) => !a.gridOnly).map((a) => a.id),
      ...GRAPH_ALGORITHMS.map((a) => a.id),
    ];
    ALL_PRESETS.forEach((preset, p) => {
      for (const directed of [false, true]) {
        const nodes = preset === GraphPreset.LargeRandom ? LARGE_RANDOM_NODES : rng.uniform(2, 30);
        const graph = makeGraph(preset, nodes, directed, rng.uniform(1, 999));
        const name = `graph ${presetName(preset)} ${directed ? 'directed' : 'undirected'}`;
        for (let k = 0; k < 3; k++) {
          const id = ids[(p * 6 + (directed ? 3 : 0) + k) % ids.length];
          const scenario = graphScenario(graph, id, p + k);
          checkRoundTrip(scenario, name);
          checkSameEvents(scenario, `${name} ${id}`);
        }
      }
    });
    checkRoundTrip(graphScenario(new Graph(), 'dijkstra', 0), 'an empty graph');
  });

  it('round-trip operation lists with the same events', () => {
    for (const structure of DATA_STRUCTURES) {
      for (const size of [MIN_SIZE, 9, MAX_SIZE]) {
        const scenario = structuresScenario(
          randomOperations(structure.kind, size, size),
          structure.id,
          size,
        );
        checkRoundTrip(scenario, `${structure.id} size ${size}`);
        checkSameEvents(scenario, `${structure.id} size ${size}`);
      }
      const typed = parseOperations('insert 5 3 8, delete 3, find 8', structure.kind);
      if (!typed.error)
        checkRoundTrip(structuresScenario(typed.operations, structure.id, 0), structure.id);
    }
    // An unknown algorithm is kept as it is (the tab falls back and says so)
    checkRoundTrip(sortScenario([4, 2], 'no_such_sort', true, 0), 'unknown algorithm');
    checkRoundTrip(sortScenario([4, 2], '', true, 0), 'no algorithm');
  });

  it('make the same codes as the desktop app', () => {
    for (const [name, scenario] of fixtures()) {
      const code = scenarioCode(scenario);
      expect(code, name).toBe(EXPECTED_CODES[name]);
      expect(same(scenarioFromCode(code), scenario), name).toBe(true);
      // A link works too, and a damaged code is noticed
      const link = `https://example.org/#/grid?view=animation&scenario=${code}&step=3`;
      expect(same(scenarioFromCode(link), scenario), name).toBe(true);
      const middle = Math.floor(code.length / 2);
      const damaged =
        code.slice(0, middle) + (code[middle] === 'A' ? 'B' : 'A') + code.slice(middle + 1);
      expect(scenarioFromCode(damaged).scenario, name).toBeNull();
    }
    // A typical maze and graph fit in a link
    const maze = new Grid(41, 37);
    generateMaze(maze, MazeKind.RecursiveBacktracker, 3);
    expect(scenarioCode(gridScenario(maze, 'astar', Heuristic.Default, 20, 0)).length).toBeLessThan(
      400,
    );
    const graph = makeGraph(GraphPreset.Random, 10, false, 4);
    expect(scenarioCode(graphScenario(graph, 'dijkstra', 0)).length).toBeLessThan(300);
  });
});

// ---- Errors and notes -------------------------------------------------------------------------------

const head = (tab: string): string =>
  `{"format": "algoviz-scenario", "version": 1, "tab": "${tab}", `;

describe('scenario errors', () => {
  const grid = head('grid') + '"width": 5, "height": 5, "start": [0, 0], "goal": [4, 4], ';
  const rows = '"rows": [".....", ".....", ".....", ".....", "....."]';
  const grid5 = head('grid') + '"width": 5, "height": 5, ';
  const graph =
    head('graph') + '"nodes": [{"name": "A", "x": 0, "y": 0}, {"name": "B", "x": 1, "y": 1}], ';
  const structures = head('structures');
  const cases: [string, string][] = [
    ['[1, 2]', 'A scenario is a JSON object: { ... }'],
    ['{"format": "x"}', 'This is not an algoviz scenario: "format" must be "algoviz-scenario"'],
    [
      '{"format": "algoviz-scenario", "version": 2, "tab": "grid"}',
      'This scenario has format version 2; this app reads version 1. A newer version of the app can load it.',
    ],
    ['{"format": "algoviz-scenario", "tab": "grid"}', 'version is missing'],
    [
      '{"format": "algoviz-scenario", "version": 1, "tab": "maze"}',
      'Unknown tab "maze": use sorting, grid, graph or structures',
    ],
    [head('sorting') + '"values": [1]}', 'values: 1 numbers; a scenario has 2 to 10000'],
    [head('sorting') + '"values": [1, 1000]}', 'values[1]: 1000 is outside 0..999'],
    [head('sorting') + '"values": [1, 2.5]}', 'values[1] must be a whole number'],
    [head('sorting') + '"values": [1, 2], "numbers": 1}', 'numbers must be true or false'],
    [head('sorting') + '"values": "1 2"}', 'values must be a list'],
    [head('sorting') + '"algorithm": 5, "values": [1, 2]}', 'algorithm must be text'],
    [head('sorting') + '"values": [1, 2], "step": -1}', 'step: -1 is outside 0..999999999'],
    [head('grid') + '"width": 3, "height": 5}', 'width: 3 is outside 5..200'],
    [head('grid') + '"width": 5, "height": 151}', 'height: 151 is outside 5..150'],
    [grid + '"rows": [".....", "....."]}', 'rows: 2 rows for a height of 5'],
    [
      grid + '"rows": [".....", "....", ".....", ".....", "....."]}',
      'rows[1]: 4 cells for a width of 5',
    ],
    [
      grid + '"rows": [".....", "..x..", ".....", ".....", "....."]}',
      "rows[1]: 'x' at x = 2 is not a cell ('#' wall, '.' open, 2..9 weight)",
    ],
    [grid5 + '"start": [0, 0], "goal": [0, 0], ' + rows + '}', 'start and goal are the same cell'],
    [
      grid5 + '"start": [5, 0], "goal": [0, 0], ' + rows + '}',
      'start: (5, 0) is outside the 5 x 5 grid',
    ],
    [grid5 + '"start": [1], "goal": [0, 0], ' + rows + '}', 'start must be [x, y]'],
    [graph + '"edges": [{"from": "A", "to": "C"}]}', 'edges[0]: no node named "C"'],
    [graph + '"edges": [{"from": "A", "to": "A"}]}', 'edges[0]: an edge from A to itself'],
    [
      graph + '"edges": [{"from": "A", "to": "B"}, {"from": "B", "to": "A"}]}',
      'edges[1]: a second edge between B and A',
    ],
    [
      graph + '"edges": [{"from": "A", "to": "B", "weight": 1000000}]}',
      'edges[0]: the weight 1000000 is outside -999999..999999',
    ],
    [graph + '"edges": [], "start": "Q"}', 'start: no node named "Q"'],
    [
      head('graph') +
        '"nodes": [{"name": "A", "x": 0, "y": 0}, {"name": "A", "x": 1, "y": 1}], "edges": []}',
      'nodes[1]: the name "A" is used twice',
    ],
    [head('graph') + '"nodes": [{"x": 0}], "edges": []}', 'y is missing'],
    [head('graph') + '"nodes": [3], "edges": []}', 'nodes[0] must be an object'],
    [structures + '"operations": []}', 'operations: the list is empty'],
    [
      structures + '"operations": ["insert five"]}',
      'operations[0]: "insert five" is not an operation (insert N, delete N, find N, extract, build N ..., union A B, make N sets)',
    ],
    [structures + '"operations": ["insert 1000"]}', 'operations[0]: 1000 is outside 0..999'],
    [
      structures + '"structure": "binary_heap", "operations": ["insert 5", "delete 5"]}',
      'operations[1]: "delete 5" does not work here: use insert, extract or build.',
    ],
    [
      structures + '"structure": "union_find", "operations": ["make 3 sets", "union 1 4"]}',
      'operations[1]: "union 1 4": only 3 sets are made',
    ],
    [
      structures + '"structure": "union_find", "operations": ["union 1 40"]}',
      'operations[0]: "union 1 40": elements are 0..31',
    ],
    [
      structures + '"structure": "union_find", "operations": ["union 1 2", "make 3 sets"]}',
      'operations[1]: "make 3 sets" can only come first',
    ],
    ['{"format": "algoviz-scenario",}', 'Not valid JSON: line 1, column 31: expected a string key'],
    ['', 'The code is empty.'],
    ['AQ', 'The code is incomplete.'],
    ['ab$d', "A code has only the letters A-Z and a-z, the digits 0-9, '-' and '_'."],
    ['AAAAAAAB', 'The code is damaged or incomplete (its checksum does not match).'],
    ['AgAAAAII', 'This code is from a newer version of the app (code version 2).'],
  ];
  it.each(cases)('%s', (text, expected) => {
    const read = readScenario(text);
    expect(read.scenario).toBeNull();
    expect(read.error).toBe(expected);
  });

  it('notes what was changed to fit', () => {
    const noted = readScenario(
      grid5 + '"heuristic": "magic", "weight": 7, "start": [0, 0], "goal": [4, 4], ' + rows + '}',
    );
    expect(noted.scenario).not.toBeNull();
    expect(noted.notes).toEqual([
      'Unknown heuristic "magic": using the default.',
      'The weight w = 7 became 5 (1 to 5 in steps of 0.5).',
    ]);
    const moved = readScenario(
      head('graph') + '"nodes": [{"x": -1, "y": 0.5}, {"x": 0.5, "y": 2}], "edges": []}',
    );
    expect(moved.notes).toEqual(['Node positions outside 0..1 were moved to the edge.']);
    const g = (moved.scenario!.input as { graph: Graph }).graph;
    expect([g.nodes()[0].x, g.nodes()[1].y, g.start(), g.goal()]).toEqual([0, 1, 0, 1]);
  });

  it('gives union-find lists their sets, and fields their defaults', () => {
    const sets = readScenario(
      structures + '"structure": "union_find", "operations": ["union 1 5"]}',
    );
    expect((sets.scenario!.input as { operations: Operation[] }).operations[0]).toEqual(
      op(StructOpKind.Create, 6),
    );
    const plainSort = readScenario(head('sorting') + '"values": [3, 1, 2]}');
    expect(plainSort.scenario!.algorithm).toBe('');
    expect(plainSort.scenario!.step).toBe(0);
    expect((plainSort.scenario!.input as { showNumbers: boolean }).showNumbers).toBe(true);
  });
});
