// Scenarios as JSON and as share codes (core/scenario.hpp); web/src/app/core/scenario.ts is the same
// line for line, so both apps write the same text and codes and give the same messages
#include "core/scenario.hpp"

#include "core/json.hpp"
#include "core/paths.hpp"

#include <algorithm>
#include <bit>
#include <cmath>
#include <cstring>
#include <filesystem>
#include <format>
#include <fstream>
#include <sstream>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

namespace {

constexpr std::string_view FORMAT = "algoviz-scenario";

// Thrown inside the readers; the message is the error shown
struct ScenarioError {
	std::string message;
};

[[noreturn]] void fail(std::string message) {
	throw ScenarioError{std::move(message)};
}

// ---- Building and checking the input of each tab (shared by the JSON and the code reader) ---------

SortInput buildSort(const std::vector<long long>& values, bool showNumbers) {
	auto count = static_cast<long long>(values.size());
	if (count < MIN_SCENARIO_VALUES || count > MAX_SCENARIO_VALUES) {
		fail(std::format("values: {} numbers; a scenario has {} to {}", count, MIN_SCENARIO_VALUES,
		                 MAX_SCENARIO_VALUES));
	}
	SortInput input;
	input.showNumbers = showNumbers;
	for (std::size_t i = 0; i < values.size(); i++) {
		if (values[i] < 0 || values[i] > MAX_SCENARIO_VALUE) {
			fail(std::format("values[{}]: {} is outside 0..{}", i, values[i], MAX_SCENARIO_VALUE));
		}
		input.values.push_back(static_cast<int>(values[i]));
	}
	return input;
}

void checkGridSize(long long width, long long height) {
	if (width < MIN_SCENARIO_GRID || width > MAX_SCENARIO_WIDTH) {
		fail(std::format("width: {} is outside {}..{}", width, MIN_SCENARIO_GRID, MAX_SCENARIO_WIDTH));
	}
	if (height < MIN_SCENARIO_GRID || height > MAX_SCENARIO_HEIGHT) {
		fail(std::format("height: {} is outside {}..{}", height, MIN_SCENARIO_GRID, MAX_SCENARIO_HEIGHT));
	}
}

struct Cell {
	long long x;
	long long y;
};

GridInput buildGrid(int width, int height, bool diagonal, std::string_view heuristic, double weight,
                    Cell start, Cell goal, const std::vector<int>& cells, std::vector<std::string>& notes) {
	GridInput input;
	input.grid = Grid(width, height);
	Grid& grid = input.grid;
	grid.setDiagonal(diagonal);
	for (auto [cell, name] : {std::pair{start, "start"}, std::pair{goal, "goal"}}) {
		if (!grid.inside(static_cast<int>(std::clamp(cell.x, -1LL, 1'000'000LL)),
		                 static_cast<int>(std::clamp(cell.y, -1LL, 1'000'000LL)))) {
			fail(
			    std::format("{}: ({}, {}) is outside the {} x {} grid", name, cell.x, cell.y, width, height));
		}
	}
	int startCell = grid.index(static_cast<int>(start.x), static_cast<int>(start.y));
	int goalCell = grid.index(static_cast<int>(goal.x), static_cast<int>(goal.y));
	if (startCell == goalCell) {
		fail("start and goal are the same cell");
	}
	grid.setStartAndGoal(startCell, goalCell);
	for (int cell = 0; cell < grid.nodeCount(); cell++) {
		grid.setWeight(cell, cells[static_cast<std::size_t>(cell)]);
	}
	if (!heuristicFromId(heuristic, input.heuristic)) {
		input.heuristic = Heuristic::Default;
		notes.push_back(std::format("Unknown heuristic \"{}\": using the default.", heuristic));
	}
	int tenths =
	    std::clamp(5 * static_cast<int>(std::floor(std::clamp(weight, 0.0, 10.0) * 2 + 0.5)), 10, 50);
	if (static_cast<double>(tenths) != weight * 10) {
		notes.push_back(std::format("The weight w = {} became {} (1 to 5 in steps of 0.5).",
		                            formatJsonNumber(weight), formatJsonNumber(tenths / 10.0)));
	}
	input.weightTenths = tenths;
	return input;
}

struct RawNode {
	std::string name;
	double x;
	double y;
};

struct RawEdge {
	std::string from;
	std::string to;
	long long weight;
};

GraphInput buildGraph(bool directed, const std::vector<RawNode>& nodes, const std::vector<RawEdge>& edges,
                      const std::optional<std::string>& start, const std::optional<std::string>& goal,
                      std::vector<std::string>& notes) {
	if (std::ssize(nodes) > Graph::MAX_NODES) {
		fail(std::format("nodes: {} nodes; at most {}", nodes.size(), Graph::MAX_NODES));
	}
	GraphInput input;
	Graph& graph = input.graph;
	graph.setDirected(directed);
	bool moved = false;
	for (std::size_t i = 0; i < nodes.size(); i++) {
		const RawNode& node = nodes[i];
		if (node.name.empty()) {
			fail(std::format("nodes[{}]: the name is empty", i));
		}
		for (std::size_t j = 0; j < i; j++) {
			if (nodes[j].name == node.name) {
				fail(std::format("nodes[{}]: the name \"{}\" is used twice", i, node.name));
			}
		}
		if (!std::isfinite(node.x) || !std::isfinite(node.y)) {
			fail(std::format("nodes[{}]: the position is not a number", i));
		}
		auto x = static_cast<float>(node.x);
		auto y = static_cast<float>(node.y);
		moved = moved || x < 0.f || x > 1.f || y < 0.f || y > 1.f;
		graph.addNode(x, y);
	}
	if (moved) {
		notes.emplace_back("Node positions outside 0..1 were moved to the edge.");
	}
	auto nodeOf = [&nodes](const std::string& name, const std::string& where) {
		for (std::size_t i = 0; i < nodes.size(); i++) {
			if (nodes[i].name == name) {
				return static_cast<int>(i);
			}
		}
		fail(std::format("{}: no node named \"{}\"", where, name));
	};
	for (std::size_t i = 0; i < edges.size(); i++) {
		const RawEdge& edge = edges[i];
		std::string where = std::format("edges[{}]", i);
		int from = nodeOf(edge.from, where);
		int to = nodeOf(edge.to, where);
		if (from == to) {
			fail(std::format("{}: an edge from {} to itself", where, edge.from));
		}
		if (edge.weight < -MAX_SCENARIO_WEIGHT || edge.weight > MAX_SCENARIO_WEIGHT) {
			fail(std::format("{}: the weight {} is outside -{}..{}", where, edge.weight, MAX_SCENARIO_WEIGHT,
			                 MAX_SCENARIO_WEIGHT));
		}
		if (graph.findEdge(from, to) >= 0) {
			fail(std::format("{}: a second edge between {} and {}", where, edge.from, edge.to));
		}
		graph.addEdge(from, to, edge.weight);
	}
	int last = std::max(0, graph.nodeCount() - 1);
	graph.setStart(start ? nodeOf(*start, "start") : 0);
	graph.setGoal(goal ? nodeOf(*goal, "goal") : last);
	return input;
}

std::string operationString(const Operation& op) {
	switch (op.kind) {
	case StructOpKind::Insert:
		return std::format("insert {}", op.a);
	case StructOpKind::Delete:
		return std::format("delete {}", op.a);
	case StructOpKind::Find:
		return std::format("find {}", op.a);
	case StructOpKind::ExtractMin:
		return "extract";
	case StructOpKind::Build: {
		std::string text = "build";
		for (int key : op.keys) {
			text += std::format(" {}", key);
		}
		return text;
	}
	case StructOpKind::Union:
		return std::format("union {} {}", op.a, op.b);
	case StructOpKind::Create:
		return std::format("make {} sets", op.a);
	}
	return {};
}

StructuresInput buildStructures(std::vector<Operation> operations, std::string_view structure) {
	bool create = !operations.empty() && operations.front().kind == StructOpKind::Create;
	if (operations.empty()) {
		fail("operations: the list is empty");
	}
	if (std::ssize(operations) > MAX_OPERATIONS + (create ? 1 : 0)) {
		fail(std::format("operations: {} operations; at most {}", operations.size(), MAX_OPERATIONS));
	}
	for (std::size_t i = 0; i < operations.size(); i++) {
		const Operation& op = operations[i];
		std::vector<int> numbers = op.keys;
		if (op.kind != StructOpKind::ExtractMin && op.kind != StructOpKind::Build) {
			numbers.push_back(op.a);
		}
		if (op.kind == StructOpKind::Union) {
			numbers.push_back(op.b);
		}
		if (op.kind == StructOpKind::Build && op.keys.empty()) {
			fail(std::format("operations[{}]: build needs keys", i));
		}
		for (int number : numbers) {
			if (number < 0 || number > MAX_KEY) {
				fail(std::format("operations[{}]: {} is outside 0..{}", i, number, MAX_KEY));
			}
		}
	}
	if (const DataStructure* found = findDataStructure(structure)) {
		if (std::string error = checkOperations(operations, found->kind); !error.empty()) {
			fail(error);
		}
	}
	return {std::move(operations)};
}

// ---- JSON ---------------------------------------------------------------------------------------

const Json& member(const Json& object, std::string_view key) {
	const Json* found = object.find(key);
	if (!found) {
		fail(std::format("{} is missing", key));
	}
	return *found;
}

long long wholeNumber(const Json& value, std::string_view path) {
	if (!value.isNumber() || std::floor(value.asNumber()) != value.asNumber() ||
	    std::abs(value.asNumber()) > 9'007'199'254'740'991.0) {
		fail(std::format("{} must be a whole number", path));
	}
	return static_cast<long long>(value.asNumber());
}

double number(const Json& value, std::string_view path) {
	if (!value.isNumber()) {
		fail(std::format("{} must be a number", path));
	}
	return value.asNumber();
}

bool boolean(const Json& value, std::string_view path) {
	if (!value.isBool()) {
		fail(std::format("{} must be true or false", path));
	}
	return value.asBool();
}

const std::string& text(const Json& value, std::string_view path) {
	if (!value.isString()) {
		fail(std::format("{} must be text", path));
	}
	return value.asString();
}

const Json::Array& array(const Json& value, std::string_view path) {
	if (!value.isArray()) {
		fail(std::format("{} must be a list", path));
	}
	return value.asArray();
}

Cell cellOf(const Json& value, std::string_view path) {
	const Json::Array& items = array(value, path);
	if (items.size() != 2) {
		fail(std::format("{} must be [x, y]", path));
	}
	return {wholeNumber(items[0], std::format("{}[0]", path)),
	        wholeNumber(items[1], std::format("{}[1]", path))};
}

Json cellJson(const Grid& grid, int cell) {
	return Json::array({grid.xOf(cell), grid.yOf(cell)});
}

Json toJson(const Scenario& scenario) {
	Json json = Json::object();
	json.set("format", FORMAT);
	json.set("version", SCENARIO_VERSION);
	json.set("tab", scenarioTabId(scenario.tab()));
	if (!scenario.algorithm.empty()) {
		json.set(scenario.tab() == ScenarioTab::Structures ? "structure" : "algorithm", scenario.algorithm);
	}
	if (const auto* sort = std::get_if<SortInput>(&scenario.input)) {
		Json values = Json::array();
		for (int value : sort->values) {
			values.push(value);
		}
		json.set("values", std::move(values));
		json.set("numbers", sort->showNumbers);
	} else if (const auto* input = std::get_if<GridInput>(&scenario.input)) {
		const Grid& grid = input->grid;
		json.set("width", grid.width());
		json.set("height", grid.height());
		json.set("diagonal", grid.diagonal());
		json.set("heuristic", heuristicId(input->heuristic));
		json.set("weight", input->weightTenths / 10.0);
		json.set("start", cellJson(grid, grid.start()));
		json.set("goal", cellJson(grid, grid.goal()));
		Json rows = Json::array();
		for (int y = 0; y < grid.height(); y++) {
			std::string row;
			for (int x = 0; x < grid.width(); x++) {
				int weight = grid.weight(grid.index(x, y));
				row += weight == Grid::WALL ? '#' : weight == 1 ? '.' : static_cast<char>('0' + weight);
			}
			rows.push(std::move(row));
		}
		json.set("rows", std::move(rows));
	} else if (const auto* graphInput = std::get_if<GraphInput>(&scenario.input)) {
		const Graph& graph = graphInput->graph;
		json.set("directed", graph.directed());
		if (graph.nodeCount() > 0) {
			json.set("start", Graph::nodeName(graph.start()));
			json.set("goal", Graph::nodeName(graph.goal()));
		}
		Json nodes = Json::array();
		for (int i = 0; i < graph.nodeCount(); i++) {
			const GraphNode& node = graph.nodes()[static_cast<std::size_t>(i)];
			nodes.push(Json::object({{"name", Graph::nodeName(i)},
			                         {"x", static_cast<double>(node.x)},
			                         {"y", static_cast<double>(node.y)}}));
		}
		json.set("nodes", std::move(nodes));
		Json edges = Json::array();
		for (const GraphEdge& edge : graph.edges()) {
			edges.push(Json::object({{"from", Graph::nodeName(edge.from)},
			                         {"to", Graph::nodeName(edge.to)},
			                         {"weight", edge.weight}}));
		}
		json.set("edges", std::move(edges));
	} else if (const auto* structures = std::get_if<StructuresInput>(&scenario.input)) {
		Json operations = Json::array();
		for (const Operation& op : structures->operations) {
			operations.push(operationString(op));
		}
		json.set("operations", std::move(operations));
	}
	if (scenario.step > 0) {
		json.set("step", static_cast<long long>(scenario.step));
	}
	return json;
}

// "insert 5", "build 4 8 1", "union 3 7", "make 12 sets", "extract" (any letter case and spacing)
Operation parseOperation(const std::string& line, std::size_t index) {
	std::vector<std::string> words;
	std::istringstream in(line);
	for (std::string word; in >> word;) {
		std::ranges::transform(word, word.begin(), [](char c) {
			return c >= 'A' && c <= 'Z' ? static_cast<char>(c - 'A' + 'a') : c;
		});
		words.push_back(word);
	}
	auto bad = [&] {
		fail(std::format("operations[{}]: \"{}\" is not an operation (insert N, delete N, find N, extract, "
		                 "build N ..., union A B, make N sets)",
		                 index, line));
	};
	auto numberAt = [&](std::size_t i) {
		if (i >= words.size() || words[i].empty() || words[i].size() > 9 ||
		    !std::ranges::all_of(words[i], [](char c) { return c >= '0' && c <= '9'; })) {
			bad();
		}
		return std::stoi(words[i]);
	};
	if (words.empty()) {
		bad();
	}
	const std::string& verb = words[0];
	Operation op;
	if (verb == "insert" || verb == "delete" || verb == "find") {
		op.kind = verb == "insert"   ? StructOpKind::Insert
		          : verb == "delete" ? StructOpKind::Delete
		                             : StructOpKind::Find;
		op.a = numberAt(1);
		if (words.size() != 2) {
			bad();
		}
	} else if (verb == "extract" && words.size() == 1) {
		op.kind = StructOpKind::ExtractMin;
	} else if (verb == "build" && words.size() >= 2) {
		op.kind = StructOpKind::Build;
		for (std::size_t i = 1; i < words.size(); i++) {
			op.keys.push_back(numberAt(i));
		}
	} else if (verb == "union" && words.size() == 3) {
		op.kind = StructOpKind::Union;
		op.a = numberAt(1);
		op.b = numberAt(2);
	} else if (verb == "make" && words.size() == 3 && words[2] == "sets") {
		op.kind = StructOpKind::Create;
		op.a = numberAt(1);
	} else {
		bad();
	}
	return op;
}

Scenario fromJson(const Json& json, std::vector<std::string>& notes) {
	if (!json.isObject()) {
		fail("A scenario is a JSON object: { ... }");
	}
	const Json* format = json.find("format");
	if (!format || !format->isString() || format->asString() != FORMAT) {
		fail(std::format("This is not an algoviz scenario: \"format\" must be \"{}\"", FORMAT));
	}
	long long version = wholeNumber(member(json, "version"), "version");
	if (version > SCENARIO_VERSION) {
		fail(std::format("This scenario has format version {}; this app reads version {}. A newer version of "
		                 "the app can load it.",
		                 version, SCENARIO_VERSION));
	}
	if (version < 1) {
		fail(std::format("version must be {}", SCENARIO_VERSION));
	}
	const std::string& tabId = text(member(json, "tab"), "tab");
	const ScenarioTab* tab = std::ranges::find(ALL_SCENARIO_TABS, tabId, scenarioTabId);
	if (tab == std::end(ALL_SCENARIO_TABS)) {
		fail(std::format("Unknown tab \"{}\": use sorting, grid, graph or structures", tabId));
	}
	Scenario scenario;
	std::string_view idKey = *tab == ScenarioTab::Structures ? "structure" : "algorithm";
	if (const Json* id = json.find(idKey)) {
		scenario.algorithm = text(*id, idKey);
	}
	if (const Json* step = json.find("step")) {
		long long value = wholeNumber(*step, "step");
		if (value < 0 || value > MAX_SCENARIO_STEP) {
			fail(std::format("step: {} is outside 0..{}", value, MAX_SCENARIO_STEP));
		}
		scenario.step = static_cast<std::size_t>(value);
	}
	auto optionalBool = [&json](std::string_view key, bool fallback) {
		const Json* value = json.find(key);
		return value ? boolean(*value, key) : fallback;
	};
	switch (*tab) {
	case ScenarioTab::Sorting: {
		std::vector<long long> values;
		const Json::Array& items = array(member(json, "values"), "values");
		values.reserve(items.size());
		for (std::size_t i = 0; i < items.size(); i++) {
			values.push_back(wholeNumber(items[i], std::format("values[{}]", i)));
		}
		scenario.input = buildSort(values, optionalBool("numbers", true));
		break;
	}
	case ScenarioTab::Grid: {
		long long width = wholeNumber(member(json, "width"), "width");
		long long height = wholeNumber(member(json, "height"), "height");
		checkGridSize(width, height);
		bool diagonal = optionalBool("diagonal", true);
		const Json* heuristic = json.find("heuristic");
		std::string heuristicText = heuristic ? text(*heuristic, "heuristic") : "default";
		const Json* weight = json.find("weight");
		double w = weight ? number(*weight, "weight") : 2.0;
		Cell start = cellOf(member(json, "start"), "start");
		Cell goal = cellOf(member(json, "goal"), "goal");
		const Json::Array& rows = array(member(json, "rows"), "rows");
		if (std::ssize(rows) != height) {
			fail(std::format("rows: {} rows for a height of {}", rows.size(), height));
		}
		std::vector<int> cells;
		for (std::size_t y = 0; y < rows.size(); y++) {
			std::string path = std::format("rows[{}]", y);
			const std::string& row = text(rows[y], path);
			if (std::ssize(row) != width) {
				fail(std::format("{}: {} cells for a width of {}", path, row.size(), width));
			}
			for (std::size_t x = 0; x < row.size(); x++) {
				char c = row[x];
				if (c != '#' && c != '.' && (c < '1' || c > '9')) {
					fail(std::format("{}: '{}' at x = {} is not a cell ('#' wall, '.' open, 2..9 weight)",
					                 path, c, x));
				}
				cells.push_back(c == '#' ? Grid::WALL : c == '.' ? 1 : c - '0');
			}
		}
		scenario.input = buildGrid(static_cast<int>(width), static_cast<int>(height), diagonal, heuristicText,
		                           w, start, goal, cells, notes);
		break;
	}
	case ScenarioTab::Graph: {
		bool directed = optionalBool("directed", false);
		std::vector<RawNode> nodes;
		const Json::Array& nodeItems = array(member(json, "nodes"), "nodes");
		for (std::size_t i = 0; i < nodeItems.size(); i++) {
			std::string path = std::format("nodes[{}]", i);
			const Json& item = nodeItems[i];
			if (!item.isObject()) {
				fail(std::format("{} must be an object", path));
			}
			const Json* name = item.find("name");
			nodes.push_back({name ? text(*name, path + ".name") : Graph::nodeName(static_cast<int>(i)),
			                 number(member(item, "x"), path + ".x"), number(member(item, "y"), path + ".y")});
		}
		std::vector<RawEdge> edges;
		const Json::Array& edgeItems = array(member(json, "edges"), "edges");
		for (std::size_t i = 0; i < edgeItems.size(); i++) {
			std::string path = std::format("edges[{}]", i);
			const Json& item = edgeItems[i];
			if (!item.isObject()) {
				fail(std::format("{} must be an object", path));
			}
			const Json* weight = item.find("weight");
			edges.push_back({text(member(item, "from"), path + ".from"),
			                 text(member(item, "to"), path + ".to"),
			                 weight ? wholeNumber(*weight, path + ".weight") : 1});
		}
		std::optional<std::string> start;
		std::optional<std::string> goal;
		if (const Json* value = json.find("start")) {
			start = text(*value, "start");
		}
		if (const Json* value = json.find("goal")) {
			goal = text(*value, "goal");
		}
		scenario.input = buildGraph(directed, nodes, edges, start, goal, notes);
		break;
	}
	case ScenarioTab::Structures: {
		std::vector<Operation> operations;
		const Json::Array& items = array(member(json, "operations"), "operations");
		operations.reserve(items.size());
		for (std::size_t i = 0; i < items.size(); i++) {
			operations.push_back(parseOperation(text(items[i], std::format("operations[{}]", i)), i));
		}
		scenario.input = buildStructures(std::move(operations), scenario.algorithm);
		break;
	}
	}
	return scenario;
}

// ---- Codes --------------------------------------------------------------------------------------

constexpr std::string_view BASE64 = "ABCDEFGHIJKLMNOPQRSTUVWXYZabcdefghijklmnopqrstuvwxyz0123456789-_";
constexpr int CODE_VERSION = 1;
// How the grid's cells are stored: runs of open and wall cells (open first), a bitmap of the walls
// (bit i of byte i / 8), or one varint per run of equal cells: (length - 1) * 10 + weight
enum CellCoding : std::uint8_t { RUNS, BITMAP, WEIGHTED };

class Writer {
public:
	void byte(int value) { bytes_.push_back(static_cast<std::uint8_t>(value)); }
	void varint(std::uint64_t value) {
		while (value >= 0x80) {
			byte(static_cast<int>(value & 0x7f) | 0x80);
			value >>= 7;
		}
		byte(static_cast<int>(value));
	}
	void signedVarint(long long value) {
		varint(value >= 0 ? static_cast<std::uint64_t>(value) * 2
		                  : static_cast<std::uint64_t>(-value) * 2 - 1);
	}
	void string(std::string_view text) {
		varint(text.size());
		for (char c : text) {
			byte(static_cast<unsigned char>(c));
		}
	}
	void float32(float value) {
		auto bits = std::bit_cast<std::uint32_t>(value);
		for (int k = 0; k < 4; k++) {
			byte(static_cast<int>((bits >> (8 * k)) & 0xff));
		}
	}
	void append(const std::vector<std::uint8_t>& more) {
		bytes_.insert(bytes_.end(), more.begin(), more.end());
	}
	std::vector<std::uint8_t>& bytes() { return bytes_; }

private:
	std::vector<std::uint8_t> bytes_;
};

[[noreturn]] void notACode() {
	fail("This is not a scenario code.");
}

class Reader {
public:
	explicit Reader(const std::vector<std::uint8_t>& bytes) : bytes_(bytes) {}
	int byte() {
		if (at_ >= bytes_.size()) {
			fail("The code is incomplete.");
		}
		return bytes_[at_++];
	}
	// At most 7 bytes (49 bits): the web version reads them exactly too
	long long varint() {
		long long value = 0;
		for (int shift = 0; shift < 49; shift += 7) {
			int b = byte();
			value += static_cast<long long>(b & 0x7f) << shift;
			if (b < 0x80) {
				return value;
			}
		}
		notACode();
	}
	long long signedVarint() {
		long long zigzag = varint();
		return zigzag % 2 == 0 ? zigzag / 2 : -(zigzag + 1) / 2;
	}
	std::string string() {
		long long size = varint();
		if (size > 64) {
			notACode();
		}
		std::string text;
		for (long long i = 0; i < size; i++) {
			text += static_cast<char>(byte());
		}
		return text;
	}
	double float32() {
		std::uint32_t bits = 0;
		for (int k = 0; k < 4; k++) {
			bits |= static_cast<std::uint32_t>(byte()) << (8 * k);
		}
		return static_cast<double>(std::bit_cast<float>(bits));
	}
	bool done() const { return at_ == bytes_.size(); }

private:
	const std::vector<std::uint8_t>& bytes_;
	std::size_t at_ = 0;
};

std::pair<int, int> fletcher16(const std::vector<std::uint8_t>& bytes, std::size_t count) {
	int sum1 = 0;
	int sum2 = 0;
	for (std::size_t i = 0; i < count; i++) {
		sum1 = (sum1 + bytes[i]) % 255;
		sum2 = (sum2 + sum1) % 255;
	}
	return {sum1, sum2};
}

std::vector<std::uint8_t> encodeCells(const Grid& grid) {
	int n = grid.nodeCount();
	if (grid.uniform()) {
		Writer runs;
		int cell = 0;
		bool wall = false;
		while (cell < n) {
			int length = 0;
			while (cell < n && grid.isWall(cell) == wall) {
				length++;
				cell++;
			}
			runs.varint(static_cast<std::uint64_t>(length));
			wall = !wall;
		}
		std::vector<std::uint8_t> bitmap(static_cast<std::size_t>((n + 7) / 8), 0);
		for (int c = 0; c < n; c++) {
			if (grid.isWall(c)) {
				bitmap[static_cast<std::size_t>(c / 8)] |= static_cast<std::uint8_t>(1 << (c % 8));
			}
		}
		Writer out;
		if (runs.bytes().size() <= bitmap.size()) {
			out.byte(RUNS);
			out.append(runs.bytes());
		} else {
			out.byte(BITMAP);
			out.append(bitmap);
		}
		return out.bytes();
	}
	Writer out;
	out.byte(WEIGHTED);
	int cell = 0;
	while (cell < n) {
		int weight = grid.weight(cell);
		int length = 0;
		while (cell < n && grid.weight(cell) == weight) {
			length++;
			cell++;
		}
		out.varint(static_cast<std::uint64_t>(length - 1) * 10 + static_cast<std::uint64_t>(weight));
	}
	return out.bytes();
}

std::vector<int> decodeCells(Reader& in, int n) {
	std::vector<int> cells;
	int coding = in.byte();
	if (coding == RUNS) {
		bool wall = false;
		while (std::ssize(cells) < n) {
			long long length = in.varint();
			if (length > n - std::ssize(cells)) {
				notACode();
			}
			cells.insert(cells.end(), static_cast<std::size_t>(length), wall ? Grid::WALL : 1);
			wall = !wall;
		}
	} else if (coding == BITMAP) {
		int bits = 0;
		for (int c = 0; c < n; c++) {
			if (c % 8 == 0) {
				bits = in.byte();
			}
			cells.push_back((bits >> (c % 8)) & 1 ? Grid::WALL : 1);
		}
	} else if (coding == WEIGHTED) {
		while (std::ssize(cells) < n) {
			long long token = in.varint();
			long long length = token / 10 + 1;
			if (length > n - std::ssize(cells)) {
				notACode();
			}
			cells.insert(cells.end(), static_cast<std::size_t>(length), static_cast<int>(token % 10));
		}
	} else {
		notACode();
	}
	return cells;
}

std::string base64(const std::vector<std::uint8_t>& bytes) {
	std::string text;
	for (std::size_t i = 0; i < bytes.size(); i += 3) {
		std::uint32_t chunk = static_cast<std::uint32_t>(bytes[i]) << 16;
		std::size_t count = std::min<std::size_t>(3, bytes.size() - i);
		if (count > 1) {
			chunk |= static_cast<std::uint32_t>(bytes[i + 1]) << 8;
		}
		if (count > 2) {
			chunk |= bytes[i + 2];
		}
		for (std::size_t k = 0; k <= count; k++) {
			text += BASE64[(chunk >> (18 - 6 * k)) & 0x3f];
		}
	}
	return text;
}

std::vector<std::uint8_t> unbase64(std::string_view text) {
	if (text.size() % 4 == 1) {
		fail("The code is incomplete.");
	}
	std::vector<std::uint8_t> bytes;
	std::uint32_t bits = 0;
	int count = 0;
	for (char c : text) {
		std::size_t value = BASE64.find(c);
		if (value == std::string_view::npos) {
			fail("A code has only the letters A-Z and a-z, the digits 0-9, '-' and '_'.");
		}
		bits = (bits << 6) | static_cast<std::uint32_t>(value);
		count += 6;
		if (count >= 8) {
			count -= 8;
			bytes.push_back(static_cast<std::uint8_t>((bits >> count) & 0xff));
		}
	}
	return bytes;
}

Scenario fromCode(const std::vector<std::uint8_t>& bytes, std::vector<std::string>& notes) {
	if (bytes.size() < 4) {
		fail("The code is incomplete.");
	}
	auto [sum1, sum2] = fletcher16(bytes, bytes.size() - 2);
	if (bytes[bytes.size() - 2] != sum1 || bytes[bytes.size() - 1] != sum2) {
		fail("The code is damaged or incomplete (its checksum does not match).");
	}
	std::vector<std::uint8_t> payload(bytes.begin(), bytes.end() - 2);
	Reader in(payload);
	int version = in.byte();
	if (version > CODE_VERSION) {
		fail(std::format("This code is from a newer version of the app (code version {}).", version));
	}
	if (version != CODE_VERSION) {
		notACode();
	}
	int tab = in.byte();
	if (tab >= static_cast<int>(std::size(ALL_SCENARIO_TABS))) {
		notACode();
	}
	Scenario scenario;
	long long step = in.varint();
	if (step > MAX_SCENARIO_STEP) {
		fail(std::format("step: {} is outside 0..{}", step, MAX_SCENARIO_STEP));
	}
	scenario.step = static_cast<std::size_t>(step);
	scenario.algorithm = in.string();
	switch (static_cast<ScenarioTab>(tab)) {
	case ScenarioTab::Sorting: {
		bool showNumbers = (in.byte() & 1) != 0;
		long long count = in.varint();
		if (count > MAX_SCENARIO_VALUES) {
			fail(std::format("values: {} numbers; a scenario has {} to {}", count, MIN_SCENARIO_VALUES,
			                 MAX_SCENARIO_VALUES));
		}
		std::vector<long long> values;
		values.reserve(static_cast<std::size_t>(count));
		for (long long i = 0; i < count; i++) {
			values.push_back(in.varint());
		}
		scenario.input = buildSort(values, showNumbers);
		break;
	}
	case ScenarioTab::Grid: {
		long long width = in.varint();
		long long height = in.varint();
		checkGridSize(width, height);
		bool diagonal = (in.byte() & 1) != 0;
		long long start = in.varint();
		long long goal = in.varint();
		std::string heuristic = in.string();
		int tenths = in.byte();
		std::vector<int> cells = decodeCells(in, static_cast<int>(width * height));
		auto cellAt = [width](long long cell) { return Cell{cell % width, cell / width}; };
		scenario.input = buildGrid(static_cast<int>(width), static_cast<int>(height), diagonal, heuristic,
		                           tenths / 10.0, cellAt(start), cellAt(goal), cells, notes);
		break;
	}
	case ScenarioTab::Graph: {
		bool directed = (in.byte() & 1) != 0;
		long long n = in.varint();
		if (n > Graph::MAX_NODES) {
			fail(std::format("nodes: {} nodes; at most {}", n, Graph::MAX_NODES));
		}
		std::vector<RawNode> nodes;
		for (int i = 0; i < static_cast<int>(n); i++) {
			double x = in.float32();
			double y = in.float32();
			nodes.push_back({Graph::nodeName(i), x, y});
		}
		auto nameOf = [](long long node) {
			return node <= Graph::MAX_NODES ? Graph::nodeName(static_cast<int>(node)) : std::string("?");
		};
		std::string start = nameOf(in.varint());
		std::string goal = nameOf(in.varint());
		long long m = in.varint();
		if (m > static_cast<long long>(Graph::MAX_NODES) * Graph::MAX_NODES) {
			notACode();
		}
		std::vector<RawEdge> edges;
		for (long long i = 0; i < m; i++) {
			std::string from = nameOf(in.varint());
			std::string to = nameOf(in.varint());
			edges.push_back({from, to, in.signedVarint()});
		}
		scenario.input = n > 0 ? buildGraph(directed, nodes, edges, start, goal, notes)
		                       : buildGraph(directed, nodes, edges, std::nullopt, std::nullopt, notes);
		break;
	}
	case ScenarioTab::Structures: {
		long long count = in.varint();
		if (count > MAX_OPERATIONS + 1) {
			fail(std::format("operations: {} operations; at most {}", count, MAX_OPERATIONS));
		}
		std::vector<Operation> operations;
		for (long long i = 0; i < count; i++) {
			Operation op;
			int kind = in.byte();
			if (kind > static_cast<int>(StructOpKind::Create)) {
				notACode();
			}
			op.kind = static_cast<StructOpKind>(kind);
			auto value = [&in] { return static_cast<int>(std::min(in.varint(), 1'000'000LL)); };
			if (op.kind == StructOpKind::Build) {
				long long keys = in.varint();
				if (keys > MAX_OPERATIONS) {
					notACode();
				}
				for (long long k = 0; k < keys; k++) {
					op.keys.push_back(value());
				}
			} else if (op.kind != StructOpKind::ExtractMin) {
				op.a = value();
				if (op.kind == StructOpKind::Union) {
					op.b = value();
				}
			}
			operations.push_back(std::move(op));
		}
		scenario.input = buildStructures(std::move(operations), scenario.algorithm);
		break;
	}
	}
	if (!in.done()) {
		notACode();
	}
	return scenario;
}

std::string trim(std::string_view text) {
	std::size_t first = text.find_first_not_of(" \t\r\n");
	if (first == std::string_view::npos) {
		return {};
	}
	std::size_t last = text.find_last_not_of(" \t\r\n");
	return std::string(text.substr(first, last - first + 1));
}

} // namespace

std::string_view scenarioTabId(ScenarioTab tab) {
	switch (tab) {
	case ScenarioTab::Sorting:
		return "sorting";
	case ScenarioTab::Grid:
		return "grid";
	case ScenarioTab::Graph:
		return "graph";
	case ScenarioTab::Structures:
		return "structures";
	}
	return {};
}

std::string_view scenarioTabName(ScenarioTab tab) {
	switch (tab) {
	case ScenarioTab::Sorting:
		return "Sorting";
	case ScenarioTab::Grid:
		return "Grid";
	case ScenarioTab::Graph:
		return "Graph";
	case ScenarioTab::Structures:
		return "Data structures";
	}
	return {};
}

std::string checkOperations(std::vector<Operation>& operations, StructureKind kind) {
	bool heap = kind == StructureKind::Heap;
	bool sets = kind == StructureKind::UnionFind;
	std::string_view words = heap   ? "insert, extract or build"
	                         : sets ? "union or find"
	                                : "insert, delete or find";
	int made = -1; // union-find: the sets made by a Create first
	for (std::size_t i = 0; i < operations.size(); i++) {
		const Operation& op = operations[i];
		std::string text = operationString(op);
		bool allowed = sets ? op.kind == StructOpKind::Union || op.kind == StructOpKind::Find ||
		                          op.kind == StructOpKind::Create
		               : heap ? op.kind == StructOpKind::Insert || op.kind == StructOpKind::ExtractMin ||
		                            op.kind == StructOpKind::Build
		                      : op.kind == StructOpKind::Insert || op.kind == StructOpKind::Delete ||
		                            op.kind == StructOpKind::Find;
		if (!allowed) {
			return std::format("operations[{}]: \"{}\" does not work here: use {}.", i, text, words);
		}
		if (!sets) {
			continue;
		}
		if (op.kind == StructOpKind::Create) {
			if (i > 0) {
				return std::format("operations[{}]: \"{}\" can only come first", i, text);
			}
			if (op.a < 1 || op.a > MAX_ELEMENTS) {
				return std::format("operations[{}]: \"{}\": 1 to {} sets", i, text, MAX_ELEMENTS);
			}
			made = op.a;
			continue;
		}
		for (int element : {op.a, op.b}) {
			if (element >= MAX_ELEMENTS) {
				return std::format("operations[{}]: \"{}\": elements are 0..{}", i, text, MAX_ELEMENTS - 1);
			}
			if (made > 0 && element >= made) {
				return std::format("operations[{}]: \"{}\": only {} sets are made", i, text, made);
			}
		}
	}
	if (sets && made < 0) {
		int largest = 1;
		for (const Operation& op : operations) {
			largest = std::max({largest, op.a, op.b});
		}
		operations.insert(operations.begin(), Operation{.kind = StructOpKind::Create, .a = largest + 1});
	}
	return {};
}

std::string scenarioJson(const Scenario& scenario) {
	return writeJson(toJson(scenario), JsonStyle::Pretty) + "\n";
}

ScenarioRead scenarioFromJson(std::string_view text) {
	ScenarioRead result;
	JsonParse parsed = parseJson(text);
	if (parsed.error) {
		result.error = std::format("Not valid JSON: {}", parsed.error->text());
		return result;
	}
	try {
		result.scenario = fromJson(parsed.value, result.notes);
	} catch (const ScenarioError& error) {
		result.error = error.message;
		result.notes.clear();
	}
	return result;
}

std::string scenarioCode(const Scenario& scenario) {
	Writer out;
	out.byte(CODE_VERSION);
	out.byte(static_cast<int>(scenario.tab()));
	out.varint(scenario.step);
	out.string(scenario.algorithm);
	if (const auto* sort = std::get_if<SortInput>(&scenario.input)) {
		out.byte(sort->showNumbers ? 1 : 0);
		out.varint(sort->values.size());
		for (int value : sort->values) {
			out.varint(static_cast<std::uint64_t>(value));
		}
	} else if (const auto* input = std::get_if<GridInput>(&scenario.input)) {
		const Grid& grid = input->grid;
		out.varint(static_cast<std::uint64_t>(grid.width()));
		out.varint(static_cast<std::uint64_t>(grid.height()));
		out.byte(grid.diagonal() ? 1 : 0);
		out.varint(static_cast<std::uint64_t>(grid.start()));
		out.varint(static_cast<std::uint64_t>(grid.goal()));
		out.string(heuristicId(input->heuristic));
		out.byte(input->weightTenths);
		out.append(encodeCells(grid));
	} else if (const auto* graphInput = std::get_if<GraphInput>(&scenario.input)) {
		const Graph& graph = graphInput->graph;
		out.byte(graph.directed() ? 1 : 0);
		out.varint(static_cast<std::uint64_t>(graph.nodeCount()));
		for (const GraphNode& node : graph.nodes()) {
			out.float32(node.x);
			out.float32(node.y);
		}
		out.varint(static_cast<std::uint64_t>(graph.start()));
		out.varint(static_cast<std::uint64_t>(graph.goal()));
		out.varint(static_cast<std::uint64_t>(graph.edgeCount()));
		for (const GraphEdge& edge : graph.edges()) {
			out.varint(static_cast<std::uint64_t>(edge.from));
			out.varint(static_cast<std::uint64_t>(edge.to));
			out.signedVarint(edge.weight);
		}
	} else if (const auto* structures = std::get_if<StructuresInput>(&scenario.input)) {
		out.varint(structures->operations.size());
		for (const Operation& op : structures->operations) {
			out.byte(static_cast<int>(op.kind));
			if (op.kind == StructOpKind::Build) {
				out.varint(op.keys.size());
				for (int key : op.keys) {
					out.varint(static_cast<std::uint64_t>(key));
				}
			} else if (op.kind != StructOpKind::ExtractMin) {
				out.varint(static_cast<std::uint64_t>(op.a));
				if (op.kind == StructOpKind::Union) {
					out.varint(static_cast<std::uint64_t>(op.b));
				}
			}
		}
	}
	auto [sum1, sum2] = fletcher16(out.bytes(), out.bytes().size());
	out.byte(sum1);
	out.byte(sum2);
	return base64(out.bytes());
}

ScenarioRead scenarioFromCode(std::string_view code) {
	ScenarioRead result;
	std::string text = trim(code);
	// A link: the code is the value of scenario=
	if (std::size_t at = text.find("scenario="); at != std::string::npos) {
		text = text.substr(at + 9);
		text = text.substr(0, text.find_first_of("&#"));
	}
	if (text.empty()) {
		result.error = "The code is empty.";
		return result;
	}
	try {
		result.scenario = fromCode(unbase64(text), result.notes);
	} catch (const ScenarioError& error) {
		result.error = error.message;
		result.notes.clear();
	}
	return result;
}

ScenarioRead readScenario(std::string_view text) {
	std::string trimmed = trim(text);
	bool json = trimmed.starts_with('{') || trimmed.starts_with('[');
	return json ? scenarioFromJson(trimmed) : scenarioFromCode(trimmed);
}

ScenarioRead loadScenario(std::string_view source) {
	std::string trimmed = trim(source);
	if (trimmed.starts_with('"') && trimmed.ends_with('"') && trimmed.size() >= 2) {
		trimmed = trimmed.substr(1, trimmed.size() - 2); // a path copied with its quotes
	}
	std::error_code error;
	std::u8string name(trimmed.begin(), trimmed.end());
	std::filesystem::path path(name);
	bool file = !trimmed.empty() && !trimmed.starts_with('{') && !trimmed.starts_with('[') &&
	            trimmed.size() < 4096 && std::filesystem::is_regular_file(path, error);
	if (!file) {
		return readScenario(source);
	}
	std::ifstream in(path, std::ios::binary);
	std::stringstream contents;
	contents << in.rdbuf();
	if (!in) {
		ScenarioRead result;
		result.error = std::format("Could not read {}", trimmed);
		return result;
	}
	return readScenario(contents.str());
}
