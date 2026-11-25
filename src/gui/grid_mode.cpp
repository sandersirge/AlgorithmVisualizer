#include "gui/grid_mode.hpp"

#include "core/random.hpp"
#include "gui/playback.hpp"
#include "gui/theme.hpp"

#include <SFML/Graphics/RectangleShape.hpp>
#include <SFML/Graphics/VertexArray.hpp>
#include <imgui.h>

#include <algorithm>
#include <cmath>
#include <format>

namespace {

sf::Color mix(sf::Color a, sf::Color b, float t) {
	auto lerp = [t](std::uint8_t x, std::uint8_t y) {
		return static_cast<std::uint8_t>(
		    std::lround(static_cast<float>(x) + (static_cast<float>(y) - x) * t));
	};
	return {lerp(a.r, b.r), lerp(a.g, b.g), lerp(a.b, b.b)};
}

ImVec4 toImGui(sf::Color color) {
	return {color.r / 255.f, color.g / 255.f, color.b / 255.f, 1.f};
}

void legend(sf::Color color, const char* label) {
	ImGui::ColorButton(label, toImGui(color), ImGuiColorEditFlags_NoTooltip, ImVec2{14.f, 14.f});
	ImGui::SameLine();
	ImGui::TextUnformatted(label);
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

Layout layoutFor(const Grid& grid, sf::FloatRect area) {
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

GridMode::GridMode() {
	player_.setSpeed(60);
	algorithmIndex_ = static_cast<int>(findPath("astar") - pathAlgorithms().data());
	mazeIndex_ =
	    static_cast<int>(std::ranges::find(ALL_MAZES, MazeKind::RandomWalls) - std::begin(ALL_MAZES));
	seed_ = 3;
	generate(false);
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

void GridMode::restartRun() {
	double speed = player_.speed();
	player_.clear(); // the old generator reads the old grid, problem and tracer: drop it first
	runGrid_ = std::make_unique<Grid>(grid_);
	problem_ =
	    std::make_unique<SearchProblem>(*runGrid_, runGrid_.get(), runGrid_->start(), runGrid_->goal());
	tracer_ = std::make_unique<GraphTracer>(runGrid_->nodeCount());
	player_.load(GraphState::initial(runGrid_->nodeCount()), algorithm().run(*tracer_, *problem_));
	player_.setSpeed(speed);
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
	restartRun();
}

void GridMode::mouseEvent(const sf::Event& event, sf::Vector2f mouse, sf::FloatRect area) {
	if (const auto* pressed = event.getIf<sf::Event::MouseButtonPressed>()) {
		auto cell = cellAt(mouse, area);
		if (!cell) {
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
			editCell(*cell, drag_);
		}
	} else if (event.is<sf::Event::MouseButtonReleased>()) {
		drag_ = Drag::None;
		lastEditedCell_ = -1;
	}
}

void GridMode::controls() {
	ImGui::SeparatorText("Algorithm");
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

	ImGui::SeparatorText("Grid");
	ImGui::SetNextItemWidth(-90.f);
	bool resized = ImGui::SliderInt("Columns", &columns_, 5, 101, "%d", ImGuiSliderFlags_AlwaysClamp);
	ImGui::SetNextItemWidth(-90.f);
	resized |= ImGui::SliderInt("Rows", &rows_, 5, 61, "%d", ImGuiSliderFlags_AlwaysClamp);
	if (resized) {
		resizeGrid();
	}
	bool diagonal = grid_.diagonal();
	if (ImGui::Checkbox("Diagonal moves", &diagonal)) {
		grid_.setDiagonal(diagonal);
		restartRun();
	}
	ImGui::SameLine();
	ImGui::Checkbox("Numbers", &showNumbers_);
	ImGui::SetItemTooltip("Show weights and distances in the cells (when they are big enough)");

	ImGui::SeparatorText("Draw (left mouse)");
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
		ImGui::SetNextItemWidth(-90.f);
		ImGui::SliderInt("Weight", &brushWeight_, 2, Grid::MAX_WEIGHT);
	}
	ImGui::TextDisabled("Right mouse erases; drag the start\nand goal to move them.");

	ImGui::SeparatorText("Generate");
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
	if (ImGui::Button("Clear walls", ImVec2{140.f, 0.f})) {
		grid_.clearWalls();
		restartRun();
	}
	ImGui::SameLine();
	if (ImGui::Button("Clear weights", ImVec2{-1.f, 0.f})) {
		grid_.clearWeights();
		restartRun();
	}

	ImGui::SeparatorText("Colours");
	legend(theme::FRONTIER, "frontier (queue / open set)");
	legend(theme::VISITED, "visited (closed)");
	if (algorithm().id == "bidirectional_bfs") {
		legend(theme::FRONTIER_B, "frontier from the goal");
		legend(theme::VISITED_B, "visited from the goal");
	}
	if (algorithm().id == "jps") {
		legend(theme::SCANNED, "scanned while jumping");
	}
	legend(theme::PATH, "path");
	legend(theme::CELL_HEAVY, "heavy cell (weight 9)");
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

std::string GridMode::describe(const Event& event) const {
	switch (event.type) {
	case EventType::Reach:
		if (event.b < 0) {
			return std::format("Start at {}", cellName(event.a));
		}
		return std::format("Reach {} from {}: distance {}", cellName(event.a), cellName(event.b),
		                   formatDistance(event.value));
	case EventType::Mark:
		switch (static_cast<NodeMark>(event.value)) {
		case NodeMark::Visited:
		case NodeMark::VisitedB:
			return std::format("Visit {}", cellName(event.a));
		case NodeMark::Path:
			return std::format("{} is on the path", cellName(event.a));
		case NodeMark::Scanned:
			return std::format("Scan {}", cellName(event.a));
		case NodeMark::Unseen:
			return std::format("Forget {} (new iteration)", cellName(event.a));
		default:
			return std::format("Mark {}", cellName(event.a));
		}
	case EventType::Message:
		return tracer_->messages()[static_cast<size_t>(event.a)];
	default:
		return {};
	}
}

void GridMode::info() {
	const PathAlgorithm& algo = algorithm();
	ImGui::SeparatorText(std::string(algo.name).c_str());
	ImGui::TextWrapped("%s", std::string(algo.description).c_str());
	if (ImGui::BeginTable("complexity", 2, ImGuiTableFlags_Borders | ImGuiTableFlags_SizingStretchSame)) {
		ImGui::TableSetupColumn("Time");
		ImGui::TableSetupColumn("Space");
		ImGui::TableHeadersRow();
		ImGui::TableNextRow();
		ImGui::TableNextColumn();
		ImGui::TextUnformatted(std::string(algo.time).c_str());
		ImGui::TableNextColumn();
		ImGui::TextUnformatted(std::string(algo.space).c_str());
		ImGui::EndTable();
	}
	ImGui::TextWrapped("Finds %s.", std::string(optimalityText(algo)).c_str());
	if (algo.ignoresWeights && !runGrid_->uniform()) {
		ImGui::TextColored(ImVec4{0.95f, 0.7f, 0.35f, 1.f}, "This grid has weights; they are ignored.");
	}

	ImGui::SeparatorText("Counters");
	const GraphState& state = player_.state();
	ImGui::Text("Visited:   %lld", state.visited);
	ImGui::Text("Reached:   %lld", state.reached);
	ImGui::SetItemTooltip("Nodes found or improved (queue pushes)");
	const std::vector<int>& path = tracer_->path();
	if (player_.atEnd() && !path.empty()) {
		long long cost = 0;
		std::vector<Arc> arcs;
		for (size_t i = 1; i < path.size(); i++) {
			runGrid_->neighbors(path[i - 1], arcs);
			auto it = std::ranges::find(arcs, path[i], &Arc::to);
			cost += it == arcs.end() ? 0 : it->cost;
		}
		ImGui::Text("Path:      %zu steps, cost %.1f", path.size() - 1, static_cast<double>(cost) / 10.0);
	}

	ImGui::SeparatorText("Step");
	if (const Event* current = player_.current()) {
		ImGui::TextWrapped("%s", describe(*current).c_str());
	} else {
		ImGui::TextDisabled("Not started: press Play or Right.");
	}

	ImGui::SeparatorText("Pseudocode");
	int line = player_.current() ? player_.current()->line : -1;
	for (int i = 0; i < static_cast<int>(algo.pseudocode.size()); i++) {
		ImGui::PushID(i);
		ImGui::Selectable(std::string(algo.pseudocode[static_cast<size_t>(i)]).c_str(), i == line);
		ImGui::PopID();
	}
}

void GridMode::playback() {
	playback::bar(player_);
}

void GridMode::update(double seconds) {
	player_.update(seconds);
	player_.prefetch(playback::PREFETCH_PER_FRAME);
}

bool GridMode::keyPressed(const sf::Event::KeyPressed& key) {
	if (key.code == sf::Keyboard::Key::R) {
		generate(true);
		return true;
	}
	return playback::shortcut(player_, key);
}

void GridMode::draw(sf::RenderTarget& target, sf::FloatRect area) {
	const Grid& grid = *runGrid_;
	const GraphState& state = player_.state();
	Layout layout = layoutFor(grid, area);
	float gap = layout.cell >= 8.f ? 1.f : 0.f;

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
				color = theme::PATH;
				break;
			case NodeMark::Unseen:
				break;
			}
		}
		addQuad(cells, rectOf(cell, 0.f), color);
	}
	float inset = std::max(1.f, layout.cell * 0.18f);
	addQuad(cells, rectOf(grid.start(), inset), theme::START);
	addQuad(cells, rectOf(grid.goal(), inset), theme::GOAL);
	target.draw(cells);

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

	// Weights and distances as text (drawn by ImGui on top of the SFML drawing)
	if (!showNumbers_ || layout.cell < 18.f) {
		return;
	}
	ImDrawList* text = ImGui::GetBackgroundDrawList();
	bool distances = layout.cell >= 30.f;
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
