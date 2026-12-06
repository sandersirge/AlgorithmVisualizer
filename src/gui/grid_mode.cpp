#include "gui/grid_mode.hpp"

#include "core/random.hpp"
#include "gui/playback.hpp"
#include "gui/scale.hpp"
#include "gui/theme.hpp"
#include "gui/ui.hpp"

#include <SFML/Graphics/RectangleShape.hpp>
#include <SFML/Graphics/VertexArray.hpp>
#include <imgui.h>

#include <algorithm>
#include <cmath>
#include <cstdlib>
#include <format>

namespace {

sf::Color mix(sf::Color a, sf::Color b, float t) {
	auto lerp = [t](std::uint8_t x, std::uint8_t y) {
		return static_cast<std::uint8_t>(
		    std::lround(static_cast<float>(x) + (static_cast<float>(y) - x) * t));
	};
	return {lerp(a.r, b.r), lerp(a.g, b.g), lerp(a.b, b.b)};
}

void addQuad(sf::VertexArray& vertices, sf::FloatRect rect, sf::Color color) {
	sf::Vector2f a = rect.position;
	sf::Vector2f b{rect.position.x + rect.size.x, rect.position.y};
	sf::Vector2f c = rect.position + rect.size;
	sf::Vector2f d{rect.position.x, rect.position.y + rect.size.y};
	for (sf::Vector2f corner : {a, b, c, a, c, d}) {
		vertices.append(sf::Vertex{corner, color});
	}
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
	algorithmIndex_ = static_cast<int>(findPath("astar") - pathAlgorithms().data());
	mazeIndex_ =
	    static_cast<int>(std::ranges::find(ALL_MAZES, MazeKind::RandomWalls) - std::begin(ALL_MAZES));
	seed_ = 3;
	generate(false);
	committed_ = grid_;
}

bool GridMode::selectAlgorithm(std::string_view id) {
	const PathAlgorithm* found = findPath(id);
	if (!found) {
		return false;
	}
	algorithmIndex_ = static_cast<int>(found - pathAlgorithms().data());
	restartRun();
	return true;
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
	settings.set("grid.view", view_ == View::Race ? "race" : "animation");
	race_.saveSettings(settings);
}

void GridMode::loadSettings(const Settings& settings) {
	if (const PathAlgorithm* found = findPath(settings.getString("grid.algorithm", ""))) {
		algorithmIndex_ = static_cast<int>(found - pathAlgorithms().data());
	}
	columns_ = static_cast<int>(settings.getInt("grid.columns", columns_, 5, 101));
	rows_ = static_cast<int>(settings.getInt("grid.rows", rows_, 5, 61));
	mazeIndex_ = static_cast<int>(
	    settings.getInt("grid.maze", mazeIndex_, 0, static_cast<long long>(std::size(ALL_MAZES)) - 1));
	seed_ = static_cast<int>(settings.getInt("grid.seed", seed_, 1, 999'999));
	brushWeight_ = static_cast<int>(settings.getInt("grid.brush_weight", brushWeight_, 2, Grid::MAX_WEIGHT));
	showNumbers_ = settings.getBool("grid.show_numbers", showNumbers_);
	showTree_ = settings.getBool("grid.show_parents", showTree_);
	showRecent_ = settings.getBool("grid.show_recent", showRecent_);
	bool diagonal = settings.getBool("grid.diagonal", grid_.diagonal());
	grid_ = Grid(columns_, rows_);
	grid_.setDiagonal(diagonal);
	race_.loadSettings(settings);
	view_ = settings.getString("grid.view", "animation") == "race" ? View::Race : View::Animation;
	generate(false);
	loadSpeed(settings);
	history_.clear();
	committed_ = grid_;
}

void GridMode::restartRun() {
	stopRun(); // the old generator reads the old grid, problem and tracer: drop it first
	runGrid_ = std::make_unique<Grid>(grid_);
	problem_ =
	    std::make_unique<SearchProblem>(*runGrid_, runGrid_.get(), runGrid_->start(), runGrid_->goal());
	tracer_ = std::make_unique<GraphTracer>(runGrid_->nodeCount());
	startRun(GraphState::initial(runGrid_->nodeCount()), algorithm().run(*tracer_, *problem_));
	runOutdated_ = false;
	sinceRestart_ = 0.0;
	restartRace();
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
	generateMaze(grid_, ALL_MAZES[mazeIndex_], static_cast<std::uint64_t>(seed_));
	restartRun();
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
		grid_.setWeight(cell, tool_ == Tool::Wall ? Grid::WALL : tool_ == Tool::Weight ? brushWeight_ : 1);
		break;
	case Drag::None:
		return;
	}
	lastEditedCell_ = cell;
	runOutdated_ = true; // update() restarts the run, at most every RESTART_INTERVAL while dragging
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
		restartRun();
	}
}

void GridMode::mouseEvent(const sf::Event& event, sf::Vector2f mouse, sf::FloatRect area) {
	if (view_ == View::Race) {
		return; // walls are painted in the Animation view
	}
	if (const auto* pressed = event.getIf<sf::Event::MouseButtonPressed>()) {
		auto cell = cellAt(mouse, area);
		if (!cell || drag_ != Drag::None) {
			return;
		}
		if (pressed->button == sf::Mouse::Button::Right) {
			drag_ = Drag::Erase;
		} else if (pressed->button == sf::Mouse::Button::Left) {
			if (*cell == grid_.start() || tool_ == Tool::Start) {
				drag_ = Drag::Start;
			} else if (*cell == grid_.goal() || tool_ == Tool::Goal) {
				drag_ = Drag::Goal;
			} else {
				drag_ = Drag::Paint;
			}
		}
		editCell(*cell, drag_);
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
		drag_ = Drag::None;
		lastEditedCell_ = -1;
	}
}

void GridMode::controls() {
	ui::section("Show");
	if (ImGui::RadioButton("Animation", view_ == View::Animation)) {
		view_ = View::Animation;
	}
	ImGui::SetItemTooltip("Watch one search step by step, and paint walls and weights");
	ImGui::SameLine();
	if (ImGui::RadioButton("Race", view_ == View::Race)) {
		view_ = View::Race;
		player_.pause();
		restartRace();
	}
	ImGui::SetItemTooltip("2 to 4 searches on the same grid side by side, one cell operation per tick");

	if (view_ == View::Race) {
		if (race_.controls()) {
			restartRace();
		}
	} else {
		ui::section("Algorithm");
		ImGui::SetNextItemWidth(-1.f);
		if (ImGui::BeginCombo("##algorithm", std::string(algorithm().name).c_str(),
		                      ImGuiComboFlags_HeightLarge)) {
			auto all = pathAlgorithms();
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
	}

	ui::section("Grid");
	ImGui::SetNextItemWidth(-scale::px(90.f));
	bool resized = ImGui::SliderInt("Columns", &columns_, 5, 101, "%d", ImGuiSliderFlags_AlwaysClamp);
	ImGui::SetNextItemWidth(-scale::px(90.f));
	resized |= ImGui::SliderInt("Rows", &rows_, 5, 61, "%d", ImGuiSliderFlags_AlwaysClamp);
	if (resized) {
		resizeGrid();
	}
	bool diagonal = grid_.diagonal();
	if (ImGui::Checkbox("Diagonal moves", &diagonal)) {
		grid_.setDiagonal(diagonal);
		restartRun();
	}

	if (view_ == View::Race) {
		ui::paragraph(
		    "Walls, weights, start and goal are painted in the Animation view; the race uses that grid.");
	} else {
		ui::section("View");
		ImGui::Checkbox("Numbers", &showNumbers_);
		ImGui::SetItemTooltip("Weights and distances in the cells (when the cells are big enough)");
		ImGui::SameLine();
		ImGui::Checkbox("Parents", &showTree_);
		ImGui::SetItemTooltip("A line from each reached cell towards the cell it was reached from:\n"
		                      "together they form the search tree, and the path follows them back.");
		ImGui::SameLine();
		ImGui::Checkbox("Recent", &showRecent_);
		ImGui::SetItemTooltip("The cells changed by the last steps glow and fade out");

		ui::section("Draw with the left mouse button");
		auto toolButton = [this](const char* label, Tool tool) {
			if (ImGui::RadioButton(label, tool_ == tool)) {
				tool_ = tool;
			}
		};
		toolButton("Wall", Tool::Wall);
		ImGui::SameLine();
		toolButton("Erase", Tool::Erase);
		ImGui::SameLine();
		toolButton("Weight", Tool::Weight);
		toolButton("Start", Tool::Start);
		ImGui::SameLine();
		toolButton("Goal", Tool::Goal);
		if (tool_ == Tool::Weight) {
			ImGui::SetNextItemWidth(-scale::px(90.f));
			ImGui::SliderInt("Weight", &brushWeight_, 2, Grid::MAX_WEIGHT);
		}
		ui::paragraph("Right mouse button erases. Drag the start (green) and goal (red) to move them.");
		if (int action =
		        ui::undoRedoButtons(history_.canUndo() || !(grid_ == committed_), history_.canRedo())) {
			undoEdit(action > 0);
		}
	}

	ui::section("Generate");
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
	if (ImGui::Button("Clear walls", ImVec2{scale::px(140.f), 0.f})) {
		grid_.clearWalls();
		restartRun();
	}
	ImGui::SameLine();
	if (ImGui::Button("Clear weights", ImVec2{-1.f, 0.f})) {
		grid_.clearWeights();
		restartRun();
	}

	ui::section("Colours");
	std::vector<std::pair<sf::Color, const char*>> colours{{theme::FRONTIER, "frontier"},
	                                                       {theme::VISITED, "visited"}};
	if (algorithm().id == "bidirectional_bfs") {
		colours.push_back({theme::FRONTIER_B, "frontier (goal side)"});
		colours.push_back({theme::VISITED_B, "visited (goal side)"});
	}
	if (algorithm().id == "jps") {
		colours.push_back({theme::SCANNED, "scanned by a jump"});
	}
	colours.push_back({theme::PATH, "path"});
	colours.push_back({theme::CELL_HEAVY, "weight 9"});
	colours.push_back({theme::START, "start"});
	colours.push_back({theme::GOAL, "goal"});
	if (ImGui::BeginTable("legend", 2)) {
		for (const auto& [color, label] : colours) {
			ImGui::TableNextColumn();
			ui::legend(color, label);
		}
		ImGui::EndTable();
	}

	if (view_ == View::Race) {
		return;
	}
	ui::section("Keys");
	ui::keys("Space", "play / pause");
	ui::keys("\u2190 \u2192", "step back / forward");
	ui::keys("Shift+\u2190 \u2192", "a whole step (pass, merge, ...)");
	ui::keys("R", "generate again");
	ui::keys("Ctrl+Z  Ctrl+Y", "undo / redo an edit");
	ui::keys("[  ]", "hide / show the side panels");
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
	if (algo.ignoresWeights && !algo.gridOnly) {
		return std::format("steps = {}", distance);
	}
	if (!algo.usesHeuristic) {
		return std::format("dist = {}", formatDistance(distance));
	}
	long long h = runGrid_->heuristic(cell, runGrid_->goal());
	return std::format("g = {}   h = {}   f = {}", formatDistance(distance), formatDistance(h),
	                   formatDistance(distance + h));
}

long long GridMode::pathCost() const {
	const std::vector<int>& path = tracer_->path();
	long long cost = 0;
	std::vector<Arc> arcs;
	for (size_t i = 1; i < path.size(); i++) {
		runGrid_->neighbors(path[i - 1], arcs);
		auto it = std::ranges::find(arcs, path[i], &Arc::to);
		cost += it == arcs.end() ? 0 : it->cost;
	}
	return cost;
}

Caption GridMode::captionFor(const Event* event) const {
	const sf::Color muted{150, 158, 180};
	if (!event) {
		return {{"Press "},
		        {"Play", theme::PATH},
		        {" (Space) or step with "},
		        {"→", theme::PATH},
		        {"   ·   paint walls, drag the start and goal", muted}};
	}
	if (player_.atEnd()) {
		const std::vector<int>& path = tracer_->path();
		if (path.empty()) {
			return {{"No path: the goal cannot be reached", theme::GOAL}};
		}
		return {
		    {"Path found: ", theme::PATH},
		    {std::format("{} steps, cost {:.1f}", path.size() - 1, static_cast<double>(pathCost()) / 10.0)},
		    {std::format("   ·   {} cells visited", player_.state().visited), muted}};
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
			return {{"Visit "},
			        {cellName(cell), event->value == static_cast<long long>(NodeMark::Visited)
			                             ? theme::VISITED
			                             : theme::VISITED_B},
			        {"     " + numbersFor(cell, state.distance[static_cast<size_t>(cell)]), muted}};
		case NodeMark::Path:
			return {{"Path goes through "}, {cellName(cell), theme::PATH}};
		case NodeMark::Scanned:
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
	default:
		return {};
	}
}

// Quiz questions: which cell is expanded next
std::string GridMode::describe(const Event& event) const {
	if (event.type == EventType::Mark && (event.value == static_cast<long long>(NodeMark::Visited) ||
	                                      event.value == static_cast<long long>(NodeMark::VisitedB))) {
		return "expand " + cellName(event.a);
	}
	return {};
}

void GridMode::info() {
	if (view_ == View::Race) {
		race_.info();
		return;
	}
	const PathAlgorithm& algo = algorithm();
	ui::title(algo.name, algo.family);
	ui::paragraph(algo.description);
	ui::section("Complexity");
	ui::chips({{"Time", std::string(algo.time)}, {"Memory", std::string(algo.space)}});
	ui::paragraph(std::format("Finds {}.", optimalityText(algo)));
	if (algo.ignoresWeights && !runGrid_->uniform()) {
		ui::note("This grid has weights; this algorithm ignores them.");
	}

	const GraphState& state = player_.state();
	std::vector<std::pair<std::string, std::string>> counters{
	    {"cells visited", std::to_string(state.visited)},
	    {"cells reached", std::to_string(state.reached)},
	};
	const std::vector<int>& path = tracer_->path();
	if (player_.atEnd() && !path.empty()) {
		counters.push_back({"path steps", std::to_string(path.size() - 1)});
		counters.push_back({"path cost", std::format("{:.1f}", static_cast<double>(pathCost()) / 10.0)});
	}
	progressSections(std::move(counters));
}

void GridMode::update(double seconds) {
	if (view_ == View::Race) {
		race_.update(seconds);
		return;
	}
	sinceRestart_ += seconds;
	if (runOutdated_ && (drag_ == Drag::None || sinceRestart_ >= RESTART_INTERVAL)) {
		restartRun();
	}
	commitEdits();
	updatePlayer(seconds);
}

bool GridMode::keyPressed(const sf::Event::KeyPressed& key) {
	if (int action = ui::undoRedoKey(key)) {
		undoEdit(action > 0);
		return true;
	}
	if (key.code == sf::Keyboard::Key::R && drag_ == Drag::None) {
		generate(true);
		return true;
	}
	if (view_ == View::Race) {
		return race_.keyPressed(key);
	}
	return playbackKey(key);
}

void GridMode::draw(sf::RenderTarget& target, sf::FloatRect area) {
	if (view_ == View::Race) {
		race_.draw(target, area);
		return;
	}
	// Walls, weights, start and goal from the edited grid (it may be ahead of the run while painting),
	// everything else from the run
	const Grid& grid =
	    grid_.width() == runGrid_->width() && grid_.height() == runGrid_->height() ? grid_ : *runGrid_;
	const GraphState& state = player_.state();
	Layout layout = layoutFor(grid, area);
	float gap = layout.cell >= 8.f ? 1.f : 0.f;
	caption::draw(area, captionFor(player_.current()));

	sf::VertexArray cells(sf::PrimitiveType::Triangles);
	auto rectOf = [&](int cell, float inset) {
		sf::Vector2f corner = layout.origin + sf::Vector2f{static_cast<float>(grid.xOf(cell)),
		                                                   static_cast<float>(grid.yOf(cell))} *
		                                          layout.cell;
		return sf::FloatRect{corner + sf::Vector2f{inset, inset},
		                     {layout.cell - gap - 2 * inset, layout.cell - gap - 2 * inset}};
	};
	for (int cell = 0; cell < grid.nodeCount(); cell++) {
		sf::Color color = theme::CELL_WALL;
		if (!grid.isWall(cell)) {
			float heavy = static_cast<float>(grid.weight(cell) - 1) / (Grid::MAX_WEIGHT - 1);
			sf::Color ground = mix(theme::CELL_OPEN, theme::CELL_HEAVY, heavy);
			color = ground;
			switch (state.marks[static_cast<size_t>(cell)]) {
			case NodeMark::Frontier:
				color = mix(ground, theme::FRONTIER, 0.8f);
				break;
			case NodeMark::Visited:
				color = mix(ground, theme::VISITED, 0.7f);
				break;
			case NodeMark::FrontierB:
				color = mix(ground, theme::FRONTIER_B, 0.8f);
				break;
			case NodeMark::VisitedB:
				color = mix(ground, theme::VISITED_B, 0.7f);
				break;
			case NodeMark::Scanned:
				color = mix(ground, theme::SCANNED, 0.7f);
				break;
			case NodeMark::Path:
				color = mix(ground, theme::PATH, 0.55f);
				break;
			case NodeMark::Unseen:
				break;
			}
		}
		addQuad(cells, rectOf(cell, 0.f), color);
	}

	// The cells changed by the last steps glow, the newest brightest
	if (showRecent_) {
		constexpr std::size_t RECENT = 40;
		std::vector<std::uint8_t> glow(static_cast<size_t>(grid.nodeCount()), 0);
		const auto& history = player_.history();
		std::size_t cursor = player_.cursor();
		for (std::size_t age = 0; age < RECENT && age < cursor; age++) {
			const Event& event = history[cursor - 1 - age];
			if ((event.type == EventType::Reach || event.type == EventType::Mark) && event.a >= 0) {
				auto alpha = static_cast<std::uint8_t>(160 * (RECENT - age) / RECENT);
				auto& g = glow[static_cast<size_t>(event.a)];
				g = std::max(g, alpha);
			}
		}
		for (int cell = 0; cell < grid.nodeCount(); cell++) {
			if (auto alpha = glow[static_cast<size_t>(cell)]) {
				addQuad(cells, rectOf(cell, 0.f), sf::Color{255, 255, 255, alpha});
			}
		}
	}
	float inset = std::max(1.f, layout.cell * 0.18f);
	addQuad(cells, rectOf(grid.start(), inset), theme::START);
	addQuad(cells, rectOf(grid.goal(), inset), theme::GOAL);
	target.draw(cells);

	auto centerOf = [&](int cell) {
		sf::FloatRect rect = rectOf(cell, 0.f);
		return rect.position + rect.size / 2.f;
	};
	// Parent lines: from each reached cell towards the cell it was reached from (part of the way for
	// neighbours, the whole way for jump points far apart)
	if (showTree_ && layout.cell >= 8.f) {
		sf::VertexArray lines(sf::PrimitiveType::Lines);
		const sf::Color treeColor{235, 240, 255, 110};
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
	// The path as a line through the cells marked so far
	const std::vector<int>& path = tracer_->path();
	if (!path.empty()) {
		sf::VertexArray line(sf::PrimitiveType::Triangles);
		float thickness = std::max(2.f, layout.cell * 0.22f);
		auto marked = [&](int cell) { return state.marks[static_cast<size_t>(cell)] == NodeMark::Path; };
		for (size_t i = 1; i < path.size(); i++) {
			if (!marked(path[i - 1]) || !marked(path[i])) {
				continue;
			}
			sf::Vector2f a = centerOf(path[i - 1]);
			sf::Vector2f b = centerOf(path[i]);
			sf::Vector2f d = b - a;
			float length = std::hypot(d.x, d.y);
			if (length <= 0.f) {
				continue;
			}
			sf::Vector2f n{-d.y / length * thickness / 2.f, d.x / length * thickness / 2.f};
			sf::Vector2f extend = d / length * (thickness / 2.f); // round-ish joints
			for (sf::Vector2f corner : {a - extend + n, b + extend + n, b + extend - n, a - extend + n,
			                            b + extend - n, a - extend - n}) {
				line.append(sf::Vertex{corner, theme::PATH});
			}
		}
		target.draw(line);
	}

	// The cell of the current step
	if (const Event* current = player_.current();
	    current && current->a >= 0 && current->type != EventType::Message) {
		sf::FloatRect rect = rectOf(current->a, 0.f);
		sf::RectangleShape outline(rect.size);
		outline.setPosition(rect.position);
		outline.setFillColor(sf::Color::Transparent);
		outline.setOutlineColor(theme::CURRENT);
		outline.setOutlineThickness(-std::max(1.f, layout.cell * 0.1f));
		target.draw(outline);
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
		ImU32 color = IM_COL32(230, 232, 240, 200);
		if (distances && mark != NodeMark::Unseen && mark != NodeMark::Scanned &&
		    state.distance[static_cast<size_t>(cell)] < INF_DISTANCE) {
			label = formatDistance(state.distance[static_cast<size_t>(cell)]);
			if (mark == NodeMark::Path) {
				color = IM_COL32(30, 30, 30, 255);
			}
		} else if (grid.weight(cell) > 1) {
			label = std::to_string(grid.weight(cell));
			color = IM_COL32(255, 230, 190, 170);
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
