#include "gui/sort_mode.hpp"

#include "gui/playback.hpp"
#include "gui/theme.hpp"

#include <SFML/Graphics/RectangleShape.hpp>
#include <SFML/Graphics/VertexArray.hpp>
#include <imgui.h>

#include <algorithm>
#include <format>

namespace {

// Two triangles for one bar
void addBar(sf::VertexArray& vertices, sf::FloatRect rect, sf::Color color) {
	sf::Vector2f topLeft = rect.position;
	sf::Vector2f topRight{rect.position.x + rect.size.x, rect.position.y};
	sf::Vector2f bottomLeft{rect.position.x, rect.position.y + rect.size.y};
	sf::Vector2f bottomRight = rect.position + rect.size;
	for (sf::Vector2f corner : {topLeft, topRight, bottomRight, topLeft, bottomRight, bottomLeft}) {
		vertices.append(sf::Vertex{corner, color});
	}
}

// Draws values as bars standing on the bottom edge of area; colorOf(i) picks each bar's colour
template <typename ColorOf>
void drawBars(sf::RenderTarget& target, sf::FloatRect area, const std::vector<int>& values, int maxValue,
              ColorOf colorOf) {
	if (values.empty()) {
		return;
	}
	sf::VertexArray vertices(sf::PrimitiveType::Triangles);
	float slot = area.size.x / static_cast<float>(values.size());
	float gap = slot >= 4.f ? std::min(2.f, slot * 0.2f) : 0.f;
	float scale = area.size.y / static_cast<float>(std::max(1, maxValue));
	for (size_t i = 0; i < values.size(); i++) {
		float height = std::max(1.f, static_cast<float>(values[i]) * scale);
		sf::FloatRect bar{
		    {area.position.x + static_cast<float>(i) * slot, area.position.y + area.size.y - height},
		    {slot - gap, height}};
		addBar(vertices, bar, colorOf(static_cast<int>(i)));
	}
	target.draw(vertices);
}

void helpMarker(const char* text) {
	ImGui::SameLine();
	ImGui::TextDisabled("(?)");
	ImGui::SetItemTooltip("%s", text);
}

} // namespace

SortMode::SortMode() {
	player_.setSpeed(40);
	regenerate();
}

void SortMode::regenerate() {
	size_ = std::clamp(size_, 2, algorithm().maxSize);
	input_ = makeData(size_, ALL_DISTRIBUTIONS[distributionIndex_], static_cast<std::uint64_t>(seed_));
	restartRun();
}

void SortMode::restartRun() {
	double speed = player_.speed();
	player_.clear(); // the old generator reads the old tracer: drop it first
	tracer_ = std::make_unique<SortTracer>(input_);
	player_.load(SortState::initial(input_), algorithm().run(*tracer_));
	player_.setSpeed(speed);
}

void SortMode::controls() {
	ImGui::SeparatorText("Algorithm");
	ImGui::SetNextItemWidth(-1.f);
	if (ImGui::BeginCombo("##algorithm", std::string(algorithm().name).c_str(),
	                      ImGuiComboFlags_HeightLarge)) {
		auto all = sortAlgorithms();
		for (int i = 0; i < static_cast<int>(all.size()); i++) {
			bool selected = i == algorithmIndex_;
			if (ImGui::Selectable(std::string(all[static_cast<size_t>(i)].name).c_str(), selected)) {
				algorithmIndex_ = i;
				regenerate();
			}
			if (selected) {
				ImGui::SetItemDefaultFocus();
			}
		}
		ImGui::EndCombo();
	}

	ImGui::SeparatorText("Input");
	ImGui::SetNextItemWidth(-90.f);
	if (ImGui::SliderInt("Size", &size_, 2, algorithm().maxSize, "%d", ImGuiSliderFlags_AlwaysClamp)) {
		regenerate();
	}
	ImGui::SetNextItemWidth(-90.f);
	std::string previewText(distributionName(ALL_DISTRIBUTIONS[distributionIndex_]));
	if (ImGui::BeginCombo("Order", previewText.c_str())) {
		for (int i = 0; i < static_cast<int>(std::size(ALL_DISTRIBUTIONS)); i++) {
			std::string label(distributionName(ALL_DISTRIBUTIONS[i]));
			if (ImGui::Selectable(label.c_str(), i == distributionIndex_)) {
				distributionIndex_ = i;
				regenerate();
			}
		}
		ImGui::EndCombo();
	}
	ImGui::SetNextItemWidth(-90.f);
	if (ImGui::InputInt("Seed", &seed_)) {
		regenerate();
	}
	if (ImGui::Button("New random input (R)", ImVec2{-1.f, 0.f})) {
		seed_ = static_cast<int>(Rng(static_cast<std::uint64_t>(seed_) * 7919 + 1).uniform(1, 999'999));
		regenerate();
	}

	ImGui::SeparatorText("Colours");
	auto legend = [](sf::Color color, const char* label) {
		ImGui::ColorButton(label, ImVec4{color.r / 255.f, color.g / 255.f, color.b / 255.f, 1.f},
		                   ImGuiColorEditFlags_NoTooltip, ImVec2{14.f, 14.f});
		ImGui::SameLine();
		ImGui::TextUnformatted(label);
	};
	legend(theme::COMPARE, "compared");
	legend(theme::SWAP, "swapped");
	legend(theme::WRITE, "written");
	legend(theme::PIVOT, "pivot / held value");
	legend(theme::SORTED, "in final place");
	legend(theme::BAR_DIMMED, "outside the active range");

	ImGui::SeparatorText("Keys");
	ImGui::TextWrapped(
	    "Space play/pause, Left/Right step, Home restart, End finish, +/- speed, R new input.");
}

std::string SortMode::describe(const Event& event) const {
	auto side = [&](int index, bool aux) { return std::format("{}[{}]", aux ? "aux" : "a", index); };
	switch (event.type) {
	case EventType::Compare: {
		std::string right = (event.flags & operand::CONST_B) ? std::format("held value {}", event.old)
		                                                     : side(event.b, event.flags & operand::AUX_B);
		const char* relation = event.value < 0 ? "<" : event.value > 0 ? ">" : "=";
		return std::format("Compare {} {} {}", side(event.a, event.flags & operand::AUX_A), relation, right);
	}
	case EventType::Swap:
		return std::format("Swap a[{}] and a[{}]", event.a, event.b);
	case EventType::Set:
		return std::format("Write a[{}] = {} (was {})", event.a, event.value, event.old);
	case EventType::AuxSet:
		return std::format("Write aux[{}] = {} (was {})", event.a, event.value, event.old);
	case EventType::MarkSorted:
		return std::format("a[{}] is in its final place", event.a);
	case EventType::Pivot:
		return event.a < 0 ? std::string("No pivot") : std::format("Pivot / held value: a[{}]", event.a);
	case EventType::Range:
		return event.a < 0 ? std::string("Whole array")
		                   : std::format("Working on a[{}..{}]", event.a, event.b);
	case EventType::Message:
		return tracer_->messages()[static_cast<size_t>(event.a)];
	}
	return {};
}

void SortMode::info() {
	const SortAlgorithm& algo = algorithm();
	ImGui::SeparatorText(std::string(algo.name).c_str());
	ImGui::TextWrapped("%s", std::string(algo.description).c_str());

	if (ImGui::BeginTable("complexity", 4, ImGuiTableFlags_Borders | ImGuiTableFlags_SizingStretchSame)) {
		for (const char* header : {"Best", "Average", "Worst", "Space"}) {
			ImGui::TableSetupColumn(header);
		}
		ImGui::TableHeadersRow();
		ImGui::TableNextRow();
		for (std::string_view cell :
		     {algo.complexity.best, algo.complexity.average, algo.complexity.worst, algo.complexity.space}) {
			ImGui::TableNextColumn();
			ImGui::TextUnformatted(cell.data(), cell.data() + cell.size());
		}
		ImGui::EndTable();
	}
	ImGui::Text("Stable: %s    In place: %s", algo.stable ? "yes" : "no", algo.inPlace ? "yes" : "no");

	ImGui::SeparatorText("Counters");
	const SortState& state = player_.state();
	ImGui::Text("Comparisons: %lld", state.comparisons);
	ImGui::Text("Swaps:       %lld", state.swaps);
	ImGui::Text("Writes:      %lld", state.writes);
	if (algo.usesAux) {
		ImGui::Text("Aux writes:  %lld", state.auxWrites);
	}

	ImGui::SeparatorText("Step");
	const Event* current = player_.current();
	if (current) {
		ImGui::TextWrapped("%s", describe(*current).c_str());
	} else {
		ImGui::TextDisabled("Not started: press Play or Right.");
	}
	if (player_.atEnd()) {
		ImGui::TextColored(ImVec4{0.4f, 0.8f, 0.5f, 1.f}, "Sorted in %zu steps.", player_.recorded());
	}

	ImGui::SeparatorText("Pseudocode");
	int line = current ? current->line : -1;
	for (int i = 0; i < static_cast<int>(algo.pseudocode.size()); i++) {
		std::string text(algo.pseudocode[static_cast<size_t>(i)]);
		ImGui::PushID(i);
		ImGui::Selectable(text.c_str(), i == line, ImGuiSelectableFlags_None);
		ImGui::PopID();
	}
	helpMarker("The highlighted line produced the current step.");
}

void SortMode::playback() {
	playback::bar(player_);
}

void SortMode::update(double seconds) {
	player_.update(seconds);
	player_.prefetch(playback::PREFETCH_PER_FRAME);
}

bool SortMode::keyPressed(const sf::Event::KeyPressed& key) {
	if (key.code == sf::Keyboard::Key::R) {
		seed_ = static_cast<int>(Rng(static_cast<std::uint64_t>(seed_) * 7919 + 1).uniform(1, 999'999));
		regenerate();
		return true;
	}
	return playback::shortcut(player_, key);
}

void SortMode::draw(sf::RenderTarget& target, sf::FloatRect area) {
	const SortAlgorithm& algo = algorithm();
	const SortState& state = player_.state();
	const Event* event = player_.current();

	sf::FloatRect barsArea = area;
	sf::FloatRect auxArea;
	if (algo.usesAux) {
		float auxHeight = area.size.y * 0.25f;
		barsArea.size.y -= auxHeight + 20.f;
		auxArea = {{area.position.x, area.position.y + area.size.y - auxHeight}, {area.size.x, auxHeight}};
	}

	int maxValue = 1;
	for (int value : state.values) {
		maxValue = std::max(maxValue, value);
	}

	auto highlighted = [&](int i, bool aux) -> std::optional<sf::Color> {
		if (!event) {
			return std::nullopt;
		}
		switch (event->type) {
		case EventType::Compare:
			if ((event->a == i && aux == bool(event->flags & operand::AUX_A)) ||
			    (event->b == i && !(event->flags & operand::CONST_B) &&
			     aux == bool(event->flags & operand::AUX_B))) {
				return theme::COMPARE;
			}
			break;
		case EventType::Swap:
			if (!aux && (event->a == i || event->b == i)) {
				return theme::SWAP;
			}
			break;
		case EventType::Set:
			if (!aux && event->a == i) {
				return theme::WRITE;
			}
			break;
		case EventType::AuxSet:
			if (aux && event->a == i) {
				return theme::WRITE;
			}
			break;
		default:
			break;
		}
		return std::nullopt;
	};

	drawBars(target, barsArea, state.values, maxValue, [&](int i) {
		if (auto color = highlighted(i, false)) {
			return *color;
		}
		if (i == state.pivot) {
			return theme::PIVOT;
		}
		if (state.sorted[static_cast<size_t>(i)]) {
			return theme::SORTED;
		}
		if (state.rangeLo >= 0 && (i < state.rangeLo || i > state.rangeHi)) {
			return theme::BAR_DIMMED;
		}
		return theme::BAR;
	});

	if (algo.usesAux) {
		sf::RectangleShape line({auxArea.size.x, 1.f});
		line.setPosition({auxArea.position.x, auxArea.position.y - 10.f});
		line.setFillColor(theme::BAR_DIMMED);
		target.draw(line);
		int auxMax = 1;
		for (int value : state.aux) {
			auxMax = std::max(auxMax, value);
		}
		drawBars(target, auxArea, state.aux, auxMax,
		         [&](int i) { return highlighted(i, true).value_or(theme::AUX); });
	}
}
