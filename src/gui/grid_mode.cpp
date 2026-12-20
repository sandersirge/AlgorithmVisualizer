#include "gui/grid_mode.hpp"

#include "core/random.hpp"
#include "graph_mode_shared.hpp"
#include "gui/motion.hpp"
#include "gui/patterns.hpp"
#include "gui/playback.hpp"
#include "gui/scale.hpp"
#include "gui/theme.hpp"
#include "gui/ui.hpp"

#include <SFML/Graphics/RectangleShape.hpp>
#include <SFML/Graphics/VertexArray.hpp>
#include <imgui.h>

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <format>
#include <numbers>
#include <tuple>
#include <utility>

namespace {

using motion::mix;

// How long a cell takes to change colour, and a ripple to spread (seconds, at slow speeds)
constexpr double CELL_FADE = 0.26;
constexpr double RIPPLE = 0.52;

// The colour of a mark (for its pattern, see theme::patternOf)
sf::Color markColour(NodeMark mark) {
	switch (mark) {
	case NodeMark::Frontier:
		return theme::FRONTIER;
	case NodeMark::Visited:
		return theme::VISITED;
	case NodeMark::FrontierB:
		return theme::FRONTIER_B;
	case NodeMark::VisitedB:
		return theme::VISITED_B;
	case NodeMark::Scanned:
		return theme::SCANNED;
	case NodeMark::Path:
		return theme::PATH;
	case NodeMark::Unseen:
		break;
	}
	return sf::Color::Transparent;
}

// The colour of a cell with a mark: walls, weights mixed into the ground, the mark on top
sf::Color cellColor(const Grid& grid, int cell, NodeMark mark) {
	if (grid.isWall(cell)) {
		return theme::CELL_WALL;
	}
	float heavy = static_cast<float>(grid.weight(cell) - 1) / (Grid::MAX_WEIGHT - 1);
	sf::Color ground = mix(theme::CELL_OPEN, theme::CELL_HEAVY, heavy);
	switch (mark) {
	case NodeMark::Frontier:
		return mix(ground, theme::FRONTIER, 0.8f);
	case NodeMark::Visited:
		return mix(ground, theme::VISITED, 0.7f);
	case NodeMark::FrontierB:
		return mix(ground, theme::FRONTIER_B, 0.8f);
	case NodeMark::VisitedB:
		return mix(ground, theme::VISITED_B, 0.7f);
	case NodeMark::Scanned:
		return mix(ground, theme::SCANNED, 0.7f);
	case NodeMark::Path:
		return mix(ground, theme::PATH, 0.55f);
	case NodeMark::Unseen:
		break;
	}
	return ground;
}

// Size and top left corner of the cells so the grid fits the area, centred
struct Layout {
	float cell;
	sf::Vector2f origin;
};

// The grid goes below the caption
Layout layoutFor(const Grid& grid, sf::FloatRect area) {
	area.position.y += caption::height();
	area.size.y -= caption::height();
	float cell = std::floor(std::min(area.size.x / static_cast<float>(grid.width()),
	                                 area.size.y / static_cast<float>(grid.height())));
	cell = std::max(cell, 2.f);
	sf::Vector2f size{cell * static_cast<float>(grid.width()), cell * static_cast<float>(grid.height())};
	return {cell, area.position + (area.size - size) / 2.f};
}

std::string_view optimalityText(const PathAlgorithm& algorithm) {
	if (algorithm.cellGraph) {
		return algorithm.id == "grid_components" ? "the connected regions of open cells"
		                                         : "a minimum spanning tree of the open cells (a forest when "
		                                           "they are not connected)";
	}
	if (algorithm.anyAngle) {
		return "a path of straight segments, never costlier than A*'s";
	}
	switch (algorithm.optimality) {
	case Optimality::Cost:
		return algorithm.ignoresWeights ? "the cheapest path when all weights are 1" : "the cheapest path";
	case Optimality::Hops:
		return "the path with the fewest steps (ignores weights)";
	case Optimality::None:
		return "a path, not necessarily a short one";
	}
	return "";
}

} // namespace

GridMode::GridMode() : PlayerMode("grid", 25) {
	algorithmIndex_ = static_cast<int>(findGridAlgorithm("astar") - gridAlgorithms().data());
	mazeIndex_ =
	    static_cast<int>(std::ranges::find(ALL_MAZES, MazeKind::RandomWalls) - std::begin(ALL_MAZES));
	seed_ = 3;
	generate(false);
	committed_ = grid_;
}

bool GridMode::selectAlgorithm(std::string_view id) {
	const PathAlgorithm* found = findGridAlgorithm(id);
	if (!found) {
		return false;
	}
	algorithmIndex_ = static_cast<int>(found - gridAlgorithms().data());
	restartRun();
	return true;
}

std::optional<Scenario> GridMode::scenario() const {
	std::size_t step = building_ || view_ == View::Race ? 0 : player_.cursor();
	return Scenario{std::string(algorithm().id), step, GridInput{grid_, heuristic_, weightTenths_}};
}

std::string GridMode::loadScenario(const Scenario& scenario, std::vector<std::string>& notes) {
	const auto* input = std::get_if<GridInput>(&scenario.input);
	if (!input) {
		return "Not a grid scenario.";
	}
	if (const PathAlgorithm* found = findGridAlgorithm(scenario.algorithm)) {
		algorithmIndex_ = static_cast<int>(found - gridAlgorithms().data());
	} else if (!scenario.algorithm.empty()) {
		notes.push_back(
		    std::format("Unknown algorithm \"{}\": kept {}.", scenario.algorithm, algorithm().name));
	}
	heuristic_ = input->heuristic;
	weightTenths_ = input->weightTenths;
	// The edits before it and the loaded grid are separate undo steps
	drag_ = Drag::None;
	commitEdits(true);
	grid_ = input->grid;
	columns_ = grid_.width();
	rows_ = grid_.height();
	commitEdits(true);
	view_ = View::Animation;
	restartRun();
	seek(scenario.step);
	return {};
}

bool GridMode::selectPreset(int index) {
	if (index < 0 || index >= static_cast<int>(std::size(ALL_MAZES))) {
		return false;
	}
	mazeIndex_ = index;
	generate(false);
	return true;
}

void GridMode::saveSettings(Settings& settings) const {
	settings.set("grid.algorithm", algorithm().id);
	settings.set("grid.heuristic", heuristicId(heuristic_));
	settings.setDouble("grid.weight", weightTenths_ / 10.0);
	settings.setInt("grid.columns", columns_);
	settings.setInt("grid.rows", rows_);
	settings.setBool("grid.diagonal", grid_.diagonal());
	settings.setInt("grid.maze", mazeIndex_);
	settings.setInt("grid.seed", seed_);
	saveSpeed(settings);
	settings.setInt("grid.brush_weight", brushWeight_);
	settings.setBool("grid.show_numbers", showNumbers_);
	settings.setBool("grid.show_parents", showTree_);
	settings.setBool("grid.show_recent", showRecent_);
	settings.setBool("grid.watch_build", watchBuild_);
	settings.set("grid.view", view_ == View::Race ? "race" : "animation");
	race_.saveSettings(settings);
}

void GridMode::loadSettings(const Settings& settings) {
	if (const PathAlgorithm* found = findGridAlgorithm(settings.getString("grid.algorithm", ""))) {
		algorithmIndex_ = static_cast<int>(found - gridAlgorithms().data());
	}
	heuristic_ = Heuristic::Default;
	heuristicFromId(settings.getString("grid.heuristic", "default"), heuristic_);
	weightTenths_ = 5 * static_cast<int>(std::lround(2.0 * settings.getDouble("grid.weight", 2.0, 1.0, 5.0)));
	columns_ =
	    static_cast<int>(settings.getInt("grid.columns", columns_, MIN_SCENARIO_GRID, MAX_SCENARIO_WIDTH));
	rows_ = static_cast<int>(settings.getInt("grid.rows", rows_, MIN_SCENARIO_GRID, MAX_SCENARIO_HEIGHT));
	mazeIndex_ = static_cast<int>(
	    settings.getInt("grid.maze", mazeIndex_, 0, static_cast<long long>(std::size(ALL_MAZES)) - 1));
	seed_ = static_cast<int>(settings.getInt("grid.seed", seed_, 1, 999'999));
	brushWeight_ = static_cast<int>(settings.getInt("grid.brush_weight", brushWeight_, 2, Grid::MAX_WEIGHT));
	showNumbers_ = settings.getBool("grid.show_numbers", showNumbers_);
	showTree_ = settings.getBool("grid.show_parents", showTree_);
	showRecent_ = settings.getBool("grid.show_recent", showRecent_);
	watchBuild_ = false; // the saved maze appears at once; Generate builds the next one
	bool watch = settings.getBool("grid.watch_build", false);
	bool diagonal = settings.getBool("grid.diagonal", grid_.diagonal());
	grid_ = Grid(columns_, rows_);
	grid_.setDiagonal(diagonal);
	race_.loadSettings(settings);
	view_ = settings.getString("grid.view", "animation") == "race" ? View::Race : View::Animation;
	generate(false);
	watchBuild_ = watch;
	loadSpeed(settings);
	history_.clear();
	committed_ = grid_;
}

void GridMode::restartRun() {
	stopRun();         // the old generator reads the old grid, problem and tracer: drop it first
	building_ = false; // a maze being built is finished at once (grid_ is the finished maze)
	changes_.clear();
	runGrid_ = std::make_unique<Grid>(grid_);
	launchRun();
	runOutdated_ = false;
	sinceRestart_ = 0.0;
	restartRace();
}

void GridMode::launchRun() {
	if (algorithm().dynamic) {
		dynamicGrid_ = std::make_unique<Grid>(*runGrid_);
		problem_ = std::make_unique<SearchProblem>(*dynamicGrid_, dynamicGrid_.get(), runGrid_->start(),
		                                           runGrid_->goal(), &changes_, dynamicGrid_.get());
	} else {
		dynamicGrid_.reset();
		problem_ =
		    std::make_unique<SearchProblem>(*runGrid_, runGrid_.get(), runGrid_->start(), runGrid_->goal());
	}
	problem_->heuristic = heuristic_;
	problem_->weightTenths = weightTenths_;
	int edges = 0;
	cellGraph_.reset();
	if (algorithm().cellGraph) {
		cellGraph_ = std::make_unique<GridGraph>(*runGrid_);
		edges = cellGraph_->edgeCount();
	}
	tracer_ = std::make_unique<GraphTracer>(runGrid_->nodeCount(), edges);
	startRun(GraphState::initial(runGrid_->nodeCount(), edges), algorithm().run(*tracer_, *problem_));
}

bool GridMode::canRepair() const {
	const Grid& run = *runGrid_;
	return algorithm().dynamic && !building_ && player_.cursor() > 0 && grid_.width() == run.width() &&
	       grid_.height() == run.height() && grid_.start() == run.start() && grid_.goal() == run.goal() &&
	       grid_.diagonal() == run.diagonal();
}

void GridMode::repairRun() {
	std::size_t at = player_.cursor();
	bool resume = player_.playing() || player_.atEnd();
	std::erase_if(changes_, [at](const CostChange& change) { return change.at > at; });
	Grid before = gridAt(at);
	const GraphState& state = player_.state();
	CostChange change{at, {}};
	for (int cell = 0; cell < grid_.nodeCount(); cell++) {
		if (before.weight(cell) == grid_.weight(cell)) {
			continue;
		}
		if (grid_.isWall(cell) && static_cast<size_t>(cell) < state.group.size() &&
		    state.group[static_cast<size_t>(cell)] == 1) {
			grid_.setWeight(cell, before.weight(cell)); // the agent's cell stays open
			continue;
		}
		change.cells.push_back({cell, grid_.weight(cell)});
	}
	if (!change.cells.empty()) {
		if (!changes_.empty() && changes_.back().at == at) {
			// More painting at the same step: one change
			for (const CellChange& cell : change.cells) {
				auto& cells = changes_.back().cells;
				auto it = std::ranges::find(cells, cell.cell, &CellChange::cell);
				if (it == cells.end()) {
					cells.push_back(cell);
				} else {
					it->weight = cell.weight;
				}
			}
		} else {
			changes_.push_back(std::move(change));
		}
	}
	// Replay the run with its changes up to the step shown; from there it repairs the path
	stopRun();
	launchRun();
	player_.seek(at);
	player_.holdAtGate();
	if (resume) {
		player_.play();
	}
	runOutdated_ = false;
	sinceRestart_ = 0.0;
}

void GridMode::gridEdited() {
	if (view_ == View::Animation && canRepair()) {
		runOutdated_ = true; // update() repairs the run
	} else {
		restartRun();
	}
}

Grid GridMode::gridAt(std::size_t step) const {
	Grid grid = *runGrid_;
	for (const CostChange& change : changes_) {
		if (change.at <= step) {
			for (const CellChange& cell : change.cells) {
				grid.setWeight(cell.cell, cell.weight);
			}
		}
	}
	return grid;
}

Grid GridMode::shownGrid() const {
	if (building_) {
		return buildGrid();
	}
	bool sameSize = grid_.width() == runGrid_->width() && grid_.height() == runGrid_->height();
	if (!algorithm().dynamic || (runOutdated_ && sameSize)) {
		// Walls, weights, start and goal from the edited grid (it may be ahead of the run while painting)
		return sameSize ? grid_ : *runGrid_;
	}
	return gridAt(player_.cursor());
}

int GridMode::agentCell() const {
	const std::vector<int>& group = player_.state().group;
	auto it = std::ranges::find(group, 1);
	return it == group.end() ? -1 : static_cast<int>(it - group.begin());
}

std::vector<std::pair<int, int>> GridMode::pathLinks() const {
	const GraphState& state = player_.state();
	auto marked = [&](int cell) {
		return cell >= 0 && static_cast<size_t>(cell) < state.marks.size() &&
		       state.marks[static_cast<size_t>(cell)] == NodeMark::Path;
	};
	std::vector<std::pair<int, int>> links;
	if (building_) {
		return links;
	}
	if (algorithm().dynamic) {
		// Repairs change the path: each path cell links to its parent (the cell before it, or for D* Lite
		// the next one towards the goal)
		for (int cell = 0; cell < static_cast<int>(state.marks.size()); cell++) {
			int parent = state.parent[static_cast<size_t>(cell)];
			if (marked(cell) && marked(parent)) {
				links.emplace_back(parent, cell);
			}
		}
		return links;
	}
	// The path through the cells marked so far
	const std::vector<int>& path = tracer_->path();
	for (size_t i = 1; i < path.size(); i++) {
		if (marked(path[i - 1]) && marked(path[i])) {
			links.emplace_back(path[i - 1], path[i]);
		}
	}
	return links;
}

void GridMode::restartRace() {
	if (view_ == View::Race) {
		race_.start(grid_);
	}
}

bool GridMode::selectView(std::string_view view) {
	view_ = view == "race" ? View::Race : View::Animation;
	restartRace();
	return view == "race" || view == "animation";
}

bool GridMode::setOption(std::string_view name, std::string_view value) {
	if (name == "build" && (value == "on" || value == "off")) {
		// build=on: watch the selected maze being built (--preset), e.g. for screenshots with --step
		watchBuild_ = value == "on";
		generate(false);
		return true;
	}
	if (name == "heuristic") {
		if (!heuristicFromId(value, heuristic_)) {
			return false;
		}
		restartRun();
		return true;
	}
	if (name == "weight") {
		std::string text(value);
		char* end = nullptr;
		double weight = std::strtod(text.c_str(), &end);
		if (text.empty() || end != text.c_str() + text.size() || !(weight >= 1.0 && weight <= 5.0)) {
			return false;
		}
		weightTenths_ = 5 * static_cast<int>(std::lround(2.0 * weight));
		restartRun();
		return true;
	}
	if (name == "tool") {
		toolbarAction(value);
		return toolId(tool_) == value;
	}
	if (name == "menu") {
		int x = 0;
		int y = 0;
		menuOption_ = value;
		return std::sscanf(menuOption_.c_str(), "%d,%d", &x, &y) == 2 && grid_.inside(x, y);
	}
	if (name != "edit") {
		return PlayerMode::setOption(name, value);
	}
	// STEP:X1,Y1-X2,Y2[:WEIGHT]
	int step = 0;
	int x1 = 0;
	int y1 = 0;
	int x2 = 0;
	int y2 = 0;
	int weight = Grid::WALL;
	std::string text(value);
	int fields = std::sscanf(text.c_str(), "%d:%d,%d-%d,%d:%d", &step, &x1, &y1, &x2, &y2, &weight);
	if (fields < 5 || !algorithm().dynamic || !grid_.inside(x1, y1) || !grid_.inside(x2, y2) || weight < 0 ||
	    weight > Grid::MAX_WEIGHT) {
		return false;
	}
	player_.seek(static_cast<std::size_t>(step));
	Tool tool = tool_;
	int brush = brushWeight_;
	tool_ = weight == Grid::WALL ? Tool::Wall : Tool::Weight;
	brushWeight_ = weight;
	editCell(grid_.index(x1, y1), Drag::Paint);
	editLine(grid_.index(x1, y1), grid_.index(x2, y2), Drag::Paint);
	tool_ = tool;
	brushWeight_ = brush;
	if (canRepair()) {
		repairRun();
	} else {
		restartRun();
	}
	committed_ = grid_;
	return true;
}

void GridMode::seek(std::size_t step) {
	if (view_ == View::Race) {
		race_.seek(static_cast<long long>(step));
	} else {
		PlayerMode::seek(step);
	}
}

void GridMode::playback() {
	if (view_ == View::Race) {
		race_.bar();
	} else {
		PlayerMode::playback();
	}
}

void GridMode::resizeGrid() {
	bool diagonal = grid_.diagonal();
	grid_ = Grid(columns_, rows_);
	grid_.setDiagonal(diagonal);
	restartRun();
}

void GridMode::generate(bool newSeed) {
	if (newSeed) {
		seed_ = Rng(static_cast<std::uint64_t>(seed_) * 7919 + 17).uniform(1, 999'999);
	}
	Grid before = grid_;
	generateMaze(grid_, ALL_MAZES[mazeIndex_], static_cast<std::uint64_t>(seed_));
	if (watchBuild_ && view_ == View::Animation) {
		startBuild(before);
	} else {
		restartRun();
	}
}

std::optional<int> GridMode::cellAt(sf::Vector2f point, sf::FloatRect area) const {
	Layout layout = layoutFor(grid_, area);
	sf::Vector2f local = (point - layout.origin) / layout.cell;
	int x = static_cast<int>(std::floor(local.x));
	int y = static_cast<int>(std::floor(local.y));
	if (!grid_.inside(x, y)) {
		return std::nullopt;
	}
	return grid_.index(x, y);
}

void GridMode::editCell(int cell, Drag drag) {
	switch (drag) {
	case Drag::Start:
		grid_.setStart(cell);
		break;
	case Drag::Goal:
		grid_.setGoal(cell);
		break;
	case Drag::Erase:
		grid_.setWeight(cell, 1);
		break;
	case Drag::Paint:
		if (tool_ == Tool::Wall && agentOn(cell)) {
			return; // never wall in the agent
		}
		grid_.setWeight(cell, tool_ == Tool::Wall ? Grid::WALL : tool_ == Tool::Weight ? brushWeight_ : 1);
		break;
	case Drag::None:
		return;
	}
	lastEditedCell_ = cell;
	runOutdated_ = true; // update() restarts the run, at most every RESTART_INTERVAL while dragging
}

bool GridMode::agentOn(int cell) const {
	const std::vector<int>& group = player_.state().group;
	return algorithm().walks && !building_ && static_cast<size_t>(cell) < group.size() &&
	       group[static_cast<size_t>(cell)] == 1;
}

void GridMode::editLine(int from, int to, Drag drag) {
	// Bresenham's line from `from` to `to`
	int x = grid_.xOf(from);
	int y = grid_.yOf(from);
	int x1 = grid_.xOf(to);
	int y1 = grid_.yOf(to);
	int dx = std::abs(x1 - x);
	int dy = -std::abs(y1 - y);
	int sx = x < x1 ? 1 : -1;
	int sy = y < y1 ? 1 : -1;
	int error = dx + dy;
	while (x != x1 || y != y1) {
		int twice = 2 * error;
		if (twice >= dy) {
			error += dy;
			x += sx;
		}
		if (twice <= dx) {
			error += dx;
			y += sy;
		}
		editCell(grid_.index(x, y), drag);
	}
}

void GridMode::commitEdits(bool force) {
	// A stroke, a slider drag or typing counts as one edit, recorded when it is finished (or right
	// away when forced, before an undo)
	if (drag_ != Drag::None || (!force && ImGui::IsAnyItemActive()) || grid_ == committed_) {
		return;
	}
	history_.record(committed_);
	committed_ = grid_;
}

void GridMode::undoEdit(bool redo) {
	if (drag_ != Drag::None) {
		return;
	}
	commitEdits(true);
	if (redo ? history_.redo(grid_) : history_.undo(grid_)) {
		committed_ = grid_;
		columns_ = grid_.width();
		rows_ = grid_.height();
		gridEdited();
	}
}

void GridMode::rightPress(sf::Vector2f point, int cell) {
	rightPress_.down(point.x, point.y);
	rightCell_ = cell;
}

void GridMode::mouseEvent(const sf::Event& event, sf::Vector2f mouse, sf::FloatRect area) {
	mouse_ = mouse;
	lastArea_ = area;
	if (view_ == View::Race) {
		return; // walls are painted in the Animation view
	}
	if (const auto* pressed = event.getIf<sf::Event::MouseButtonPressed>()) {
		auto cell = cellAt(mouse, area);
		if (!cell || drag_ != Drag::None || rightPress_.active()) {
			return;
		}
		if (pressed->button == sf::Mouse::Button::Right) {
			rightPress(mouse, *cell);
			return;
		}
		if (pressed->button == sf::Mouse::Button::Left) {
			if (*cell == grid_.start() || tool_ == Tool::Start) {
				drag_ = Drag::Start;
			} else if (*cell == grid_.goal() || tool_ == Tool::Goal) {
				drag_ = Drag::Goal;
			} else {
				drag_ = Drag::Paint;
			}
		}
		editCell(*cell, drag_);
	} else if (event.is<sf::Event::MouseMoved>() && rightPress_.active()) {
		auto cell = cellAt(mouse, area);
		if (cell && *cell != rightCell_ && rightPress_.far(mouse.x, mouse.y, scale::px(context_menu::SLOP))) {
			rightPress_.cancel();
			drag_ = Drag::Erase;
			editCell(rightCell_, drag_);
			editLine(rightCell_, *cell, drag_);
		}
	} else if (event.is<sf::Event::MouseMoved>() && drag_ != Drag::None) {
		auto cell = cellAt(mouse, area);
		if (cell && *cell != lastEditedCell_) {
			bool stroke = drag_ == Drag::Paint || drag_ == Drag::Erase;
			if (stroke && lastEditedCell_ >= 0) {
				editLine(lastEditedCell_, *cell, drag_);
			} else {
				editCell(*cell, drag_);
			}
		}
	} else if (event.is<sf::Event::MouseButtonReleased>() || event.is<sf::Event::FocusLost>()) {
		const auto* released = event.getIf<sf::Event::MouseButtonReleased>();
		if (released && released->button == sf::Mouse::Button::Right && rightPress_.up()) {
			openMenu(mouse, rightCell_);
		}
		rightPress_.cancel();
		drag_ = Drag::None;
		lastEditedCell_ = -1;
	}
}

void GridMode::openMenu(sf::Vector2f point, int cell, bool byKey) {
	menuCell_ = cell;
	menu_.open(context_menu::Target::Cell, point, byKey);
}

context_menu::State GridMode::menuState() const {
	context_menu::State state;
	state.canUndo = toolbarLook("undo").enabled;
	state.canRedo = toolbarLook("redo").enabled;
	for (int cell = 0; cell < grid_.nodeCount(); cell++) {
		state.anyWalls = state.anyWalls || grid_.isWall(cell);
		state.anyWeights = state.anyWeights || grid_.weight(cell) > 1;
	}
	// The cell as drawn: an earlier step of a dynamic run, or of a maze being built, may differ from the
	// edited grid
	const Grid shown = shownGrid();
	if (menuCell_ >= 0 && menuCell_ < shown.nodeCount()) {
		state.isStart = menuCell_ == shown.start();
		state.isGoal = menuCell_ == shown.goal();
		state.wall = shown.isWall(menuCell_);
		state.weight = shown.weight(menuCell_);
		state.agent = agentOn(menuCell_);
	}
	return state;
}

void GridMode::menuAction(std::string_view id, int value) {
	const context_menu::State state = menuState();
	if (!context_menu::enabled(id, state)) {
		return;
	}
	if (id == "undo" || id == "redo" || id == "clear_walls" || id == "clear_weights") {
		toolbarAction(id);
		return;
	}
	if (menuCell_ < 0 || menuCell_ >= grid_.nodeCount()) {
		return;
	}
	if (id == "cell_start") {
		editCell(menuCell_, Drag::Start);
	} else if (id == "cell_goal") {
		editCell(menuCell_, Drag::Goal);
	} else if (id == "wall") {
		grid_.setWeight(menuCell_, state.wall ? 1 : Grid::WALL);
		runOutdated_ = true;
	} else if (id == "cell_weight" && value != state.weight) {
		grid_.setWeight(menuCell_, std::max(value, 1));
		runOutdated_ = true;
	}
	lastEditedCell_ = -1;
}

void GridMode::drawMenu(sf::FloatRect area) {
	auto centreOf = [&](int cell) {
		Layout layout = layoutFor(grid_, area);
		return layout.origin + sf::Vector2f{static_cast<float>(grid_.xOf(cell)) + 0.5f,
		                                    static_cast<float>(grid_.yOf(cell)) + 0.5f} *
		                           layout.cell;
	};
	if (!menuOption_.empty()) {
		int x = 0;
		int y = 0;
		if (std::sscanf(std::exchange(menuOption_, {}).c_str(), "%d,%d", &x, &y) == 2 && grid_.inside(x, y)) {
			openMenu(centreOf(grid_.index(x, y)), grid_.index(x, y));
		}
	}
	std::string name;
	if (menu_.target() != context_menu::Target::None) {
		if (menuCell_ >= 0 && menuCell_ < grid_.nodeCount()) {
			name = std::format("({}, {})", grid_.xOf(menuCell_), grid_.yOf(menuCell_));
		} else {
			menu_.close(); // the grid became smaller
		}
	}
	bool open = menu_.target() != context_menu::Target::None;
	if (auto pick = menu_.draw(open ? menuState() : context_menu::State{}, name)) {
		menuAction(pick->id, pick->value);
	}
	// A right press beside the open menu closed it; it also begins the next click or stroke
	auto at = menu_.takePressBeside();
	auto cell = at ? cellAt(*at, area) : std::nullopt;
	if (cell) {
		if (sf::Mouse::isButtonPressed(sf::Mouse::Button::Right)) {
			rightPress(*at, *cell);
		} else {
			openMenu(*at, *cell);
		}
	}
}

void GridMode::switchView(std::string_view to) {
	if (to == view()) {
		return;
	}
	view_ = to == "race" ? View::Race : View::Animation;
	if (view_ == View::Race) {
		player_.pause();
		restartRace();
	}
}

void GridMode::controls() {
	// Animation | Race, as the web app's switch at the top of the controls
	int picked =
	    ui::segmented("show", {"Animation", "Race"}, view_ == View::Race ? 1 : 0,
	                  {"Watch one search step by step, and paint walls and weights",
	                   "2 to 4 searches on the same grid side by side, one cell operation per tick"});
	if (picked >= 0) {
		switchView(picked == 1 ? "race" : "animation");
	}

	if (view_ == View::Race) {
		if (race_.controls()) {
			restartRace();
		}
	} else if (ui::beginSection("Algorithm")) {
		ImGui::SetNextItemWidth(-1.f);
		if (ImGui::BeginCombo("##algorithm", std::string(algorithm().name).c_str(),
		                      ImGuiComboFlags_HeightLarge)) {
			auto all = gridAlgorithms();
			for (int i = 0; i < static_cast<int>(all.size()); i++) {
				const auto& entry = all[static_cast<size_t>(i)];
				if (i == 0 || entry.family != all[static_cast<size_t>(i) - 1].family) {
					ImGui::SeparatorText(std::string(entry.family).c_str());
				}
				if (ImGui::Selectable(std::string(entry.name).c_str(), i == algorithmIndex_)) {
					algorithmIndex_ = i;
					restartRun();
				}
			}
			ImGui::EndCombo();
		}
		if (algorithm().dynamic) {
			ui::note(algorithm().walks
			             ? "Paint walls in the agent's way while it walks: it replans from where it stands."
			             : "Paint walls or weights while it runs: the path repairs itself.",
			         ui::ACCENT);
		}
		if (algorithm().usesHeuristic) {
			// The names are long ("Default (octile / Manhattan)"): the label above a full-width box, as on
			// the web
			ImGui::PushStyleColor(ImGuiCol_Text, ui::MUTED);
			ImGui::TextUnformatted("Heuristic");
			ImGui::PopStyleColor();
			ImGui::SetNextItemWidth(-FLT_MIN);
			if (ImGui::BeginCombo("##heuristic", std::string(heuristicName(heuristic_)).c_str())) {
				for (Heuristic heuristic : ALL_HEURISTICS) {
					if (ImGui::Selectable(std::string(heuristicName(heuristic)).c_str(),
					                      heuristic == heuristic_)) {
						heuristic_ = heuristic;
						restartRun();
					}
				}
				ImGui::EndCombo();
			}
			ImGui::SetItemTooltip("The estimate h of the cost to the goal. Octile, Euclidean, Chebyshev and "
			                      "zero never overestimate;\nManhattan does with diagonal moves (a diagonal "
			                      "step costs 1.4, not 2), so A* may miss the cheapest path.");
		}
		if (algorithm().usesWeight) {
			float weight = static_cast<float>(weightTenths_) / 10.f;
			ui::field("Weight w");
			if (ImGui::SliderFloat("##weight_w", &weight, 1.f, 5.f, "%.1f", ImGuiSliderFlags_AlwaysClamp)) {
				int tenths = 5 * static_cast<int>(std::lround(2.f * weight));
				if (tenths != weightTenths_) {
					weightTenths_ = tenths;
					restartRun();
				}
			}
			ImGui::SetItemTooltip("f = g + w h: w = 1 is A*, larger w heads for the goal more greedily\n"
			                      "(the path costs at most w times the cheapest)");
		}
		ui::endSection();
	}

	if (ui::beginSection("Grid")) {
		ui::field("Columns");
		bool resized = ImGui::SliderInt("##columns", &columns_, 5, 120, "%d", ImGuiSliderFlags_AlwaysClamp);
		ui::field("Rows");
		resized |= ImGui::SliderInt("##rows", &rows_, 5, 80, "%d", ImGuiSliderFlags_AlwaysClamp);
		if (resized) {
			resizeGrid();
		}
		bool diagonal = grid_.diagonal();
		if (ui::checkbox("Diagonal moves", &diagonal)) {
			grid_.setDiagonal(diagonal);
			restartRun();
		}

		if (view_ == View::Race) {
			ui::paragraph(
			    "Walls, weights, start and goal are painted in the Animation view; the race uses that grid.");
		}
		ui::endSection();
	}

	if (ui::beginSection("Maze")) {
		ImGui::SetNextItemWidth(-1.f);
		if (ImGui::BeginCombo("##maze", std::string(mazeName(ALL_MAZES[mazeIndex_])).c_str())) {
			for (int i = 0; i < static_cast<int>(std::size(ALL_MAZES)); i++) {
				if (ImGui::Selectable(std::string(mazeName(ALL_MAZES[i])).c_str(), i == mazeIndex_)) {
					mazeIndex_ = i;
					generate(true);
				}
			}
			ImGui::EndCombo();
		}
		if (ImGui::Button("Generate (R)", ImVec2{-1.f, 0.f})) {
			generate(true);
		}
		buildControls();
		ui::endSection();
	}

	if (view_ != View::Race) {
		if (ui::beginSection("View")) {
			ui::checkbox("Numbers", &showNumbers_);
			ImGui::SetItemTooltip("Weights and distances in the cells (when the cells are big enough)");
			ImGui::SameLine();
			ui::checkbox("Parents", &showTree_);
			ImGui::SetItemTooltip("A line from each reached cell towards the cell it was reached from:\n"
			                      "together they form the search tree, and the path follows them back.");
			ImGui::SameLine();
			ui::checkbox("Recent", &showRecent_);
			ImGui::SetItemTooltip("The cells changed by the last steps glow and fade out");
			motionCheckbox();
			ui::endSection();
		}
	}

	if (ui::beginSection("Colours")) {
		std::vector<std::pair<sf::Color, const char*>> colours{{theme::FRONTIER, "frontier"},
		                                                       {theme::VISITED, "visited"}};
		std::string_view id = algorithm().id;
		if (id == "dead_end_filling") {
			colours = {{theme::VISITED, "filled dead end"}};
		} else if (algorithm().cellGraph) {
			colours = {{theme::PATH, "tree edge"},
			           {theme::FRONTIER, "candidate edge"},
			           {graph_view::REJECTED, "dropped edge"},
			           {graph_view::groupColor(0), "component colours"}};
		}
		if (id == "beam") {
			colours.push_back({theme::SCANNED, "dropped from the beam"});
		}
		if (id == "bidirectional_bfs" || id == "bidijkstra" || id == "bidirectional_astar") {
			colours.push_back({theme::FRONTIER_B, "frontier (goal side)"});
			colours.push_back({theme::VISITED_B, "visited (goal side)"});
		}
		if (algorithm().id == "jps") {
			colours.push_back({theme::SCANNED, "scanned by a jump"});
		}
		if (algorithm().dynamic) {
			colours.push_back({theme::START, "g > rhs (frame)"});
			colours.push_back({theme::SWAP, "g < rhs (frame)"});
		}
		if (algorithm().walks) {
			colours.push_back({theme::PIVOT, "agent, walked"});
		}
		if (!algorithm().cellGraph) {
			colours.push_back({theme::PATH, "path"});
		}
		colours.push_back({theme::CELL_HEAVY, "weight 9"});
		colours.push_back({theme::START, "start"});
		colours.push_back({theme::GOAL, "goal"});
		if (building_) {
			colours = buildLegend();
		}
		if (ImGui::BeginTable("legend", 2)) {
			for (const auto& [color, label] : colours) {
				ImGui::TableNextColumn();
				ui::legend(color, label);
			}
			ImGui::EndTable();
		}
		ui::endSection();
	}
}

std::string GridMode::formatDistance(long long distance) const {
	if (distance >= INF_DISTANCE) {
		return "inf";
	}
	if (algorithm().ignoresWeights && !algorithm().gridOnly) {
		return std::to_string(distance);
	}
	return std::format("{:.1f}", static_cast<double>(distance) / 10.0);
}

std::string GridMode::cellName(int cell) const {
	return std::format("({}, {})", runGrid_->xOf(cell), runGrid_->yOf(cell));
}

std::string GridMode::numbersFor(int cell, long long distance) const {
	const PathAlgorithm& algo = algorithm();
	if (algo.dynamic) {
		const std::vector<long long>& label = player_.state().label;
		long long rhs =
		    static_cast<size_t>(cell) < label.size() ? label[static_cast<size_t>(cell)] : INF_DISTANCE;
		return std::format("g = {}   rhs = {}", formatDistance(distance), formatDistance(rhs));
	}
	if (algo.ignoresWeights && !algo.gridOnly) {
		return std::format("steps = {}", distance);
	}
	if (!algo.usesHeuristic) {
		return std::format("{} = {}", algo.cellGraph ? "key" : "dist", formatDistance(distance));
	}
	// The goal side of bidirectional A* estimates the way back to the start
	NodeMark mark = player_.state().marks.size() > static_cast<size_t>(cell)
	                    ? player_.state().marks[static_cast<size_t>(cell)]
	                    : NodeMark::Unseen;
	bool backward = mark == NodeMark::FrontierB || mark == NodeMark::VisitedB;
	long long h =
	    backward ? estimate(*problem_, runGrid_->start(), cell) : estimate(*problem_, cell, runGrid_->goal());
	if (algo.usesWeight) {
		return std::format("g = {}   h = {}   f = g + {:.1f} h = {:.1f}", formatDistance(distance),
		                   formatDistance(h), weightTenths_ / 10.0,
		                   static_cast<double>(10 * distance + weightTenths_ * h) / 100.0);
	}
	return std::format("g = {}   h = {}   f = {}", formatDistance(distance), formatDistance(h),
	                   formatDistance(distance + h));
}

long long GridMode::pathCost() const {
	const std::vector<int>& path = tracer_->path();
	if (algorithm().anyAngle) {
		return anyAnglePathCost(*runGrid_, path);
	}
	long long cost = 0;
	std::vector<Arc> arcs;
	const Grid grid = algorithm().dynamic ? gridAt(player_.cursor()) : *runGrid_;
	for (size_t i = 1; i < path.size(); i++) {
		grid.neighbors(path[i - 1], arcs);
		auto it = std::ranges::find(arcs, path[i], &Arc::to);
		cost += it == arcs.end() ? 0 : it->cost;
	}
	return cost;
}

Caption GridMode::captionFor(const Event* event) const {
	const sf::Color muted = theme::MUTED;
	if (building_) {
		return buildCaption(event);
	}
	if (!event) {
		return {{"Press "},
		        {"Play", theme::PATH},
		        {" (Space) or step with "},
		        {"→", theme::PATH},
		        {std::format("   ·   {}", toolbar::gridHint(toolId(tool_))), muted}};
	}
	if (player_.atEnd()) {
		const std::vector<int>& path = tracer_->path();
		const std::vector<std::string>& messages = tracer_->messages();
		if (algorithm().cellGraph && !messages.empty()) {
			return {{messages.back(), theme::PATH}};
		}
		if (path.empty()) {
			// Why: no path at all, or the beam lost it, or the wall follower went in circles
			return {
			    {messages.empty() ? "No path: the goal cannot be reached" : messages.back(), theme::GOAL}};
		}
		if (algorithm().walks && algorithm().dynamic) {
			return {{"Arrived at the goal: ", theme::PATH},
			        {std::format("{} moves, cost {:.1f}", path.size() - 1,
			                     static_cast<double>(pathCost()) / 10.0)},
			        {std::format("   ·   {} cells expanded", player_.state().visited), muted}};
		}
		return {
		    {"Path found: ", theme::PATH},
		    {std::format("{} steps, cost {:.1f}", path.size() - 1, static_cast<double>(pathCost()) / 10.0)},
		    {std::format("   ·   {} cells visited", player_.state().visited), muted}};
	}
	if (algorithm().dynamic) {
		return dynamicCaption(*event);
	}
	if (algorithm().cellGraph) {
		return cellGraphCaption(*event);
	}
	switch (event->type) {
	case EventType::Reach: {
		auto mark = static_cast<NodeMark>(event->flags >> 4);
		sf::Color color = mark == NodeMark::FrontierB ? theme::FRONTIER_B : theme::FRONTIER;
		if (event->b < 0) {
			return {{"Start the search at "},
			        {cellName(event->a), mark == NodeMark::FrontierB ? theme::GOAL : theme::START}};
		}
		bool improved = event->old < INF_DISTANCE;
		if (algorithm().walks) {
			return {{"The agent walks into "},
			        {cellName(event->a), color},
			        {" for the first time"},
			        {"     " + numbersFor(event->a, event->value), muted}};
		}
		if (algorithm().anyAngle && event->line == 5) {
			return {{improved ? "Cheaper straight line to " : "Straight line to "},
			        {cellName(event->a), color},
			        {" from "},
			        {cellName(event->b)},
			        {" (it sees the parent)"},
			        {"     " + numbersFor(event->a, event->value), muted}};
		}
		return {{improved ? "Cheaper way to " : "Reach "},
		        {cellName(event->a), color},
		        {" from "},
		        {cellName(event->b)},
		        {"     " + numbersFor(event->a, event->value), muted}};
	}
	case EventType::Mark: {
		int cell = event->a;
		const GraphState& state = player_.state();
		switch (static_cast<NodeMark>(event->value)) {
		case NodeMark::Visited:
		case NodeMark::VisitedB:
			if (algorithm().id == "dead_end_filling") {
				return {{"Fill the dead end "}, {cellName(cell), theme::VISITED}};
			}
			return {{"Visit "},
			        {cellName(cell), event->value == static_cast<long long>(NodeMark::Visited)
			                             ? theme::VISITED
			                             : theme::VISITED_B},
			        {"     " + numbersFor(cell, state.distance[static_cast<size_t>(cell)]), muted}};
		case NodeMark::Path:
			return {{"Path goes through "}, {cellName(cell), theme::PATH}};
		case NodeMark::Scanned:
			if (algorithm().id == "beam") {
				return {{"Drop "}, {cellName(cell), theme::SCANNED}, {" from the beam for good"}};
			}
			return {{"Jump scan passes "}, {cellName(cell), theme::SCANNED}};
		case NodeMark::Unseen:
			return {{"New iteration: forget "}, {cellName(cell)}};
		default:
			return {{"Mark "}, {cellName(cell)}};
		}
	}
	case EventType::Call:
	case EventType::Return:
		return callCaption(*event);
	case EventType::Message:
		return {{tracer_->messages()[static_cast<size_t>(event->a)]}};
	case EventType::NodeGroup:
		// The wall followers' agent
		if (event->value == 1) {
			return {{event->line == 0 ? "The agent starts at " : "The agent moves to "},
			        {cellName(event->a), theme::PIVOT},
			        {"     " + numbersFor(event->a, player_.state().distance[static_cast<size_t>(event->a)]),
			         theme::MUTED}};
		}
		return {{"The agent leaves "}, {cellName(event->a)}};
	default:
		return {};
	}
}

std::string GridMode::edgeName(int edge) const {
	const GridEdge& e = cellGraph_->edge(edge);
	return std::format("{} - {}", cellName(e.a), cellName(e.b));
}

Caption GridMode::cellGraphCaption(const Event& event) const {
	const sf::Color muted = theme::MUTED;
	bool components = algorithm().id == "grid_components";
	switch (event.type) {
	case EventType::EdgeMark: {
		std::string weight = std::format("     weight {}", formatDistance(cellGraph_->edge(event.a).weight));
		switch (static_cast<EdgeMark>(event.value)) {
		case EdgeMark::Candidate:
			return {{"Candidate edge "}, {edgeName(event.a), theme::FRONTIER}, {weight, muted}};
		case EdgeMark::Tree:
			return {{"Edge "},
			        {edgeName(event.a), theme::PATH},
			        {components ? " leads the fill to a new cell" : " joins the tree"},
			        {weight, muted}};
		case EdgeMark::Rejected:
			return {{"Drop edge "},
			        {edgeName(event.a), graph_view::REJECTED},
			        {": its ends are already connected (it would close a cycle)"},
			        {weight, muted}};
		default:
			return {{"Edge "}, {edgeName(event.a)}};
		}
	}
	case EventType::Reach:
		if (event.b < 0) {
			return {{"Start a tree at "}, {cellName(event.a), theme::START}};
		}
		return {{"Add "},
		        {cellName(event.a), theme::VISITED},
		        {" to the tree, from "},
		        {cellName(event.b)},
		        {"     key = " + formatDistance(event.value), muted}};
	case EventType::NodeGroup:
		if (components) {
			return {{cellName(event.a), graph_view::groupColor(static_cast<int>(event.value))},
			        {std::format(" belongs to component {}", event.value + 1)}};
		}
		return {{cellName(event.a), graph_view::groupColor(static_cast<int>(event.value))},
		        {" joins the component of "},
		        {cellName(static_cast<int>(event.value))}};
	case EventType::Mark:
		if (event.value == static_cast<long long>(NodeMark::Frontier)) {
			return {{"Queue "}, {cellName(event.a), theme::FRONTIER}};
		}
		return {{"Fill on from "}, {cellName(event.a), theme::VISITED}};
	case EventType::Message:
		return {{tracer_->messages()[static_cast<size_t>(event.a)]}};
	default:
		return {};
	}
}

// LPA* and D* Lite: g, rhs and the queue in words. The pseudocode of both ends with update(), whose
// last line queues or dequeues a cell; the queue is popped on line 3.
Caption GridMode::dynamicCaption(const Event& event) const {
	const sf::Color muted = theme::MUTED;
	const GraphState& state = player_.state();
	int cell = event.a;
	auto numbers = [&] { return "     " + numbersFor(cell, state.distance[static_cast<size_t>(cell)]); };
	int queueLine = static_cast<int>(algorithm().pseudocode.size()) - 1;
	switch (event.type) {
	case EventType::Reach: {
		auto mark = static_cast<NodeMark>(event.flags >> 4);
		if (event.line == 0) {
			return {{"Start the search at "},
			        {cellName(cell), algorithm().walks ? theme::GOAL : theme::START},
			        {": rhs = 0, so it is inconsistent and queued", muted}};
		}
		if (mark == NodeMark::Path) {
			return {{"Path goes through "}, {cellName(cell), theme::PATH}};
		}
		if (event.value >= INF_DISTANCE) {
			return {{"Raise "},
			        {cellName(cell), theme::SWAP},
			        {": its way got more expensive, so g = inf and it looks again"},
			        {numbers(), muted}};
		}
		return {{"Settle "}, {cellName(cell), theme::VISITED}, {": g = rhs"}, {numbers(), muted}};
	}
	case EventType::Mark:
		switch (static_cast<NodeMark>(event.value)) {
		case NodeMark::Visited:
			if (event.line == 2) {
				long long g = state.distance[static_cast<size_t>(cell)];
				long long rhs = state.label[static_cast<size_t>(cell)];
				return {{"Expand "},
				        {cellName(cell), theme::VISITED},
				        {g > rhs ? ": g > rhs, a cheaper way was found" : ": g < rhs, it got more expensive"},
				        {numbers(), muted}};
			}
			break;
		case NodeMark::Frontier:
			return {{"Queue "},
			        {cellName(cell), theme::FRONTIER},
			        {": g != rhs, inconsistent"},
			        {numbers(), muted}};
		case NodeMark::Path:
			return {{"Path goes through "}, {cellName(cell), theme::PATH}};
		default:
			break;
		}
		if (event.line == queueLine) {
			return {{"Out of the queue: "},
			        {cellName(cell)},
			        {" is consistent again (g = rhs)"},
			        {numbers(), muted}};
		}
		return {{"No longer on the path: "}, {cellName(cell)}};
	case EventType::NodeLabel:
		return {{"rhs"},
		        {cellName(cell), theme::FRONTIER},
		        {std::format(" = {}", formatDistance(event.value))},
		        {std::format("   (was {}): the best neighbour's g plus the move", formatDistance(event.old)),
		         muted}};
	case EventType::NodeGroup:
		if (event.value == 1) {
			return {{event.line == 0 ? "The agent starts at " : "The agent moves to "},
			        {cellName(cell), theme::PIVOT},
			        {numbers(), muted}};
		}
		return {{"The agent leaves "}, {cellName(cell)}};
	case EventType::Message:
		return {{tracer_->messages()[static_cast<size_t>(event.a)]}};
	default:
		return {};
	}
}

// Quiz questions: which cell is expanded next (and where D* Lite's agent moves)
std::string GridMode::describe(const Event& event) const {
	if (building_) {
		return {}; // no quiz on a maze being built
	}
	if (algorithm().dynamic) {
		if (event.type == EventType::Mark && event.value == static_cast<long long>(NodeMark::Visited) &&
		    event.line == 2) {
			return "expand " + cellName(event.a);
		}
		if (event.type == EventType::NodeGroup && event.value == 1 && event.line > 0) {
			return "the agent moves to " + cellName(event.a);
		}
		return {};
	}
	if (algorithm().cellGraph) {
		if (event.type == EventType::EdgeMark && event.value == static_cast<long long>(EdgeMark::Tree)) {
			return "add the edge " + edgeName(event.a);
		}
		return {};
	}
	if (algorithm().walks) {
		if (event.type == EventType::NodeGroup && event.value == 1 && event.line > 0) {
			return "the agent moves to " + cellName(event.a);
		}
		return {};
	}
	if (event.type == EventType::Mark && (event.value == static_cast<long long>(NodeMark::Visited) ||
	                                      event.value == static_cast<long long>(NodeMark::VisitedB))) {
		return (algorithm().id == "dead_end_filling" ? "fill " : "expand ") + cellName(event.a);
	}
	return {};
}

void GridMode::info() {
	if (view_ == View::Race) {
		race_.info();
		return;
	}
	if (building_) {
		buildInfo();
		return;
	}
	const PathAlgorithm& algo = algorithm();
	ui::title(algo.name, algo.family);
	ui::paragraph(algo.description);
	if (algo.ignoresWeights && !runGrid_->uniform()) {
		ui::note("This grid has weights; this algorithm ignores them.");
	}

	const GraphState& state = player_.state();
	std::vector<std::pair<std::string, std::string>> counters{
	    {"cells visited", std::to_string(state.visited)},
	    {"cells reached", std::to_string(state.reached)},
	};
	if (algo.cellGraph) {
		counters = {{"tree edges", std::to_string(state.accepted)},
		            {"cell graph",
		             std::format("{} cells, {} edges", cellGraph_->openCells(), cellGraph_->edgeCount())}};
	}
	if (algo.dynamic) {
		auto made =
		    std::ranges::count_if(changes_, [&](const CostChange& c) { return c.at <= player_.cursor(); });
		counters.push_back({"cost changes", std::to_string(made)});
	}
	const std::vector<int>& path = tracer_->path();
	if (player_.atEnd() && !path.empty()) {
		counters.push_back(
		    {algo.walks && algo.dynamic ? "moves" : "path steps", std::to_string(path.size() - 1)});
		counters.push_back({"path cost", std::format("{:.1f}", static_cast<double>(pathCost()) / 10.0)});
	}
	progressSections(std::move(counters));
	quizSection();
	if (ui::beginSection("Complexity")) {
		ui::chips({{"Time", std::string(algo.time)}, {"Memory", std::string(algo.space)}});
		ui::paragraph(std::format("Finds {}.", optimalityText(algo)));
		ui::endSection();
	}
}

void GridMode::update(double seconds) {
	if (view_ == View::Race) {
		race_.update(seconds);
		return;
	}
	sinceRestart_ += seconds;
	if (runOutdated_ && (drag_ == Drag::None || sinceRestart_ >= RESTART_INTERVAL)) {
		if (canRepair()) {
			repairRun();
		} else {
			restartRun();
		}
	}
	commitEdits();
	updatePlayer(seconds);
	if (building_ && player_.atEnd()) {
		restartRun(); // the maze is built: the search starts on it
	}
}

bool GridMode::keyPressed(const sf::Event::KeyPressed& key) {
	if (menu_.keyPressed(key)) {
		return true; // the open menu's own keys
	}
	if (int action = ui::undoRedoKey(key)) {
		undoEdit(action > 0);
		return true;
	}
	if (key.code == sf::Keyboard::Key::R && drag_ == Drag::None) {
		generate(true);
		return true;
	}
	using Key = sf::Keyboard::Key;
	bool plain = !key.control && !key.alt && !key.system;
	if (key.code == Key::D && plain && drag_ == Drag::None) {
		grid_.setDiagonal(!grid_.diagonal());
		restartRun();
		return true;
	}
	if (view_ == View::Race) {
		return race_.keyPressed(key);
	}
	if (context_menu::opensMenu(key) && drag_ == Drag::None) {
		// The cell under the mouse, else the start
		auto cell = cellAt(mouse_, lastArea_);
		Layout layout = layoutFor(grid_, lastArea_);
		int start = grid_.start();
		sf::Vector2f corner{static_cast<float>(grid_.xOf(start) + 1),
		                    static_cast<float>(grid_.yOf(start) + 1)};
		openMenu(cell ? mouse_ : layout.origin + corner * layout.cell, cell.value_or(start), true);
		return true;
	}
	if (const toolbar::Item* item = ui::toolbarKey(toolbarItems(), key)) {
		if (drag_ == Drag::None) { // a stroke ends with the tool it began with
			toolbarAction(item->id);
		}
		return true;
	}
	if (key.code == Key::Escape && drag_ == Drag::None) {
		tool_ = Tool::Wall;
		return true;
	}
	// 1 to 9: paint this weight (the quiz takes 1 to 4 while it waits)
	if (key.code >= Key::Num1 && key.code <= Key::Num9 && plain && drag_ == Drag::None &&
	    !player_.waitingAtGate()) {
		brushWeight_ = static_cast<int>(key.code) - static_cast<int>(Key::Num0);
		tool_ = Tool::Weight;
		return true;
	}
	return playbackKey(key);
}

std::string_view GridMode::toolId(Tool tool) {
	constexpr std::string_view IDS[] = {"wall", "erase", "weight", "start", "goal"};
	return IDS[static_cast<std::size_t>(tool)];
}

std::span<const toolbar::Item> GridMode::toolbarItems() const {
	return view_ == View::Race ? std::span<const toolbar::Item>{} : toolbar::gridItems();
}

ToolbarLook GridMode::toolbarLook(std::string_view id) const {
	ToolbarLook look;
	look.active = id == toolId(tool_);
	if (id == "undo") {
		look.enabled = history_.canUndo() || !(grid_ == committed_);
	} else if (id == "redo") {
		look.enabled = history_.canRedo();
	} else if (id == "brush") {
		look.shown = tool_ == Tool::Weight;
	}
	return look;
}

void GridMode::toolbarAction(std::string_view id) {
	for (Tool tool : {Tool::Wall, Tool::Erase, Tool::Weight, Tool::Start, Tool::Goal}) {
		if (id == toolId(tool)) {
			tool_ = tool;
			return;
		}
	}
	if (id == "undo" || id == "redo") {
		undoEdit(id == "redo");
	} else if (id == "clear_walls") {
		grid_.clearWalls();
		gridEdited();
	} else if (id == "clear_weights") {
		grid_.clearWeights();
		gridEdited();
	}
}

void GridMode::draw(sf::RenderTarget& target, sf::FloatRect area) {
	lastArea_ = area;
	if (view_ == View::Race) {
		menu_.hide();
		race_.draw(target, area);
		return;
	}
	drawMenu(area);
	// Walls, weights, start and goal as the run sees them at this step (or as edited), the rest from the run
	const Grid shown = shownGrid();
	const Grid& grid = shown;
	const GraphState& state = player_.state();
	Layout layout = layoutFor(grid, area);
	float gap = layout.cell >= 8.f ? 1.f : 0.f;
	caption::draw(area, captionFor(player_.current()));
	syncMotion();
	double now = motion_.time();
	// Pulses and marching dashes: for a while after each change (see StepClock::liveliness())
	auto live = static_cast<float>(motion_.liveliness());
	double liveTime = motion_.liveTime();

	auto rectOf = [&](int cell, float inset) {
		sf::Vector2f corner = layout.origin + sf::Vector2f{static_cast<float>(grid.xOf(cell)),
		                                                   static_cast<float>(grid.yOf(cell))} *
		                                          layout.cell;
		return sf::FloatRect{corner + sf::Vector2f{inset, inset},
		                     {layout.cell - gap - 2 * inset, layout.cell - gap - 2 * inset}};
	};
	auto centerOf = [&](int cell) {
		sf::FloatRect rect = rectOf(cell, 0.f);
		return rect.position + rect.size / 2.f;
	};
	auto colorOf = [&](int cell, NodeMark mark) {
		return building_ ? buildCellColor(grid, cell, mark) : cellColor(grid, cell, mark);
	};

	// Cells whose mark changed by a step fade from the colour they had; a jump puts all at rest
	auto n = static_cast<std::size_t>(grid.nodeCount());
	if (shownMarks_.size() != n || state.marks.size() != n || fadeEpoch_ != motion_.epoch()) {
		shownMarks_ = state.marks;
		shownMarks_.resize(n, NodeMark::Unseen);
		fadeFrom_.assign(n, sf::Color::Transparent);
		fadeStart_.assign(n, -1e9);
		ripples_.clear();
		fadeEpoch_ = motion_.epoch();
		// A screenshot of a step half-way: the cell of the step is caught in the middle of its fade
		const Event* current = player_.current();
		if (motion_.holding() && current && current->a >= 0 && static_cast<std::size_t>(current->a) < n &&
		    (current->type == EventType::Mark || current->type == EventType::Reach)) {
			auto before = static_cast<NodeMark>(current->type == EventType::Mark ? current->old
			                                                                     : (current->flags & 0x0F));
			fadeLength_ = CELL_FADE;
			fadeFrom_[static_cast<size_t>(current->a)] = colorOf(current->a, before);
			fadeStart_[static_cast<size_t>(current->a)] = now - motion_.progress() * CELL_FADE;
			NodeMark mark = state.marks[static_cast<size_t>(current->a)];
			if (mark == NodeMark::Visited || mark == NodeMark::VisitedB) {
				ripples_.push_back({current->a, now - motion_.progress() * RIPPLE,
				                    mark == NodeMark::Visited ? theme::VISITED : theme::VISITED_B});
			}
		}
	} else {
		for (std::size_t c = 0; c < n; c++) {
			NodeMark mark = state.marks[c];
			if (mark == shownMarks_[c]) {
				continue;
			}
			// From the colour shown now (perhaps mid-way through an earlier fade)
			auto cell = static_cast<int>(c);
			double t = fadeLength_ > 0.0 ? (now - fadeStart_[c]) / fadeLength_ : 1.0;
			sf::Color shown = colorOf(cell, shownMarks_[c]);
			if (t < 1.0 && fadeFrom_[c].a > 0) {
				shown = motion::mix(fadeFrom_[c], shown, motion::easeOut(static_cast<float>(t)));
			}
			fadeFrom_[c] = shown;
			fadeStart_[c] = now;
			shownMarks_[c] = mark;
			if (mark == NodeMark::Visited || mark == NodeMark::VisitedB) {
				ripples_.push_back(
				    {cell, now, mark == NodeMark::Visited ? theme::VISITED : theme::VISITED_B});
			}
		}
		if (motion_.animating()) {
			fadeLength_ = CELL_FADE * motion_.strength();
		}
	}

	sf::VertexArray cells(sf::PrimitiveType::Triangles);
	for (int cell = 0; cell < grid.nodeCount(); cell++) {
		NodeMark mark = state.marks[static_cast<size_t>(cell)];
		sf::Color color = colorOf(cell, mark);
		float inset = 0.f;
		double t = fadeLength_ > 0.0 ? (now - fadeStart_[static_cast<size_t>(cell)]) / fadeLength_ : 1.0;
		if (t < 1.0 && fadeFrom_[static_cast<size_t>(cell)].a > 0 && !grid.isWall(cell)) {
			auto tf = static_cast<float>(std::max(0.0, t));
			float e = motion::easeOut(tf);
			color = motion::mix(fadeFrom_[static_cast<size_t>(cell)], color, e);
			// A small pop: the cell shrinks and springs back
			if (mark != NodeMark::Unseen) {
				inset = layout.cell * 0.22f * (1.f - e) *
				        std::sin(std::numbers::pi_v<float> * std::min(1.f, tf * 1.2f));
			}
		}
		// Spanning trees and components on the cell graph: the component colours
		if (algorithm().cellGraph && !building_ && !grid.isWall(cell) &&
		    static_cast<size_t>(cell) < state.group.size() && state.group[static_cast<size_t>(cell)] >= 0) {
			color = mix(color, graph_view::groupColor(state.group[static_cast<size_t>(cell)]), 0.5f);
		}
		motion::addRect(cells, rectOf(cell, inset), color);
		if (theme::patterns() && !grid.isWall(cell)) {
			patterns::addRect(cells, rectOf(cell, inset), markColour(mark), color);
		}
	}

	// The cells changed by the last steps glow, the newest brightest
	if (showRecent_) {
		constexpr std::size_t RECENT = 40;
		std::vector<std::uint8_t> glow(static_cast<size_t>(grid.nodeCount()), 0);
		const auto& history = player_.history();
		std::size_t cursor = player_.cursor();
		for (std::size_t age = 0; age < RECENT && age < cursor; age++) {
			const Event& event = history[cursor - 1 - age];
			if ((event.type == EventType::Reach || event.type == EventType::Mark ||
			     event.type == EventType::CellWeight) &&
			    event.a >= 0) {
				auto alpha = static_cast<std::uint8_t>(160 * (RECENT - age) / RECENT);
				auto& g = glow[static_cast<size_t>(event.a)];
				g = std::max(g, alpha);
			}
		}
		for (int cell = 0; cell < grid.nodeCount(); cell++) {
			if (auto alpha = glow[static_cast<size_t>(cell)]) {
				motion::addRect(cells, rectOf(cell, 0.f), theme::ink(alpha));
			}
		}
	}

	// Ripples around freshly expanded cells
	std::erase_if(ripples_, [&](const Ripple& r) { return now - r.at >= RIPPLE || now < r.at; });
	for (const Ripple& ripple : ripples_) {
		auto t = static_cast<float>((now - ripple.at) / RIPPLE);
		motion::addRing(cells, centerOf(ripple.cell), layout.cell * (0.4f + 1.1f * t),
		                std::max(1.f, layout.cell * 0.08f), motion::faded(ripple.color, 0.55f * (1.f - t)),
		                20);
	}

	// Start and goal, each with a slowly breathing halo
	float inset = std::max(1.f, layout.cell * 0.18f);
	for (auto [cell, color, phase] : {std::tuple{grid.start(), theme::START, 0.0},
	                                  std::tuple{grid.goal(), theme::GOAL, std::numbers::pi}}) {
		if (live > 0.f) {
			auto pulse = static_cast<float>(0.5 + 0.5 * std::sin(liveTime / 0.42 + phase));
			motion::addDisc(cells, centerOf(cell), layout.cell * (0.62f + 0.18f * pulse),
			                motion::faded(color, 0.25f * pulse * live));
		}
		motion::addRect(cells, rectOf(cell, inset), color);
		patterns::addRect(cells, rectOf(cell, inset), color, color);
	}
	target.draw(cells);

	// Parent lines: from each reached cell towards the cell it was reached from (part of the way for
	// neighbours, the whole way for jump points far apart)
	if (showTree_ && layout.cell >= 8.f && !algorithm().cellGraph) {
		sf::VertexArray lines(sf::PrimitiveType::Lines);
		const sf::Color treeColor = theme::ink(110);
		for (int cell = 0; cell < grid.nodeCount(); cell++) {
			NodeMark mark = state.marks[static_cast<size_t>(cell)];
			int parent = state.parent[static_cast<size_t>(cell)];
			if (parent < 0 || mark == NodeMark::Unseen || mark == NodeMark::Scanned) {
				continue;
			}
			sf::Vector2f from = centerOf(cell);
			sf::Vector2f to = centerOf(parent);
			bool neighbour = std::abs(grid.xOf(cell) - grid.xOf(parent)) <= 1 &&
			                 std::abs(grid.yOf(cell) - grid.yOf(parent)) <= 1;
			sf::Vector2f end = neighbour ? from + (to - from) * 0.55f : to;
			lines.append(sf::Vertex{from, treeColor});
			lines.append(sf::Vertex{end, treeColor});
		}
		target.draw(lines);
	}
	// The cell graph's marked edges between cell centres: tree edges bold, candidates thin, dropped faint
	if (cellGraph_ && state.edgeMarks.size() == static_cast<size_t>(cellGraph_->edgeCount())) {
		sf::VertexArray edges(sf::PrimitiveType::Triangles);
		for (int e = 0; e < cellGraph_->edgeCount(); e++) {
			auto mark = state.edgeMarks[static_cast<size_t>(e)];
			if (mark == EdgeMark::None) {
				continue;
			}
			const GridEdge& edge = cellGraph_->edge(e);
			sf::Color color = mark == EdgeMark::Tree        ? theme::PATH
			                  : mark == EdgeMark::Candidate ? theme::FRONTIER
			                                                : graph_view::REJECTED;
			float width = std::max(1.f, layout.cell * (mark == EdgeMark::Tree ? 0.2f : 0.08f));
			// With patterns on, candidate edges are dashed and dropped ones dotted
			theme::Stroke stroke = theme::strokeOf(color);
			if (stroke == theme::Stroke::Solid || layout.cell < 8.f) {
				motion::addLine(edges, centerOf(edge.a), centerOf(edge.b), width, color);
			} else {
				float dot = std::max(width, 2.f);
				bool dashed = stroke == theme::Stroke::Dashed;
				motion::addDashes(
				    edges, centerOf(edge.a), centerOf(edge.b), 0.f, dashed ? layout.cell * 0.22f : dot,
				    dashed ? layout.cell * 0.14f : dot * 1.6f, 0.f, dashed ? width : dot, color);
			}
		}
		target.draw(edges);
	}

	// Dynamic runs: inconsistent cells (g != rhs, waiting in the queue) get a frame, green where a cheaper
	// way was found (g > rhs), red where the way got more expensive (g < rhs)
	if (algorithm().dynamic && !building_ && layout.cell >= 4.f) {
		sf::VertexArray frames(sf::PrimitiveType::Triangles);
		float width = std::max(1.f, layout.cell * 0.12f);
		for (int cell = 0; cell < grid.nodeCount(); cell++) {
			long long g = state.distance[static_cast<size_t>(cell)];
			long long rhs = state.label[static_cast<size_t>(cell)];
			if (g == rhs || state.marks[static_cast<size_t>(cell)] != NodeMark::Frontier) {
				continue;
			}
			motion::addFrame(frames, rectOf(cell, 0.f), width, g > rhs ? theme::START : theme::SWAP);
		}
		target.draw(frames);
	}

	// The path as a glowing line through the cells marked so far; at the end dashes march along it
	std::vector<std::pair<int, int>> links = pathLinks();
	if (!links.empty()) {
		sf::VertexArray line(sf::PrimitiveType::Triangles);
		float thickness = std::max(2.f, layout.cell * 0.22f);
		auto segment = [&](sf::Vector2f a, sf::Vector2f b, float width, sf::Color color) {
			sf::Vector2f d = b - a;
			float length = std::hypot(d.x, d.y);
			if (length <= 0.f) {
				return;
			}
			sf::Vector2f extend = d / length * (width / 2.f); // round-ish joints
			motion::addLine(line, a - extend, b + extend, width, color);
		};
		std::vector<std::pair<sf::Vector2f, sf::Vector2f>> segments;
		for (auto [from, to] : links) {
			segments.emplace_back(centerOf(from), centerOf(to));
		}
		if (motion_.enabled()) {
			for (auto [width, alpha] : {std::pair{3.f, 0.12f}, std::pair{2.f, 0.22f}}) {
				for (const auto& [a, b] : segments) {
					segment(a, b, thickness * width, motion::faded(theme::PATH, alpha));
				}
			}
		}
		for (const auto& [a, b] : segments) {
			segment(a, b, thickness, theme::PATH);
		}
		if (motion_.enabled() && player_.atEnd() && layout.cell >= 6.f) {
			float along = 0.f;
			auto offset = static_cast<float>(liveTime * layout.cell * 1.6);
			for (const auto& [a, b] : segments) {
				motion::addDashes(line, a, b, along, layout.cell * 0.35f, layout.cell * 0.65f, offset,
				                  std::max(1.f, layout.cell * 0.08f), theme::ink(190));
				along += std::hypot(b.x - a.x, b.y - a.y);
			}
		}
		target.draw(line);
	}

	// D* Lite: the cells the agent walked (dots) and the agent
	if (algorithm().walks && !building_) {
		sf::VertexArray agent(sf::PrimitiveType::Triangles);
		for (int cell = 0; cell < grid.nodeCount(); cell++) {
			int group = state.group[static_cast<size_t>(cell)];
			if (group == 0) {
				motion::addDisc(agent, centerOf(cell), std::max(1.5f, layout.cell * 0.16f),
				                motion::faded(theme::PIVOT, 0.85f));
			} else if (group == 1) {
				motion::addDisc(agent, centerOf(cell), std::max(3.f, layout.cell * 0.42f), theme::ink(255));
				motion::addDisc(agent, centerOf(cell), std::max(2.f, layout.cell * 0.34f), theme::PIVOT);
			}
		}
		target.draw(agent);
	}

	// The cell of the current step pulses; a reached cell shows where it was reached from
	if (const Event* current = player_.current();
	    current && current->a >= 0 && current->type != EventType::Message) {
		sf::VertexArray marker(sf::PrimitiveType::Triangles);
		// 0..1, resting at 1
		float pulse = 1.f - live * static_cast<float>(0.5 - 0.5 * std::sin(liveTime / 0.13));
		if (current->type == EventType::Reach && current->b >= 0 && current->b != current->a) {
			motion::addLine(marker, centerOf(current->b), centerOf(current->a),
			                std::max(1.5f, layout.cell * 0.12f), theme::ink(200));
		}
		sf::Vector2f center = centerOf(current->a);
		float half = (layout.cell - gap) * (0.5f + 0.08f * (1.f - pulse));
		motion::addFrame(marker, {center - sf::Vector2f{half, half}, {2 * half, 2 * half}},
		                 std::max(1.f, layout.cell * 0.1f),
		                 motion::faded(theme::CURRENT, 0.55f + 0.45f * pulse));
		target.draw(marker);
	}

	// The cell of the call stack row under the mouse
	if (hoveredFrame_ >= 0 && static_cast<size_t>(hoveredFrame_) < state.frames.size()) {
		sf::FloatRect rect = rectOf(state.frames[static_cast<size_t>(hoveredFrame_)].args[0], 0.f);
		sf::RectangleShape outline(rect.size);
		outline.setPosition(rect.position);
		outline.setFillColor(sf::Color::Transparent);
		outline.setOutlineColor(theme::CALL_HOVER);
		outline.setOutlineThickness(-std::max(2.f, layout.cell * 0.18f));
		target.draw(outline);
	}

	// Weights and distances as text (drawn by ImGui on top of the SFML drawing)
	if (!showNumbers_ || layout.cell < scale::px(18.f)) {
		return;
	}
	ImDrawList* text = ImGui::GetBackgroundDrawList();
	bool distances = layout.cell >= scale::px(30.f);
	for (int cell = 0; cell < grid.nodeCount(); cell++) {
		if (grid.isWall(cell)) {
			continue;
		}
		sf::FloatRect rect = rectOf(cell, 0.f);
		NodeMark mark = state.marks[static_cast<size_t>(cell)];
		std::string label;
		// Black or white, whichever reads on the cell
		sf::Color ink = theme::textOn(colorOf(cell, mark));
		ImU32 color = IM_COL32(ink.r, ink.g, ink.b, 210);
		if (distances && mark != NodeMark::Unseen && mark != NodeMark::Scanned &&
		    state.distance[static_cast<size_t>(cell)] < INF_DISTANCE) {
			label = formatDistance(state.distance[static_cast<size_t>(cell)]);
			if (mark == NodeMark::Path) {
				color = IM_COL32(ink.r, ink.g, ink.b, 255);
			}
		} else if (grid.weight(cell) > 1) {
			label = std::to_string(grid.weight(cell));
			color = IM_COL32(ink.r, ink.g, ink.b, 170);
		}
		if (label.empty()) {
			continue;
		}
		ImVec2 size = ImGui::CalcTextSize(label.c_str());
		float scale = std::min(1.f, (rect.size.x - 2.f) / size.x);
		ImFont* font = ImGui::GetFont();
		float fontSize = ImGui::GetFontSize() * std::min(scale, 0.8f);
		ImVec2 scaled = font->CalcTextSizeA(fontSize, 1e9f, 0.f, label.c_str());
		text->AddText(font, fontSize,
		              {rect.position.x + (rect.size.x - scaled.x) / 2.f,
		               rect.position.y + (rect.size.y - scaled.y) / 2.f},
		              color, label.c_str());
	}
}
