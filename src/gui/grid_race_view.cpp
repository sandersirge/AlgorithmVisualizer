#include "gui/grid_race_view.hpp"

#include "gui/patterns.hpp"
#include "gui/scale.hpp"
#include "gui/theme.hpp"
#include "gui/ui.hpp"

#include <SFML/Graphics/VertexArray.hpp>
#include <imgui.h>

#include <algorithm>
#include <cmath>
#include <format>

using scale::px;

namespace {

constexpr const char* DEFAULT_RACERS[] = {"bfs", "dijkstra", "astar", "jps"};

// Colours of the active theme
const sf::Color& LANE = theme::active.lane;
const sf::Color& LANE_DONE = theme::active.laneDone;
const sf::Color& TEXT = theme::active.text;
const sf::Color& MUTED = theme::active.muted;
const sf::Color& GOLD = theme::active.gold;

ImU32 toU32(sf::Color color) {
	return IM_COL32(color.r, color.g, color.b, color.a);
}

sf::Color mix(sf::Color a, sf::Color b, float t) {
	auto lerp = [t](std::uint8_t x, std::uint8_t y) {
		return static_cast<std::uint8_t>(
		    std::lround(static_cast<float>(x) + (static_cast<float>(y) - x) * t));
	};
	return {lerp(a.r, b.r), lerp(a.g, b.g), lerp(a.b, b.b)};
}

void addRect(sf::VertexArray& vertices, sf::FloatRect rect, sf::Color color) {
	sf::Vector2f a = rect.position;
	sf::Vector2f b{rect.position.x + rect.size.x, rect.position.y};
	sf::Vector2f c = rect.position + rect.size;
	sf::Vector2f d{rect.position.x, rect.position.y + rect.size.y};
	for (sf::Vector2f corner : {a, b, c, a, c, d}) {
		vertices.append(sf::Vertex{corner, color});
	}
}

// A cell's colour: wall, or the ground (darker for heavier cells) tinted by the search's mark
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

sf::Color cellColor(const Grid& grid, NodeMark mark, int cell) {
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
		return theme::PATH;
	case NodeMark::Unseen:
		break;
	}
	return ground;
}

} // namespace

GridRaceView::GridRaceView() : chosen_(pathAlgorithms().size(), false) {
	for (const char* id : DEFAULT_RACERS) {
		if (const PathAlgorithm* algorithm = findPath(id)) {
			chosen_[static_cast<std::size_t>(algorithm - pathAlgorithms().data())] = true;
		}
	}
}

std::vector<const PathAlgorithm*> GridRaceView::racers() const {
	std::vector<const PathAlgorithm*> result;
	auto all = pathAlgorithms();
	for (std::size_t i = 0; i < all.size(); i++) {
		if (chosen_[i]) {
			result.push_back(&all[i]);
		}
	}
	return result;
}

void GridRaceView::start(const Grid& grid) {
	clock_.playing = false;
	clock_.accumulator = 0;
	race_.start(racers(), grid);
}

void GridRaceView::seek(long long tick) {
	race_.prefetch(Player<GraphState>::DEFAULT_LIMIT);
	race_.seek(std::min(tick, race_.length()));
}

bool GridRaceView::controls() {
	bool changed = false;
	if (!ui::beginSection("Racers")) {
		return changed;
	}
	int count = static_cast<int>(std::ranges::count(chosen_, true));
	auto all = pathAlgorithms();
	if (ImGui::BeginTable("racers", 2)) {
		for (std::size_t i = 0; i < all.size(); i++) {
			ImGui::TableNextColumn();
			bool on = chosen_[i];
			ImGui::BeginDisabled((!on && count >= MAX_RACERS) || (on && count <= 1));
			if (ImGui::Checkbox(std::string(all[i].name).c_str(), &on)) {
				chosen_[i] = on;
				changed = true;
			}
			ImGui::EndDisabled();
			ImGui::SetItemTooltip("%s", std::string(all[i].name).c_str());
		}
		ImGui::EndTable();
	}
	ui::hint("Choose 2 to %d. They all search the grid below.", MAX_RACERS);
	ui::endSection();
	return changed;
}

std::string GridRaceView::pathText(std::size_t lane) const {
	if (!race_.finished(lane)) {
		return "searching";
	}
	const std::vector<int>& path = race_.path(lane);
	if (path.empty()) {
		return "no path";
	}
	return std::format("{} steps, cost {:.1f}", path.size() - 1,
	                   static_cast<double>(race_.pathCost(lane)) / 10.0);
}

Caption GridRaceView::caption() const {
	if (race_.laneCount() == 0) {
		return {{"Choose the racers on the left", MUTED}};
	}
	if (race_.tick() == 0) {
		return {{"Press "}, {"Play", theme::PATH}, {": every search touches one cell per tick"}};
	}
	std::vector<std::size_t> done;
	for (std::size_t i = 0; i < race_.laneCount(); i++) {
		if (race_.finished(i)) {
			done.push_back(i);
		}
	}
	std::ranges::sort(done, [this](std::size_t a, std::size_t b) { return race_.place(a) < race_.place(b); });
	if (done.size() == race_.laneCount()) {
		return {{"Winner: "},
		        {std::string(race_.lane(done.front()).name), GOLD},
		        {std::format(" after {} cell operations", race_.total(done.front()))},
		        {std::format("   ·   {}", pathText(done.front())), MUTED}};
	}
	Caption c{{std::format("Operation {}", race_.tick())}};
	if (done.empty()) {
		c.push_back({"   ·   still searching", MUTED});
	} else {
		c.push_back({"   ·   first: "});
		c.push_back({std::string(race_.lane(done.front()).name), GOLD});
	}
	return c;
}

void GridRaceView::info() {
	ui::title("Race", "Grid");
	ui::paragraph(
	    "The searches run on the same grid. One tick is one cell operation for each of them: reaching "
	    "a cell, visiting it, or scanning past it (jump point search). Marking the found path is "
	    "free. So the search that touches the fewest cells finishes first.");
	ui::paragraph("Finishing first is not everything: the Path column shows whether the path is also the "
	              "cheapest. Greedy best-first is fast but often takes a detour; DFS wanders.");

	if (ui::beginSection("Standings")) {
		ImGuiTableFlags flags =
		    ImGuiTableFlags_Borders | ImGuiTableFlags_SizingStretchProp | ImGuiTableFlags_RowBg;
		if (ImGui::BeginTable("standings", 4, flags)) {
			ImGui::TableSetupColumn("", ImGuiTableColumnFlags_WidthFixed, px(34.f));
			ImGui::TableSetupColumn("Search", ImGuiTableColumnFlags_WidthStretch, 2.4f);
			ImGui::TableSetupColumn("Path", ImGuiTableColumnFlags_WidthStretch, 2.4f);
			ImGui::TableSetupColumn("Ops", ImGuiTableColumnFlags_WidthStretch, 1.f);
			ImGui::TableHeadersRow();
			long long cheapest = -1;
			for (std::size_t i = 0; i < race_.laneCount(); i++) {
				if (race_.finished(i) && !race_.path(i).empty()) {
					long long cost = race_.pathCost(i);
					cheapest = cheapest < 0 ? cost : std::min(cheapest, cost);
				}
			}
			for (std::size_t i = 0; i < race_.laneCount(); i++) {
				ImGui::TableNextRow();
				ImGui::TableNextColumn();
				int place = race_.place(i);
				if (place > 0) {
					ImGui::TextColored(place == 1 ? ui::markText(GOLD) : ui::MUTED, "%s",
					                   race_playback::ordinal(place).c_str());
				} else {
					ImGui::TextDisabled("...");
				}
				ImGui::TableNextColumn();
				ImGui::TextUnformatted(std::string(race_.lane(i).name).c_str());
				ImGui::TableNextColumn();
				bool best = race_.finished(i) && !race_.path(i).empty() && race_.pathCost(i) == cheapest;
				if (best) {
					ImGui::TextColored(ui::SUCCESS, "%s", pathText(i).c_str());
					ImGui::SetItemTooltip("The cheapest path among the racers");
				} else {
					ImGui::TextUnformatted(pathText(i).c_str());
				}
				ImGui::TableNextColumn();
				if (race_.limitReached(i)) {
					ImGui::TextColored(ui::WARNING, "limit");
					ImGui::SetItemTooltip("Stopped by the step limit before it finished");
				} else if (race_.total(i) >= 0) {
					ImGui::Text("%lld", race_.total(i));
				} else {
					ImGui::TextDisabled("%lld+", race_.lane(i).workAfter.back());
				}
			}
			ImGui::EndTable();
		}
		ImGui::PushTextWrapPos(0.f);
		ui::hint("Ops = cell operations to finish. Green path = the cheapest among the racers.");
		ImGui::PopTextWrapPos();
		ui::endSection();
	}

	if (ui::beginSection("Keys")) {
		ui::keys("Space", "play / pause");
		ui::keys("← →", "one operation (Shift: 10)");
		ui::keys("Home  End", "start / finish");
		ui::keys("+  -", "faster / slower");
		ui::keys("R", "new maze or walls");
		ui::endSection();
	}
}

void GridRaceView::draw(sf::RenderTarget& target, sf::FloatRect area) {
	caption::draw(area, caption());
	area.position.y += caption::height();
	area.size.y -= caption::height();
	std::size_t n = race_.laneCount();
	if (n == 0) {
		return;
	}
	// Two side by side, three or four in a 2 x 2 block
	std::size_t columns = n == 1 ? 1 : 2;
	std::size_t rows = (n + columns - 1) / columns;
	float gap = px(10.f);
	float header = px(26.f);
	float boxWidth = (area.size.x - gap * static_cast<float>(columns - 1)) / static_cast<float>(columns);
	float boxHeight = (area.size.y - gap * static_cast<float>(rows - 1)) / static_cast<float>(rows);
	const Grid& grid = race_.grid();
	ImDrawList* text = ImGui::GetBackgroundDrawList();
	float fontSize = ImGui::GetFontSize();

	sf::VertexArray shapes(sf::PrimitiveType::Triangles);
	struct Label {
		ImVec2 at;
		std::string text;
		ImU32 color;
		bool right;
	};
	std::vector<Label> labels;
	for (std::size_t i = 0; i < n; i++) {
		sf::Vector2f corner{area.position.x + static_cast<float>(i % columns) * (boxWidth + gap),
		                    area.position.y + static_cast<float>(i / columns) * (boxHeight + gap)};
		sf::FloatRect box{corner, {boxWidth, boxHeight}};
		int place = race_.place(i);
		addRect(shapes, box, place > 0 ? LANE_DONE : LANE);
		float pad = px(8.f);
		labels.push_back({{box.position.x + pad, box.position.y + px(5.f)},
		                  std::string(race_.lane(i).name),
		                  toU32(place == 1 ? theme::readable(GOLD, place > 0 ? LANE_DONE : LANE) : TEXT),
		                  false});
		std::string status = place > 0
		                         ? std::format("{}  ·  {} ops", race_playback::ordinal(place), race_.total(i))
		                         : std::format("{} ops", race_.work(i));
		if (race_.limitReached(i) && race_.finished(i)) {
			status = "step limit";
		}
		labels.push_back({{box.position.x + box.size.x - pad, box.position.y + px(5.f)},
		                  status,
		                  toU32(place > 0 ? TEXT : MUTED),
		                  true});
		long long total = race_.total(i);
		if (total > 0) {
			float done = std::min(1.f, static_cast<float>(race_.work(i)) / static_cast<float>(total));
			addRect(shapes,
			        {{box.position.x, box.position.y + header - px(3.f)}, {box.size.x * done, px(2.f)}},
			        place > 0 ? theme::SORTED : theme::FRONTIER);
		}

		// The grid, as large as fits below the header
		sf::FloatRect room{{box.position.x + pad, box.position.y + header + px(2.f)},
		                   {box.size.x - 2.f * pad, box.size.y - header - px(8.f)}};
		float cell = std::floor(std::min(room.size.x / static_cast<float>(grid.width()),
		                                 room.size.y / static_cast<float>(grid.height())));
		if (cell < 1.f) {
			continue;
		}
		float cellGap = cell >= 8.f ? 1.f : 0.f;
		sf::Vector2f size{cell * static_cast<float>(grid.width()), cell * static_cast<float>(grid.height())};
		sf::Vector2f origin = room.position + (room.size - size) / 2.f;
		const GraphState& state = race_.lane(i).player.state();
		auto rectOf = [&](int c, float inset) {
			sf::Vector2f at =
			    origin +
			    sf::Vector2f{static_cast<float>(grid.xOf(c)), static_cast<float>(grid.yOf(c))} * cell;
			return sf::FloatRect{at + sf::Vector2f{inset, inset},
			                     {cell - cellGap - 2 * inset, cell - cellGap - 2 * inset}};
		};
		for (int c = 0; c < grid.nodeCount(); c++) {
			NodeMark mark = state.marks[static_cast<std::size_t>(c)];
			sf::Color color = cellColor(grid, mark, c);
			addRect(shapes, rectOf(c, 0.f), color);
			if (!grid.isWall(c)) {
				patterns::addRect(shapes, rectOf(c, 0.f), markColour(mark), color);
			}
		}
		float inset = std::max(1.f, cell * 0.18f);
		addRect(shapes, rectOf(grid.start(), inset), theme::START);
		addRect(shapes, rectOf(grid.goal(), inset), theme::GOAL);
		// The cell of the racer's last operation
		if (const Event* event = race_.lane(i).player.current(); event && PathRace::isWork(*event)) {
			sf::FloatRect r = rectOf(event->a, 0.f);
			float t = std::max(1.f, cell * 0.12f);
			addRect(shapes, {r.position, {r.size.x, t}}, theme::CURRENT);
			addRect(shapes, {{r.position.x, r.position.y + r.size.y - t}, {r.size.x, t}}, theme::CURRENT);
			addRect(shapes, {r.position, {t, r.size.y}}, theme::CURRENT);
			addRect(shapes, {{r.position.x + r.size.x - t, r.position.y}, {t, r.size.y}}, theme::CURRENT);
		}
	}
	target.draw(shapes);
	for (const Label& label : labels) {
		ImVec2 at = label.at;
		if (label.right) {
			at.x -= ImGui::CalcTextSize(label.text.c_str()).x;
		}
		text->AddText(nullptr, fontSize, at, label.color, label.text.c_str());
	}
}

void GridRaceView::saveSettings(Settings& settings) const {
	std::string ids;
	for (const PathAlgorithm* algorithm : racers()) {
		ids += (ids.empty() ? "" : ",") + std::string(algorithm->id);
	}
	settings.set("grid_race.algorithms", ids);
	settings.setDouble("grid_race.speed", clock_.speed);
}

void GridRaceView::loadSettings(const Settings& settings) {
	clock_.speed = settings.getDouble("grid_race.speed", clock_.speed, race_playback::MIN_SPEED,
	                                  race_playback::MAX_SPEED);
	std::string ids = settings.getString("grid_race.algorithms", "");
	std::vector<bool> chosen(pathAlgorithms().size(), false);
	int count = 0;
	std::size_t from = 0;
	while (from <= ids.size() && count < MAX_RACERS) {
		std::size_t comma = std::min(ids.find(',', from), ids.size());
		if (const PathAlgorithm* algorithm = findPath(std::string_view(ids).substr(from, comma - from))) {
			auto index = static_cast<std::size_t>(algorithm - pathAlgorithms().data());
			count += chosen[index] ? 0 : 1;
			chosen[index] = true;
		}
		from = comma + 1;
	}
	if (count > 0) {
		chosen_ = chosen;
	}
}
