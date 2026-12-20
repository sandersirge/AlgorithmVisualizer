// The grid tab's "Watch it being built": a maze generator's run in the player (see GridMode::building_)
#include "graph_mode_shared.hpp"
#include "gui/grid_mode.hpp"
#include "gui/motion.hpp"
#include "gui/theme.hpp"
#include "gui/ui.hpp"

#include <imgui.h>

#include <algorithm>
#include <cstdint>
#include <format>
#include <string>
#include <utility>
#include <vector>

namespace {

const sf::Color& MUTED = theme::MUTED;

sf::Color markColor(NodeMark mark) {
	switch (mark) {
	case NodeMark::Frontier:
		return theme::FRONTIER;
	case NodeMark::Visited:
		return theme::VISITED;
	case NodeMark::Scanned:
		return theme::SCANNED;
	default:
		return MUTED;
	}
}

// Sets are numbered 0, 1, 2 (Eller) or by a room's cell (Kruskal); mixing the number spreads
// neighbouring sets over the colours (the web version does the same)
sf::Color setColor(int set) {
	auto mixed = static_cast<std::uint32_t>(set) * 0x9e3779b1u;
	return graph_view::groupColor(static_cast<int>((mixed >> 16) % 10));
}

} // namespace

void GridMode::startBuild(const Grid& before) {
	// The search on the finished maze is set up as always, so everything it reads exists; then the
	// player gets the build run instead
	restartRun();
	stopRun();
	buildIndex_ = mazeIndex_;
	MazeKind kind = ALL_MAZES[buildIndex_];
	buildGrid_ = std::make_unique<Grid>(before);
	prepareMaze(*buildGrid_, kind);
	buildTracer_ = std::make_unique<MazeTracer>(*buildGrid_);
	building_ = true;
	startRun(buildTracer_->state(),
	         mazeRun(*buildTracer_, *buildGrid_, kind, static_cast<std::uint64_t>(seed_)));
}

Grid GridMode::buildGrid() const {
	Grid grid = *buildGrid_;
	const std::vector<std::uint8_t>& cells = player_.state().cells;
	for (int cell = 0; cell < grid.nodeCount() && static_cast<size_t>(cell) < cells.size(); cell++) {
		grid.setWeight(cell, cells[static_cast<size_t>(cell)]);
	}
	return grid;
}

sf::Color GridMode::buildCellColor(const Grid& grid, int cell, NodeMark mark) const {
	// Walls show the generator's marks too (Prim's frontier and Wilson's walk are still walls)
	if (grid.isWall(cell)) {
		return mark == NodeMark::Unseen ? theme::CELL_WALL
		                                : motion::mix(theme::CELL_WALL, markColor(mark), 0.45f);
	}
	float heavy = static_cast<float>(grid.weight(cell) - 1) / (Grid::MAX_WEIGHT - 1);
	sf::Color color = motion::mix(theme::CELL_OPEN, theme::CELL_HEAVY, heavy);
	if (mark != NodeMark::Unseen) {
		color = motion::mix(color, markColor(mark), mark == NodeMark::Frontier ? 0.8f : 0.6f);
	}
	const std::vector<int>& group = player_.state().group;
	if (static_cast<size_t>(cell) < group.size() && group[static_cast<size_t>(cell)] >= 0) {
		color = motion::mix(color, setColor(group[static_cast<size_t>(cell)]), 0.7f);
	}
	return color;
}

Caption GridMode::buildCaption(const Event* event) const {
	const MazeInfo& maze = buildMaze();
	std::string name(mazeName(maze.kind));
	if (!event) {
		return {{"Watch "},
		        {name, theme::PATH},
		        {" being built: press "},
		        {"Play", theme::PATH},
		        {" (Space) or step with "},
		        {"→", theme::PATH}};
	}
	if (player_.atEnd()) {
		return {{"The maze is built", theme::PATH},
		        {std::format("   ·   {} searches it next", algorithm().name), MUTED}};
	}
	auto line = static_cast<size_t>(event->line);
	std::string verb =
	    event->line >= 0 && line < maze.captions.size() ? std::string(maze.captions[line]) : "";
	std::string cell = cellName(event->a);
	switch (event->type) {
	case EventType::CellWeight:
		if (event->value == Grid::WALL) {
			return {{verb + " "}, {cell, MUTED}};
		}
		if (event->value > 1) {
			return {
			    {verb + " "}, {cell, theme::CELL_HEAVY}, {std::format("   weight {}", event->value), MUTED}};
		}
		return {{verb + " "}, {cell, theme::VISITED}};
	case EventType::Mark:
		return {{verb + " "}, {cell, markColor(static_cast<NodeMark>(event->value))}};
	case EventType::NodeGroup:
		if (event->value < 0) {
			return {{verb + " "}, {cell}};
		}
		return {{verb + " "},
		        {cell, setColor(static_cast<int>(event->value))},
		        {std::format("   set {}", event->value), MUTED}};
	default:
		return {};
	}
}

void GridMode::buildInfo() {
	const MazeInfo& maze = buildMaze();
	ui::title(mazeName(maze.kind), "Maze generation");
	ui::paragraph(maze.description);

	const std::vector<std::uint8_t>& cells = player_.state().cells;
	auto walls = std::ranges::count(cells, std::uint8_t{Grid::WALL});
	progressSections(
	    {{"open cells", std::to_string(std::ssize(cells) - walls)}, {"walls", std::to_string(walls)}});
	quizSection();
	if (ui::beginSection("Complexity")) {
		ui::chips({{"Time", std::string(maze.time)}, {"Memory", std::string(maze.space)}});
		ui::paragraph(mazeIsPerfect(maze.kind)
		                  ? "A perfect maze: exactly one path between any two open cells (R = rooms)."
		                  : "Not a perfect maze: loops, open areas and closed-off cells can happen.");
		ui::paragraph(std::format("When it is built, {} runs on the finished maze.", algorithm().name));
		ui::endSection();
	}
}

void GridMode::buildControls() {
	ui::checkbox("Watch it being built", &watchBuild_);
	ImGui::SetItemTooltip("Generate plays the maze generator step by step, with the playback bar,\n"
	                      "captions and pseudocode; the search starts on the finished maze when it ends.");
	if (building_ && ImGui::Button("Finish it, start the search", ImVec2{-1.f, 0.f})) {
		restartRun();
	}
}

std::vector<std::pair<sf::Color, const char*>> GridMode::buildLegend() const {
	std::vector<std::pair<sf::Color, const char*>> colours{{theme::FRONTIER, "active, walk"},
	                                                       {theme::VISITED, "done"}};
	MazeKind kind = buildMaze().kind;
	if (kind == MazeKind::RandomizedKruskal) {
		colours.push_back({theme::SCANNED, "wall kept"});
	}
	if (kind == MazeKind::RandomizedKruskal || kind == MazeKind::Eller) {
		colours.push_back({setColor(0), "sets (colours)"});
	}
	colours.push_back({theme::CELL_HEAVY, "weight 9"});
	colours.push_back({theme::START, "start"});
	colours.push_back({theme::GOAL, "goal"});
	return colours;
}
