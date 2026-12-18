// Scenarios (core/scenario.hpp) and the JSON reader/writer under them (core/json.hpp). The web version
// has the same checks in web/src/app/core/scenario.spec.ts with the same expected strings: the codes,
// the JSON texts and the messages below are what both apps must produce.
//
//   scenario_test           run the checks
//   scenario_test --print   print the fixture codes (to update both test files)
#include "check.hpp"
#include "core/graph.hpp"
#include "core/graph_algorithms.hpp"
#include "core/graph_tracer.hpp"
#include "core/grid.hpp"
#include "core/grid_graph.hpp"
#include "core/json.hpp"
#include "core/paths.hpp"
#include "core/random.hpp"
#include "core/scenario.hpp"
#include "core/sort_tracer.hpp"
#include "core/sorts.hpp"
#include "core/structures.hpp"

#include <algorithm>
#include <cstdint>
#include <filesystem>
#include <format>
#include <fstream>
#include <iostream>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

using test::check;

namespace {

// ---- JSON -----------------------------------------------------------------------------------------

double f32(double value) {
	return static_cast<double>(static_cast<float>(value));
}

void testNumbers() {
	const std::pair<double, std::string_view> cases[] = {
	    {0.0, "0"},
	    {-0.0, "0"},
	    {1.0, "1"},
	    {-15.0, "-15"},
	    {120.0, "120"},
	    {999'999.0, "999999"},
	    {9'007'199'254'740'991.0, "9007199254740991"},
	    {1e20, "100000000000000000000"},
	    {1e21, "1e+21"},
	    {123456789012345680000.0, "123456789012345680000"},
	    {0.5, "0.5"},
	    {2.5, "2.5"},
	    {0.1, "0.1"},
	    {f32(0.1), "0.1"},
	    {1.0 / 3.0, "0.3333333333333333"},
	    {f32(1.0 / 3.0), "0.33333334"},
	    {f32(0.7), "0.7"},
	    {f32(0.123456789), "0.12345679"},
	    {1e-7, "1e-7"},
	    {1.5e-7, "1.5e-7"},
	    {0.000001, "0.000001"},
	    {-0.25, "-0.25"},
	    {0.0001220703125, "0.00012207031"}, // 2^-13: ten exact digits
	    {0.001953125, "0.001953125"},       // 2^-9: all seven digits are needed
	    {1e300, "1e+300"},
	    {5e-324, "5e-324"},
	    {1.7976931348623157e308, "1.7976931348623157e+308"},
	};
	for (auto [value, expected] : cases) {
		std::string text = formatJsonNumber(value);
		check(text == expected, std::format("formatJsonNumber({}) = {}, expected {}", value, text, expected));
		JsonParse back = parseJson(text);
		bool same = back.ok() && (back.value.asNumber() == value ||
		                          static_cast<float>(back.value.asNumber()) == static_cast<float>(value));
		check(same, std::format("{} reads back", text));
	}
}

Json sampleValue() {
	Json value = Json::object();
	value.set("name", "Grid \"A\"\\\n\t\x01 \u00e9");
	value.set("list", Json::array({1, 2.5, -3, true, false, nullptr}));
	value.set("words", Json::array({"a", "b"}));
	value.set("point", Json::object({{"x", 0.25}, {"y", -0.125}}));
	value.set("nested", Json::array({Json::array({1, 2}), Json::object(), Json::array()}));
	value.set("empty", "");
	return value;
}

constexpr std::string_view SAMPLE_PRETTY = R"({
  "name": "Grid \"A\"\\\n\t\u0001 é",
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
})";

constexpr std::string_view SAMPLE_COMPACT =
    R"({"name":"Grid \"A\"\\\n\t\u0001 é","list":[1,2.5,-3,true,false,null],"words":["a","b"],)"
    R"("point":{"x":0.25,"y":-0.125},"nested":[[1,2],{},[]],"empty":""})";

void testJson() {
	Json value = sampleValue();
	std::string pretty = writeJson(value, JsonStyle::Pretty);
	std::string compact = writeJson(value, JsonStyle::Compact);
	check(pretty == SAMPLE_PRETTY, "pretty JSON:\n" + pretty);
	check(compact == SAMPLE_COMPACT, "compact JSON:\n" + compact);
	for (const std::string& text : {pretty, compact}) {
		JsonParse back = parseJson(text);
		check(back.ok() && back.value == value, "JSON round trip");
		check(back.ok() && writeJson(back.value, JsonStyle::Pretty) == pretty, "JSON written again");
	}
	JsonParse escapes = parseJson(R"("\u0041\u00e9\ud83d\ude00\/\b\f\r")");
	check(escapes.ok() && escapes.value.asString() == "A\u00e9\U0001F600/\b\f\r", "string escapes");
	JsonParse spaced = parseJson(" \n\t{ \"a\" : [ 1 , 2 ] } \r\n");
	check(spaced.ok() && spaced.value.find("a")->asArray().size() == 2, "whitespace");
	check(parseJson("-0.5e2").value.asNumber() == -50.0, "exponent");
	check(parseJson("[]").value.asArray().empty() && parseJson("{}").value.asObject().empty(), "empty");
}

// Each text and the error both apps report for it
const std::pair<std::string_view, std::string_view> JSON_ERRORS[] = {
    {"", "line 1, column 1: unexpected end of the text"},
    {"{", "line 1, column 2: unexpected end of the text"},
    {"[1,]", "line 1, column 4: unexpected character ']'"},
    {"[1 2]", "line 1, column 4: expected ',' or ']' in an array"},
    {"{\"a\" 1}", "line 1, column 6: expected ':' after a key"},
    {"{\"a\":1 \"b\":2}", "line 1, column 8: expected ',' or '}' in an object"},
    {"{\"a\":1,\"a\":2}", "line 1, column 8: duplicate key \"a\""},
    {"{1:2}", "line 1, column 2: expected a string key"},
    {"01", "line 1, column 1: invalid number"},
    {"-", "line 1, column 1: invalid number"},
    {"1.", "line 1, column 1: invalid number"},
    {"1e999", "line 1, column 1: number out of range"},
    {"\"abc", "line 1, column 1: unterminated string"},
    {"\"a\\qb\"", "line 1, column 3: invalid escape '\\q'"},
    {"\"\\u12\"", "line 1, column 2: invalid \\u escape"},
    {"\"\\ud800\"", "line 1, column 2: lone surrogate in a \\u escape"},
    {"\"a\tb\"", "line 1, column 3: control character in a string"},
    {"[1]x", "line 1, column 4: text after the end of the value"},
    {"tru", "line 1, column 1: unexpected character 't'"},
    {"\n\n  @", "line 3, column 3: unexpected character '@'"},
    {"{\"a\":[1,\n  {\"b\":}]}", "line 2, column 8: unexpected character '}'"},
};

void testJsonErrors() {
	for (auto [text, expected] : JSON_ERRORS) {
		JsonParse parsed = parseJson(text);
		std::string got = parsed.error ? parsed.error->text() : "no error";
		check(got == expected, std::format("parseJson(\"{}\"): {}", text, got));
	}
	std::string deep(101, '[');
	JsonParse parsed = parseJson(deep);
	check(parsed.error && parsed.error->text() == "line 1, column 101: nested too deeply", "nesting limit");
	check(parseJson(std::string(100, '[') + std::string(100, ']')).ok(), "100 levels are fine");
}

// ---- Scenarios ------------------------------------------------------------------------------------

Scenario sortScenario(std::vector<int> values, std::string algorithm, bool numbers, std::size_t step) {
	return {std::move(algorithm), step, SortInput{std::move(values), numbers}};
}

Scenario gridScenario(Grid grid, std::string algorithm, Heuristic heuristic, int tenths, std::size_t step) {
	return {std::move(algorithm), step, GridInput{std::move(grid), heuristic, tenths}};
}

Scenario graphScenario(Graph graph, std::string algorithm, std::size_t step) {
	return {std::move(algorithm), step, GraphInput{std::move(graph)}};
}

Scenario structuresScenario(std::vector<Operation> operations, std::string structure, std::size_t step) {
	return {std::move(structure), step, StructuresInput{std::move(operations)}};
}

// The fixed scenarios whose codes both test files know
std::vector<std::pair<std::string, Scenario>> fixtures() {
	std::vector<std::pair<std::string, Scenario>> list;
	list.emplace_back("sorting", sortScenario(makeData(12, Distribution::Random, 5), "quick", false, 7));
	Grid maze(15, 11);
	maze.setDiagonal(false);
	generateMaze(maze, MazeKind::RecursiveBacktracker, 5);
	list.emplace_back("grid maze", gridScenario(maze, "astar", Heuristic::Manhattan, 25, 3));
	Grid walls(20, 12);
	generateMaze(walls, MazeKind::RandomWalls, 4);
	list.emplace_back("grid walls", gridScenario(walls, "bfs", Heuristic::Default, 20, 0));
	Grid weights(12, 8);
	generateMaze(weights, MazeKind::RandomWeights, 2);
	list.emplace_back("grid weights", gridScenario(weights, "dijkstra", Heuristic::Octile, 50, 0));
	list.emplace_back("graph", graphScenario(makeGraph(GraphPreset::Random, 6, false, 2), "dijkstra", 4));
	list.emplace_back("graph negative",
	                  graphScenario(makeGraph(GraphPreset::NegativeEdges, 5, true, 3), "bellman_ford", 0));
	list.emplace_back("heap",
	                  structuresScenario(randomOperations(StructureKind::Heap, 5, 3), "binary_heap", 2));
	list.emplace_back("union-find",
	                  structuresScenario(randomOperations(StructureKind::UnionFind, 6, 3), "union_find", 0));
	return list;
}

// What scenario_test --print wrote (the same strings are in scenario.spec.ts)
// clang-format off (one code per line, as printed)
const std::pair<std::string_view, std::string_view> EXPECTED_CODES[] = {
    {"sorting", "AQAHBXF1aWNrAAwIAgkLBwoBBgwEBQOG-g"},
    {"grid maze", "AQEDBWFzdGFyDwsAEJQBCW1hbmhhdHRhbhkB__-g4Fc1itp9LYLWfYuKXfWA4P8fqEU"},
    {"grid walls", "AQEAA2JmcxQMAX2GAQdkZWZhdWx0FAEAAaqQghwgjIYOKBEoS0TIFrBbgskUwAPIGQiEJEBaSQ"},
    {"grid weights", "AQEACGRpamtzdHJhDAgBMzgGb2N0aWxlMgIEDwYHBgUDIgYHBhwGLDoHBSI6BgUiHAYHCAcGBRgGBwYHHAcGBA0"
                     "EBQYHHAcGBA0CBAYHHAcGBAIBazg"},
    {"graph", "AQIECGRpamtzdHJhAAas3QY_E2MBP-_-QD_IsU0_U1ylPsoTSD6-2WY_gq0yPj7Q2j5UOVU_"
              "opdRPVbRrz4FAwgABBIAAhIBBBABABICBRADABoDAhwFABpHaA"},
    {"graph negative", "AQIADGJlbGxtYW5fZm9yZAEFcMmxPcjU3T590IM-2gDsPfz7HD9E-k0-qrwdPg8uVT8gey0_"
                       "MNdCPwAEBgEAAQADKAIBFgIEFAQCJAMEDuWq"},
    {"heap", "AQMCC2JpbmFyeV9oZWFwBgQDUkwoADMAAQMDA6i7"},
    {"union-find", "AQMACnVuaW9uX2ZpbmQIBgYFAwMFAwUFAAEFAAQCAgIAAgB-kw"},
};
// clang-format on

// A small scenario of each tab and its file text
std::vector<std::pair<Scenario, std::string_view>> smallFiles() {
	Grid grid(5, 5);
	grid.setDiagonal(false);
	grid.setStartAndGoal(grid.index(0, 2), grid.index(4, 2));
	for (int y = 0; y < 4; y++) {
		grid.setWeight(grid.index(2, y), Grid::WALL);
	}
	grid.setWeight(grid.index(1, 1), 3);
	grid.setWeight(grid.index(3, 4), 9);
	Graph graph;
	graph.setDirected(true);
	graph.addNode(0.1f, 0.5f);
	graph.addNode(0.5f, 0.25f);
	graph.addNode(0.9f, 1.f / 3.f);
	graph.addEdge(0, 1, 4);
	graph.addEdge(1, 2, -2);
	graph.addEdge(0, 2, 7);
	graph.setStart(0);
	graph.setGoal(2);
	return {
	    {sortScenario({5, 3, 8, 1}, "bubble", true, 0), R"({
  "format": "algoviz-scenario",
  "version": 1,
  "tab": "sorting",
  "algorithm": "bubble",
  "values": [5, 3, 8, 1],
  "numbers": true
}
)"},
	    {gridScenario(grid, "weighted_astar", Heuristic::Default, 35, 12), R"({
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
)"},
	    {graphScenario(graph, "bellman_ford", 0), R"({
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
)"},
	    {structuresScenario({{.kind = StructOpKind::Create, .a = 4},
	                         {.kind = StructOpKind::Union, .a = 0, .b = 1},
	                         {.kind = StructOpKind::Find, .a = 1}},
	                        "union_find", 3),
	     R"({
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
)"},
	};
}

void checkRoundTrip(const Scenario& scenario, const std::string& name) {
	std::string json = scenarioJson(scenario);
	ScenarioRead fromJson = scenarioFromJson(json);
	check(fromJson.scenario && *fromJson.scenario == scenario,
	      std::format("{}: JSON round trip ({})", name, fromJson.error));
	check(fromJson.notes.empty(), name + ": no notes");
	if (fromJson.scenario) {
		check(scenarioJson(*fromJson.scenario) == json, name + ": the same JSON again");
	}
	std::string code = scenarioCode(scenario);
	ScenarioRead fromCode = scenarioFromCode(code);
	check(fromCode.scenario && *fromCode.scenario == scenario,
	      std::format("{}: code round trip ({})", name, fromCode.error));
	check(readScenario(json).scenario == scenario && readScenario(code).scenario == scenario,
	      name + ": readScenario tells JSON from codes");
}

// ---- The same events from the loaded input --------------------------------------------------------

// FNV-1a over the event fields (as parity_test, simpler: the runs here are only compared with each other)
std::string summary(Generator<Event> run) {
	std::uint32_t hash = 2166136261u;
	long long count = 0;
	for (const Event& e : run) {
		for (long long x :
		     {static_cast<long long>(e.type), static_cast<long long>(e.flags), e.begins ? 1LL : 0LL,
		      static_cast<long long>(e.line), static_cast<long long>(e.a), static_cast<long long>(e.b),
		      static_cast<long long>(e.c), static_cast<long long>(e.value), static_cast<long long>(e.old)}) {
			for (int k = 0; k < 8; k++) {
				hash ^= static_cast<std::uint32_t>((static_cast<unsigned long long>(x) >> (8 * k)) & 0xffu);
				hash *= 16777619u;
			}
		}
		if (++count >= 20'000) {
			break;
		}
	}
	return std::format("{} {:08x}", count, hash);
}

std::string runEvents(const Scenario& scenario) {
	if (const auto* sort = std::get_if<SortInput>(&scenario.input)) {
		SortTracer tracer(sort->values);
		return summary(findSort(scenario.algorithm)->run(tracer));
	}
	if (const auto* input = std::get_if<GridInput>(&scenario.input)) {
		const Grid& grid = input->grid;
		const PathAlgorithm& algorithm = *findGridAlgorithm(scenario.algorithm);
		GridGraph cells(grid);
		GraphTracer tracer(grid.nodeCount(), algorithm.cellGraph ? cells.edgeCount() : 0);
		SearchProblem problem{grid, &grid, grid.start(), grid.goal()};
		problem.heuristic = input->heuristic;
		problem.weightTenths = input->weightTenths;
		return summary(algorithm.run(tracer, problem));
	}
	if (const auto* input = std::get_if<GraphInput>(&scenario.input)) {
		const Graph& graph = input->graph;
		if (const PathAlgorithm* path = findPath(scenario.algorithm)) {
			GraphTracer tracer(graph.nodeCount(), graph.edgeCount(), false);
			SearchProblem problem{graph, nullptr, graph.start(), graph.goal()};
			return summary(path->run(tracer, problem));
		}
		const GraphAlgorithm& algorithm = *findGraphAlgorithm(scenario.algorithm);
		GraphTracer tracer(graph.nodeCount(), graph.edgeCount(), algorithm.usesMatrix);
		return summary(algorithm.run(tracer, graph));
	}
	const auto& input = std::get<StructuresInput>(scenario.input);
	StructureTracer tracer;
	return summary(findDataStructure(scenario.algorithm)->run(tracer, input.operations));
}

void checkSameEvents(const Scenario& scenario, const std::string& name) {
	std::string original = runEvents(scenario);
	for (const ScenarioRead& read :
	     {scenarioFromJson(scenarioJson(scenario)), scenarioFromCode(scenarioCode(scenario))}) {
		check(read.scenario && runEvents(*read.scenario) == original,
		      name + ": the same events after loading");
	}
}

void testRoundTrips() {
	Rng rng(11);
	auto sorts = sortAlgorithms();
	for (int round = 0; round < 40; round++) {
		int size = rng.uniform(MIN_SCENARIO_VALUES, round < 30 ? 60 : 3000);
		std::vector<int> values;
		values.reserve(static_cast<std::size_t>(size));
		for (int i = 0; i < size; i++) {
			values.push_back(rng.uniform(0, MAX_SCENARIO_VALUE));
		}
		const SortAlgorithm& algorithm = sorts[static_cast<std::size_t>(round) % sorts.size()];
		Scenario scenario = sortScenario(values, std::string(algorithm.id), round % 2 == 0,
		                                 static_cast<std::size_t>(rng.uniform(0, 500)));
		checkRoundTrip(scenario, std::format("sorting round {}", round));
		if (size <= algorithm.maxSize) {
			checkSameEvents(scenario, std::format("sorting {}", algorithm.id));
		}
	}
	auto grids = gridAlgorithms();
	int index = 0;
	for (MazeKind kind : ALL_MAZES) {
		for (bool diagonal : {true, false}) {
			Grid grid(rng.uniform(MIN_SCENARIO_GRID, 60), rng.uniform(MIN_SCENARIO_GRID, 40));
			grid.setDiagonal(diagonal);
			generateMaze(grid, kind, static_cast<std::uint64_t>(rng.uniform(1, 999)));
			const PathAlgorithm& algorithm = grids[static_cast<std::size_t>(index++) % grids.size()];
			Heuristic heuristic = ALL_HEURISTICS[static_cast<std::size_t>(index) % std::size(ALL_HEURISTICS)];
			Scenario scenario = gridScenario(grid, std::string(algorithm.id), heuristic, 10 + 5 * (index % 9),
			                                 static_cast<std::size_t>(index));
			std::string name = std::format("grid {} {}", mazeName(kind), diagonal ? "diagonal" : "straight");
			checkRoundTrip(scenario, name);
			checkSameEvents(scenario, name + " " + std::string(algorithm.id));
		}
	}
	Grid biggest(MAX_SCENARIO_WIDTH, MAX_SCENARIO_HEIGHT);
	generateMaze(biggest, MazeKind::RandomWeights, 9);
	checkRoundTrip(gridScenario(biggest, "astar", Heuristic::Default, 20, 0), "the biggest grid");
	std::vector<std::string_view> graphIds;
	for (const PathAlgorithm& algorithm : pathAlgorithms()) {
		if (!algorithm.gridOnly) {
			graphIds.push_back(algorithm.id);
		}
	}
	for (const GraphAlgorithm& algorithm : graphAlgorithms()) {
		graphIds.push_back(algorithm.id);
	}
	for (std::size_t p = 0; p < std::size(ALL_PRESETS); p++) {
		for (bool directed : {false, true}) {
			int nodes = ALL_PRESETS[p] == GraphPreset::LargeRandom ? LARGE_RANDOM_NODES : rng.uniform(2, 30);
			Graph graph =
			    makeGraph(ALL_PRESETS[p], nodes, directed, static_cast<std::uint64_t>(rng.uniform(1, 999)));
			std::string name =
			    std::format("graph {} {}", presetName(ALL_PRESETS[p]), directed ? "directed" : "undirected");
			for (std::size_t k = 0; k < 3; k++) {
				std::string_view id = graphIds[(p * 6 + (directed ? 3 : 0) + k) % graphIds.size()];
				Scenario scenario = graphScenario(graph, std::string(id), p + k);
				checkRoundTrip(scenario, name);
				checkSameEvents(scenario, name + " " + std::string(id));
			}
		}
	}
	checkRoundTrip(graphScenario(Graph(), "dijkstra", 0), "an empty graph");
	for (const DataStructure& structure : dataStructures()) {
		for (int size : {MIN_SIZE, 9, MAX_SIZE}) {
			Scenario scenario =
			    structuresScenario(randomOperations(structure.kind, size, static_cast<std::uint64_t>(size)),
			                       std::string(structure.id), static_cast<std::size_t>(size));
			std::string name = std::format("{} size {}", structure.id, size);
			checkRoundTrip(scenario, name);
			checkSameEvents(scenario, name);
		}
		ParsedOperations typed = parseOperations("insert 5 3 8, delete 3, find 8", structure.kind);
		if (typed.error.empty()) {
			checkRoundTrip(structuresScenario(typed.operations, std::string(structure.id), 0),
			               std::string(structure.id) + " typed");
		}
	}
	// An unknown algorithm is kept as it is (the tab falls back and says so)
	checkRoundTrip(sortScenario({4, 2}, "no_such_sort", true, 0), "unknown algorithm");
	checkRoundTrip(sortScenario({4, 2}, "", true, 0), "no algorithm");
}

void testFiles() {
	for (const auto& [scenario, expected] : smallFiles()) {
		std::string json = scenarioJson(scenario);
		check(json == expected, "file text:\n" + json);
		check(scenarioFromJson(expected).scenario == scenario, "file read back");
	}
}

void testCodes() {
	for (const auto& [name, scenario] : fixtures()) {
		std::string code = scenarioCode(scenario);
		const auto* expected =
		    std::ranges::find_if(EXPECTED_CODES, [&name](const auto& entry) { return entry.first == name; });
		check(expected != std::end(EXPECTED_CODES) && expected->second == code,
		      std::format("{}: code {}", name, code));
		check(scenarioFromCode(code).scenario == scenario, name + ": code read back");
		// A link works too, and a damaged code is noticed
		std::string link = "https://example.org/#/grid?view=animation&scenario=" + code + "&step=3";
		check(scenarioFromCode(link).scenario == scenario, name + ": code in a link");
		std::string damaged = code;
		damaged[damaged.size() / 2] = damaged[damaged.size() / 2] == 'A' ? 'B' : 'A';
		check(!scenarioFromCode(damaged).scenario, name + ": damaged code");
	}
	// A typical maze and graph fit in a link
	Grid maze(41, 37);
	generateMaze(maze, MazeKind::RecursiveBacktracker, 3);
	std::string code = scenarioCode(gridScenario(maze, "astar", Heuristic::Default, 20, 0));
	check(code.size() < 400, std::format("a 41 x 37 maze is a code of {} characters", code.size()));
	Graph graph = makeGraph(GraphPreset::Random, 10, false, 4);
	code = scenarioCode(graphScenario(graph, "dijkstra", 0));
	check(code.size() < 300, std::format("a graph of 10 nodes is a code of {} characters", code.size()));
}

// The start of a scenario text of a tab
std::string head(std::string_view tab) {
	return std::format(R"({{"format": "algoviz-scenario", "version": 1, "tab": "{}", )", tab);
}

// Scenario texts that do not load, and the message both apps show
void testErrors() {
	std::string grid = head("grid") + R"("width": 5, "height": 5, "start": [0, 0], "goal": [4, 4], )";
	std::string rows = R"("rows": [".....", ".....", ".....", ".....", "....."])";
	std::string grid5 = head("grid") + R"("width": 5, "height": 5, )";
	std::string graph =
	    head("graph") + R"("nodes": [{"name": "A", "x": 0, "y": 0}, {"name": "B", "x": 1, "y": 1}], )";
	std::string structures = head("structures");
	const std::pair<std::string, std::string_view> cases[] = {
	    {"[1, 2]", "A scenario is a JSON object: { ... }"},
	    {"{\"format\": \"x\"}", "This is not an algoviz scenario: \"format\" must be \"algoviz-scenario\""},
	    {R"({"format": "algoviz-scenario", "version": 2, "tab": "grid"})",
	     "This scenario has format version 2; this app reads version 1. A newer version of the app can load "
	     "it."},
	    {R"({"format": "algoviz-scenario", "tab": "grid"})", "version is missing"},
	    {R"({"format": "algoviz-scenario", "version": 1, "tab": "maze"})",
	     "Unknown tab \"maze\": use sorting, grid, graph or structures"},
	    {head("sorting") + R"("values": [1]})", "values: 1 numbers; a scenario has 2 to 10000"},
	    {head("sorting") + R"("values": [1, 1000]})", "values[1]: 1000 is outside 0..999"},
	    {head("sorting") + R"("values": [1, 2.5]})", "values[1] must be a whole number"},
	    {head("sorting") + R"("values": [1, 2], "numbers": 1})", "numbers must be true or false"},
	    {head("sorting") + R"("values": "1 2"})", "values must be a list"},
	    {head("sorting") + R"("algorithm": 5, "values": [1, 2]})", "algorithm must be text"},
	    {head("sorting") + R"("values": [1, 2], "step": -1})", "step: -1 is outside 0..999999999"},
	    {head("grid") + R"("width": 3, "height": 5})", "width: 3 is outside 5..200"},
	    {head("grid") + R"("width": 5, "height": 151})", "height: 151 is outside 5..150"},
	    {grid + R"("rows": [".....", "....."]})", "rows: 2 rows for a height of 5"},
	    {grid + R"("rows": [".....", "....", ".....", ".....", "....."]})",
	     "rows[1]: 4 cells for a width of 5"},
	    {grid + R"("rows": [".....", "..x..", ".....", ".....", "....."]})",
	     "rows[1]: 'x' at x = 2 is not a cell ('#' wall, '.' open, 2..9 weight)"},
	    {grid5 + R"("start": [0, 0], "goal": [0, 0], )" + rows + "}", "start and goal are the same cell"},
	    {grid5 + R"("start": [5, 0], "goal": [0, 0], )" + rows + "}",
	     "start: (5, 0) is outside the 5 x 5 grid"},
	    {grid5 + R"("start": [1], "goal": [0, 0], )" + rows + "}", "start must be [x, y]"},
	    {graph + R"("edges": [{"from": "A", "to": "C"}]})", "edges[0]: no node named \"C\""},
	    {graph + R"("edges": [{"from": "A", "to": "A"}]})", "edges[0]: an edge from A to itself"},
	    {graph + R"("edges": [{"from": "A", "to": "B"}, {"from": "B", "to": "A"}]})",
	     "edges[1]: a second edge between B and A"},
	    {graph + R"("edges": [{"from": "A", "to": "B", "weight": 1000000}]})",
	     "edges[0]: the weight 1000000 is outside -999999..999999"},
	    {graph + R"("edges": [], "start": "Q"})", "start: no node named \"Q\""},
	    {head("graph") +
	         R"("nodes": [{"name": "A", "x": 0, "y": 0}, {"name": "A", "x": 1, "y": 1}], "edges": []})",
	     "nodes[1]: the name \"A\" is used twice"},
	    {head("graph") + R"("nodes": [{"x": 0}], "edges": []})", "y is missing"},
	    {head("graph") + R"("nodes": [3], "edges": []})", "nodes[0] must be an object"},
	    {structures + R"("operations": []})", "operations: the list is empty"},
	    {structures + R"("operations": ["insert five"]})",
	     "operations[0]: \"insert five\" is not an operation (insert N, delete N, find N, extract, build N "
	     "..., "
	     "union A B, make N sets)"},
	    {structures + R"("operations": ["insert 1000"]})", "operations[0]: 1000 is outside 0..999"},
	    {structures + R"("structure": "binary_heap", "operations": ["insert 5", "delete 5"]})",
	     "operations[1]: \"delete 5\" does not work here: use insert, extract or build."},
	    {structures + R"("structure": "union_find", "operations": ["make 3 sets", "union 1 4"]})",
	     "operations[1]: \"union 1 4\": only 3 sets are made"},
	    {structures + R"("structure": "union_find", "operations": ["union 1 40"]})",
	     "operations[0]: \"union 1 40\": elements are 0..31"},
	    {structures + R"("structure": "union_find", "operations": ["union 1 2", "make 3 sets"]})",
	     "operations[1]: \"make 3 sets\" can only come first"},
	    {"{\"format\": \"algoviz-scenario\",}", "Not valid JSON: line 1, column 31: expected a string key"},
	    {"", "The code is empty."},
	    {"AQ", "The code is incomplete."},
	    {"ab$d", "A code has only the letters A-Z and a-z, the digits 0-9, '-' and '_'."},
	    {"AAAAAAAB", "The code is damaged or incomplete (its checksum does not match)."},
	    {"AgAAAAII", "This code is from a newer version of the app (code version 2)."},
	};
	for (const auto& [text, expected] : cases) {
		ScenarioRead read = readScenario(text);
		check(!read.scenario && read.error == expected, std::format("{}\n    gave: {}", text, read.error));
	}
	// Notes: what was changed to fit
	ScenarioRead noted = readScenario(
	    grid5 + R"("heuristic": "magic", "weight": 7, "start": [0, 0], "goal": [4, 4], )" + rows + "}");
	std::vector<std::string> gridNotes = {"Unknown heuristic \"magic\": using the default.",
	                                      "The weight w = 7 became 5 (1 to 5 in steps of 0.5)."};
	check(noted.scenario && noted.notes == gridNotes, "grid notes");
	ScenarioRead moved =
	    readScenario(head("graph") + R"("nodes": [{"x": -1, "y": 0.5}, {"x": 0.5, "y": 2}], "edges": []})");
	std::vector<std::string> graphNotes = {"Node positions outside 0..1 were moved to the edge."};
	check(moved.scenario && moved.notes == graphNotes, "graph notes");
	if (moved.scenario) {
		const Graph& g = std::get<GraphInput>(moved.scenario->input).graph;
		check(g.nodes()[0].x == 0.f && g.nodes()[1].y == 1.f && g.start() == 0 && g.goal() == 1,
		      "moved nodes, default start and goal");
	}
	// Union-find lists without "make N sets" get enough sets
	ScenarioRead sets =
	    readScenario(structures + R"("structure": "union_find", "operations": ["union 1 5"]})");
	check(sets.scenario && std::get<StructuresInput>(sets.scenario->input).operations.front() ==
	                           Operation{.kind = StructOpKind::Create, .a = 6},
	      "union-find gets its sets");
	// Optional fields
	ScenarioRead plain = readScenario(head("sorting") + R"("values": [3, 1, 2]})");
	check(plain.scenario && plain.scenario->algorithm.empty() && plain.scenario->step == 0 &&
	          std::get<SortInput>(plain.scenario->input).showNumbers,
	      "defaults");
}

void testFilesOnDisk() {
	std::filesystem::path file = std::filesystem::temp_directory_path() / "algoviz-scenario-test.json";
	Scenario scenario = sortScenario({9, 4, 7}, "insertion", true, 2);
	{
		std::ofstream out(file, std::ios::binary);
		out << scenarioJson(scenario);
	}
	check(loadScenario(file.string()).scenario == scenario, "loadScenario reads a file");
	check(loadScenario("\"" + file.string() + "\"").scenario == scenario, "a path in quotes");
	check(loadScenario(scenarioCode(scenario)).scenario == scenario, "loadScenario takes a code");
	check(loadScenario(scenarioJson(scenario)).scenario == scenario, "loadScenario takes JSON text");
	std::error_code error;
	std::filesystem::remove(file, error);
}

void print() {
	for (const auto& [name, scenario] : fixtures()) {
		std::cout << std::format("    {{\"{}\", \"{}\"}},\n", name, scenarioCode(scenario));
	}
}

} // namespace

int main(int argc, char* argv[]) {
	if (argc > 1 && std::string_view(argv[1]) == "--print") {
		print();
		return 0;
	}
	testNumbers();
	testJson();
	testJsonErrors();
	testFiles();
	testRoundTrips();
	testCodes();
	testErrors();
	testFilesOnDisk();
	return test::report("scenario_test");
}
