#pragma once

#include "core/graph.hpp"
#include "core/grid.hpp"
#include "core/search_space.hpp"
#include "core/structures.hpp"

#include <cstddef>
#include <cstdint>
#include <optional>
#include <string>
#include <string_view>
#include <variant>
#include <vector>

// A scenario is one tab's whole input, to save as a file or share as a short code:
//   sorting     the values (0..999), the algorithm and the Numbers view option
//   grid        size, walls, weights, start, goal, diagonal moves, the algorithm, heuristic and w
//   graph       nodes (names and positions), weighted edges, directed, start, goal, the algorithm
//   structures  the structure and its operation list
// plus the step to open at. The web version (web/src/app/core/scenario.ts) writes the same JSON text
// and the same codes, and reads both with the same checks and messages.
//
// JSON (version 1), keys in this order; "step" only when it is not 0:
//   {"format": "algoviz-scenario", "version": 1, "tab": "grid", "algorithm": "astar",
//    "width": 5, "height": 3, "diagonal": true, "heuristic": "default", "weight": 2,
//    "start": [0, 1], "goal": [4, 1], "rows": ["..#..", ".2#..", "....."], "step": 12}
//   sorting: "values": [5, 3, 8], "numbers": true
//   graph: "directed": false, "start": "A", "goal": "C",
//          "nodes": [{"name": "A", "x": 0.1, "y": 0.5}, ...],
//          "edges": [{"from": "A", "to": "B", "weight": 4}, ...]
//   structures: "structure": "avl" (instead of "algorithm"), "operations": ["insert 5", "delete 3", ...]
//   Grid rows: '#' wall, '.' weight 1, '2'..'9' heavier cells.
//
// The code: the same scenario as compact bytes (varints, walls as runs or a bitmap, positions as
// 32-bit floats) with a 2-byte checksum, in base64url (A-Z a-z 0-9 - _).

enum class ScenarioTab : std::uint8_t { Sorting, Grid, Graph, Structures };

inline constexpr ScenarioTab ALL_SCENARIO_TABS[] = {ScenarioTab::Sorting, ScenarioTab::Grid,
                                                    ScenarioTab::Graph, ScenarioTab::Structures};
// "sorting", "grid", "graph", "structures"
std::string_view scenarioTabId(ScenarioTab tab);
// "Sorting", "Grid", "Graph", "Data structures" (the tab titles)
std::string_view scenarioTabName(ScenarioTab tab);

inline constexpr int SCENARIO_VERSION = 1;
inline constexpr int MAX_SCENARIO_VALUE = 999; // sorting values 0..999 (as typed numbers)
inline constexpr int MIN_SCENARIO_VALUES = 2;
inline constexpr int MAX_SCENARIO_VALUES = 10'000;
inline constexpr int MIN_SCENARIO_GRID = 5; // grid width and height
inline constexpr int MAX_SCENARIO_WIDTH = 200;
inline constexpr int MAX_SCENARIO_HEIGHT = 150;
inline constexpr long long MAX_SCENARIO_STEP = 999'999'999;
inline constexpr long long MAX_SCENARIO_WEIGHT = 999'999; // graph edge weights (as edge lists)

struct SortInput {
	std::vector<int> values;
	bool showNumbers = true;
	bool operator==(const SortInput&) const = default;
};

struct GridInput {
	Grid grid{MIN_SCENARIO_GRID, MIN_SCENARIO_GRID};
	Heuristic heuristic = Heuristic::Default;
	int weightTenths = 20; // weighted A*'s w: 10..50 in steps of 5
	bool operator==(const GridInput&) const = default;
};

struct GraphInput {
	Graph graph;
	bool operator==(const GraphInput&) const = default;
};

struct StructuresInput {
	std::vector<Operation> operations;
	bool operator==(const StructuresInput&) const = default;
};

struct Scenario {
	std::string algorithm; // the algorithm id (data structures: the structure id); empty = keep the tab's
	std::size_t step = 0;  // the playback step to open at
	std::variant<SortInput, GridInput, GraphInput, StructuresInput> input;

	ScenarioTab tab() const { return static_cast<ScenarioTab>(input.index()); }
	bool operator==(const Scenario&) const = default;
};

struct ScenarioRead {
	std::optional<Scenario> scenario; // nullopt: error says why
	std::string error;
	std::vector<std::string> notes; // something was changed to fit (shown after loading)
};

// Pretty JSON (see JsonStyle), ending with a newline
std::string scenarioJson(const Scenario& scenario);
ScenarioRead scenarioFromJson(std::string_view text);

std::string scenarioCode(const Scenario& scenario);
// Also takes a whole link: the code after "scenario=" is used
ScenarioRead scenarioFromCode(std::string_view code);

// JSON text when it starts with '{' or '[' (after spaces), else a code or a link with a code
ScenarioRead readScenario(std::string_view text);
// A file's contents when `source` names a file that exists, else readScenario(source)
ScenarioRead loadScenario(std::string_view source);

// The operation list for a structure: union-find lists get a Create of enough sets first when they
// have none. Returns an error (empty = fine): an operation the structure does not have, an element
// outside the sets.
std::string checkOperations(std::vector<Operation>& operations, StructureKind kind);
