#include "gui/race_view.hpp"

#include "gui/patterns.hpp"
#include "gui/scale.hpp"
#include "gui/theme.hpp"
#include "gui/ui.hpp"

#include <SFML/Graphics/VertexArray.hpp>
#include <imgui.h>

#include <algorithm>
#include <cmath>
#include <format>
#include <optional>
#include <string>

using scale::px;

namespace {

constexpr const char* DEFAULT_RACERS[] = {"bubble", "insertion", "merge", "quick"};

// Colours of the active theme
const sf::Color& LANE = theme::active.lane;
const sf::Color& LANE_DONE = theme::active.laneDone;
const sf::Color& TEXT = theme::active.text;
const sf::Color& MUTED = theme::active.muted;
const sf::Color& GOLD = theme::active.gold;

ImU32 toU32(sf::Color color, std::uint8_t alpha = 255) {
	return IM_COL32(color.r, color.g, color.b, alpha);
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

// The colour of a bar in a lane: the current operation, sorted, or plain
sf::Color barColor(const SortState& state, const Event* event, int i) {
	if (event) {
		switch (event->type) {
		case EventType::Compare:
			if ((event->a == i && !(event->flags & operand::AUX_A)) ||
			    (event->b == i && !(event->flags & (operand::AUX_B | operand::CONST_B)))) {
				return theme::COMPARE;
			}
			break;
		case EventType::Swap:
			if (event->a == i || event->b == i) {
				return theme::SWAP;
			}
			break;
		case EventType::Set:
			if (event->a == i) {
				return theme::WRITE;
			}
			break;
		case EventType::AuxSet:
		case EventType::CountSet:
			if (event->b == i && event->type == EventType::AuxSet) {
				return theme::COMPARE; // the value being copied out
			}
			break;
		default:
			break;
		}
	}
	if (state.sorted[static_cast<std::size_t>(i)]) {
		return theme::SORTED;
	}
	if (i == state.pivot) {
		return theme::PIVOT;
	}
	return theme::BAR;
}

} // namespace

RaceView::RaceView() : chosen_(sortAlgorithms().size(), false) {
	for (const char* id : DEFAULT_RACERS) {
		if (const SortAlgorithm* algorithm = findSort(id)) {
			chosen_[static_cast<std::size_t>(algorithm - sortAlgorithms().data())] = true;
		}
	}
}

std::vector<const SortAlgorithm*> RaceView::racers() const {
	std::vector<const SortAlgorithm*> result;
	auto all = sortAlgorithms();
	for (std::size_t i = 0; i < all.size(); i++) {
		if (chosen_[i]) {
			result.push_back(&all[i]);
		}
	}
	return result;
}

int RaceView::maxSize() const {
	int size = 2000;
	for (const SortAlgorithm* algorithm : racers()) {
		size = std::min(size, algorithm->maxSize);
	}
	return size;
}

void RaceView::start(const std::vector<int>& input) {
	clock_.playing = false;
	clock_.accumulator = 0;
	race_.start(racers(), input);
}

void RaceView::seek(long long tick) {
	race_.prefetch(Player<SortState>::DEFAULT_LIMIT); // all totals, so seeking past the end stops there
	race_.seek(std::min(tick, race_.length()));
}

bool RaceView::controls() {
	bool changed = false;
	if (!ui::beginSection("Racers")) {
		return changed;
	}
	int count = static_cast<int>(std::ranges::count(chosen_, true));
	auto all = sortAlgorithms();
	if (ImGui::BeginTable("racers", 2)) {
		for (std::size_t i = 0; i < all.size(); i++) {
			ImGui::TableNextColumn();
			bool on = chosen_[i];
			// At most MAX_RACERS lanes; at least one stays chosen
			ImGui::BeginDisabled((!on && count >= MAX_RACERS) || (on && count <= 1));
			std::string label(all[i].name);
			if (ImGui::Checkbox(label.c_str(), &on)) {
				chosen_[i] = on;
				changed = true;
			}
			ImGui::EndDisabled();
		}
		ImGui::EndTable();
	}
	ui::hint("Choose 2 to %d. They all sort the input below.", MAX_RACERS);
	ui::endSection();
	return changed;
}

void RaceView::bar() {
	race_playback::bar(race_, clock_);
}

void RaceView::update(double seconds) {
	race_playback::update(race_, clock_, seconds);
}

bool RaceView::keyPressed(const sf::Event::KeyPressed& key) {
	return race_playback::key(race_, clock_, key);
}

Caption RaceView::caption() const {
	if (race_.laneCount() == 0) {
		return {{"Choose the racers on the left", MUTED}};
	}
	if (race_.tick() == 0) {
		return {{"Press "}, {"Play", theme::COMPARE}, {": every racer does one operation per tick"}};
	}
	// The racers that have finished, best first
	std::vector<std::size_t> done;
	for (std::size_t i = 0; i < race_.laneCount(); i++) {
		if (race_.finished(i)) {
			done.push_back(i);
		}
	}
	std::ranges::sort(done, [this](std::size_t a, std::size_t b) { return race_.place(a) < race_.place(b); });
	if (done.size() == race_.laneCount()) {
		const auto& winner = race_.lane(done.front());
		return {{"Winner: "},
		        {std::string(winner.name), GOLD},
		        {std::format(" with {} operations", race_.total(done.front()))},
		        {std::format("   ·   the last one needed {}", race_.length()), MUTED}};
	}
	Caption c{{std::format("Operation {}", race_.tick())}};
	if (done.empty()) {
		c.push_back({"   ·   nobody has finished yet", MUTED});
	} else {
		c.push_back({"   ·   first: "});
		c.push_back({std::string(race_.lane(done.front()).name), GOLD});
		c.push_back({std::format(" ({} operations)", race_.total(done.front())), MUTED});
	}
	return c;
}

void RaceView::info() {
	ui::title("Race", "Sorting");
	ui::paragraph(
	    "The racers sort the same input. One tick is one operation for each of them: a comparison, a "
	    "swap or a write (also to helper arrays). Markers such as the pivot or \"in final place\" "
	    "cost nothing. So whoever does the least work on this input finishes first.");
	ui::paragraph("Try a nearly sorted input: insertion sort, which looked slow, wins easily.");

	if (ui::beginSection("Standings")) {
		ImGuiTableFlags flags =
		    ImGuiTableFlags_Borders | ImGuiTableFlags_SizingStretchProp | ImGuiTableFlags_RowBg;
		if (ImGui::BeginTable("standings", 5, flags)) {
			ImGui::TableSetupColumn("", ImGuiTableColumnFlags_WidthFixed, px(34.f));
			ImGui::TableSetupColumn("Algorithm", ImGuiTableColumnFlags_WidthStretch, 3.f);
			ImGui::TableSetupColumn("Cmp", ImGuiTableColumnFlags_WidthStretch, 1.4f);
			ImGui::TableSetupColumn("Moves", ImGuiTableColumnFlags_WidthStretch, 1.4f);
			ImGui::TableSetupColumn("Total", ImGuiTableColumnFlags_WidthStretch, 1.6f);
			ImGui::TableHeadersRow();
			for (std::size_t i = 0; i < race_.laneCount(); i++) {
				const SortRace::Lane& lane = race_.lane(i);
				const SortState& s = lane.player.state();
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
				ImGui::TextUnformatted(std::string(lane.name).c_str());
				ImGui::TableNextColumn();
				ImGui::Text("%lld", s.comparisons);
				ImGui::TableNextColumn();
				ImGui::Text("%lld", s.swaps + s.writes + s.auxWrites);
				ImGui::TableNextColumn();
				long long total = race_.total(i);
				if (race_.limitReached(i)) {
					ImGui::TextColored(ui::WARNING, "limit");
					ImGui::SetItemTooltip("Stopped by the step limit before it finished");
				} else if (total >= 0) {
					ImGui::Text("%lld", total);
				} else {
					ImGui::TextDisabled("%lld+", lane.workAfter.back());
				}
			}
			ImGui::EndTable();
		}
		ImGui::PushTextWrapPos(0.f);
		ui::hint("Cmp = comparisons, Moves = swaps + writes, Total = operations to finish.");
		ImGui::PopTextWrapPos();
		ui::endSection();
	}

	if (ui::beginSection("Keys")) {
		ui::keys("Space", "play / pause");
		ui::keys("← →", "one operation (Shift: 10)");
		ui::keys("Home  End", "start / finish");
		ui::keys("+  -", "faster / slower");
		ui::keys("R", "new random input");
		ui::endSection();
	}
}

void RaceView::draw(sf::RenderTarget& target, sf::FloatRect area) {
	caption::draw(area, caption());
	area.position.y += caption::height();
	area.size.y -= caption::height();
	if (race_.laneCount() == 0) {
		return;
	}
	float gap = px(10.f);
	float header = px(26.f);
	auto lanes = static_cast<float>(race_.laneCount());
	float laneHeight = (area.size.y - gap * (lanes - 1.f)) / lanes;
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
	for (std::size_t i = 0; i < race_.laneCount(); i++) {
		const SortRace::Lane& lane = race_.lane(i);
		const SortState& state = lane.player.state();
		sf::FloatRect box{{area.position.x, area.position.y + static_cast<float>(i) * (laneHeight + gap)},
		                  {area.size.x, laneHeight}};
		int place = race_.place(i);
		addRect(shapes, box, place > 0 ? LANE_DONE : LANE);

		// Header: name on the left, operations and place on the right
		float pad = px(10.f);
		labels.push_back({{box.position.x + pad, box.position.y + px(5.f)},
		                  std::string(lane.name),
		                  toU32(place == 1 ? theme::readable(GOLD, place > 0 ? LANE_DONE : LANE) : TEXT),
		                  false});
		std::string status;
		if (race_.limitReached(i) && race_.finished(i)) {
			status = "stopped by the step limit";
		} else if (place > 0) {
			status = std::format("{}  ·  {} operations", race_playback::ordinal(place), race_.total(i));
		} else {
			status = std::format("{} operations", SortRace::work(state));
		}
		labels.push_back({{box.position.x + box.size.x - pad, box.position.y + px(5.f)},
		                  status,
		                  toU32(place > 0 ? TEXT : MUTED),
		                  true});

		// Progress of this racer through its run (when its total is known)
		long long total = race_.total(i);
		if (total > 0) {
			float done = std::min(1.f, static_cast<float>(SortRace::work(state)) / static_cast<float>(total));
			addRect(shapes,
			        {{box.position.x, box.position.y + header - px(3.f)}, {box.size.x * done, px(2.f)}},
			        place > 0 ? theme::SORTED : theme::FRONTIER);
		}

		// Bars
		sf::FloatRect bars{{box.position.x + pad, box.position.y + header + px(4.f)},
		                   {box.size.x - 2.f * pad, box.size.y - header - px(10.f)}};
		const auto& values = state.values;
		if (values.empty()) {
			continue;
		}
		int maxValue = std::max(1, *std::ranges::max_element(values));
		float slot = bars.size.x / static_cast<float>(values.size());
		float barGap = slot >= 4.f ? std::min(px(2.f), slot * 0.2f) : 0.f;
		const Event* event = lane.player.current();
		for (std::size_t k = 0; k < values.size(); k++) {
			float height =
			    std::max(1.f, static_cast<float>(values[k]) / static_cast<float>(maxValue) * bars.size.y);
			sf::FloatRect bar{
			    {bars.position.x + static_cast<float>(k) * slot, bars.position.y + bars.size.y - height},
			    {slot - barGap, height}};
			sf::Color color = barColor(state, event, static_cast<int>(k));
			addRect(shapes, bar, color);
			patterns::addRect(shapes, bar, color, color);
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

void RaceView::saveSettings(Settings& settings) const {
	std::string ids;
	for (const SortAlgorithm* algorithm : racers()) {
		ids += (ids.empty() ? "" : ",") + std::string(algorithm->id);
	}
	settings.set("race.algorithms", ids);
	settings.setDouble("race.speed", clock_.speed);
}

void RaceView::loadSettings(const Settings& settings) {
	clock_.speed =
	    settings.getDouble("race.speed", clock_.speed, race_playback::MIN_SPEED, race_playback::MAX_SPEED);
	std::string ids = settings.getString("race.algorithms", "");
	std::vector<bool> chosen(sortAlgorithms().size(), false);
	int count = 0;
	std::size_t from = 0;
	while (from <= ids.size() && count < MAX_RACERS) {
		std::size_t comma = std::min(ids.find(',', from), ids.size());
		if (const SortAlgorithm* algorithm = findSort(std::string_view(ids).substr(from, comma - from))) {
			auto index = static_cast<std::size_t>(algorithm - sortAlgorithms().data());
			count += chosen[index] ? 0 : 1;
			chosen[index] = true;
		}
		from = comma + 1;
	}
	if (count > 0) {
		chosen_ = chosen; // otherwise keep the defaults
	}
}
