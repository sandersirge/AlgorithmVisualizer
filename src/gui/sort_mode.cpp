#include "gui/sort_mode.hpp"

#include "core/number_input.hpp"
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
#include <cctype>
#include <cmath>
#include <format>
#include <numbers>
#include <optional>
#include <span>
#include <utility>

namespace {

// Largest value accepted in typed input (counting sort keeps one counter per value)
constexpr int MAX_CUSTOM_VALUE = 999;

const sf::Color& TEXT = theme::TEXT;
const sf::Color& MUTED = theme::MUTED;

ImU32 toU32(sf::Color color, std::uint8_t alpha = 255) {
	return IM_COL32(color.r, color.g, color.b, alpha);
}

// Two triangles for one rectangle
void addRect(sf::VertexArray& vertices, sf::FloatRect rect, sf::Color color) {
	sf::Vector2f topLeft = rect.position;
	sf::Vector2f topRight{rect.position.x + rect.size.x, rect.position.y};
	sf::Vector2f bottomLeft{rect.position.x, rect.position.y + rect.size.y};
	sf::Vector2f bottomRight = rect.position + rect.size;
	for (sf::Vector2f corner : {topLeft, topRight, bottomRight, topLeft, bottomRight, bottomLeft}) {
		vertices.append(sf::Vertex{corner, color});
	}
}

// A soft halo around a rectangle (a lifted or flashing bar): two wider, fainter rectangles
void addGlow(sf::VertexArray& vertices, sf::FloatRect rect, sf::Color color, float strength) {
	if (strength <= 0.f) {
		return;
	}
	for (auto [grow, alpha] : {std::pair{scale::px(6.f), 40.f}, std::pair{scale::px(3.f), 70.f}}) {
		sf::Color halo = color;
		halo.a = static_cast<std::uint8_t>(alpha * std::min(1.f, strength));
		addRect(vertices,
		        {rect.position - sf::Vector2f{grow, grow}, rect.size + sf::Vector2f{2 * grow, 2 * grow}},
		        halo);
	}
}

using motion::easeInOut;
using motion::easeOut;

void addTriangle(sf::VertexArray& vertices, sf::Vector2f tip, float size, sf::Color color) {
	vertices.append(sf::Vertex{tip, color});
	vertices.append(sf::Vertex{{tip.x + size * 0.6f, tip.y + size}, color});
	vertices.append(sf::Vertex{{tip.x - size * 0.6f, tip.y + size}, color});
}

// Geometry of one row of bars: slot i is at x = left + i * slot; bars stand on baseline
struct BarRow {
	sf::FloatRect area; // bars grow up to area.top, stand on area.bottom
	std::size_t count;
	float maxValue;

	float slot() const { return area.size.x / static_cast<float>(std::max<std::size_t>(1, count)); }
	float gap() const { return slot() >= 4.f ? std::min(2.f, slot() * 0.2f) : 0.f; }
	float baseline() const { return area.position.y + area.size.y; }
	float left(float position) const { return area.position.x + position * slot(); }
	float centerX(float position) const { return left(position) + (slot() - gap()) / 2.f; }
	float height(float value) const { return std::max(1.f, value / std::max(1.f, maxValue) * area.size.y); }
	float top(float value) const { return baseline() - height(value); }
};

// Font size so that text fits into a bar of the given width (at most `largest`)
float fittingSize(const std::string& text, float width, float largest) {
	ImVec2 extent = ImGui::GetFont()->CalcTextSizeA(largest, 1e9f, 0.f, text.c_str());
	return extent.x <= width ? largest : largest * width / extent.x;
}

int nextSeed(int seed) {
	return Rng(static_cast<std::uint64_t>(seed) * 7919 + 1).uniform(1, 999'999);
}

} // namespace

SortMode::SortMode() : PlayerMode("sort", 4) {
	regenerate();
}

void SortMode::saveSettings(Settings& settings) const {
	settings.set("sort.algorithm", algorithm().id);
	settings.setInt("sort.size", size_);
	settings.setInt("sort.order", distributionIndex_);
	settings.setInt("sort.seed", seed_);
	saveSpeed(settings);
	settings.setBool("sort.show_numbers", showValues_);
	settings.setBool("sort.sound", sound_);
	settings.setInt("sort.volume", volume_);
	settings.set("sort.typed_numbers", customText_.data());
	settings.set("sort.view", view_ == View::Benchmark ? "benchmark"
	                          : view_ == View::Race    ? "race"
	                                                   : "animation");
	benchmark_.saveSettings(settings);
	race_.saveSettings(settings);
}

void SortMode::loadSettings(const Settings& settings) {
	auto all = sortAlgorithms();
	std::string id = settings.getString("sort.algorithm", "");
	auto found = std::ranges::find(all, std::string_view{id}, &SortAlgorithm::id);
	if (found != all.end()) {
		algorithmIndex_ = static_cast<int>(found - all.begin());
	}
	size_ = static_cast<int>(settings.getInt("sort.size", size_, 2, 10'000));
	distributionIndex_ = static_cast<int>(settings.getInt(
	    "sort.order", distributionIndex_, 0, static_cast<long long>(std::size(ALL_DISTRIBUTIONS)) - 1));
	seed_ = static_cast<int>(settings.getInt("sort.seed", seed_, -999'999'999, 999'999'999));
	showValues_ = settings.getBool("sort.show_numbers", showValues_);
	sound_ = settings.getBool("sort.sound", sound_);
	volume_ = static_cast<int>(settings.getInt("sort.volume", volume_, 0, 100));
	std::string typed = settings.getString("sort.typed_numbers", "");
	customText_.fill('\0');
	std::copy_n(typed.begin(), std::min(typed.size(), customText_.size() - 1), customText_.begin());
	regenerate(); // clamps the size to the algorithm's limit
	loadSpeed(settings);
	benchmark_.loadSettings(settings);
	race_.loadSettings(settings);
	std::string view = settings.getString("sort.view", "animation");
	view_ = view == "benchmark" ? View::Benchmark : view == "race" ? View::Race : View::Animation;
	restartRace();
}

bool SortMode::selectAlgorithm(std::string_view id) {
	auto all = sortAlgorithms();
	for (int i = 0; i < static_cast<int>(all.size()); i++) {
		if (all[static_cast<size_t>(i)].id == id) {
			algorithmIndex_ = i;
			regenerate();
			return true;
		}
	}
	return false;
}

std::optional<Scenario> SortMode::scenario() const {
	std::size_t step = view_ == View::Animation ? player_.cursor() : 0;
	return Scenario{std::string(algorithm().id), step, SortInput{input_, showValues_}};
}

std::string SortMode::loadScenario(const Scenario& scenario, std::vector<std::string>& notes) {
	const auto* input = std::get_if<SortInput>(&scenario.input);
	if (!input) {
		return "Not a sorting scenario.";
	}
	auto all = sortAlgorithms();
	auto found = std::ranges::find(all, std::string_view{scenario.algorithm}, &SortAlgorithm::id);
	if (found != all.end()) {
		algorithmIndex_ = static_cast<int>(found - all.begin());
	} else if (!scenario.algorithm.empty()) {
		notes.push_back(
		    std::format("Unknown algorithm \"{}\": kept {}.", scenario.algorithm, algorithm().name));
	}
	// The values become typed numbers (the text box shows them when they fit)
	customValues_ = input->values;
	customInput_ = true;
	std::string text;
	for (int value : input->values) {
		text += std::format("{}{}", text.empty() ? "" : " ", value);
	}
	customText_.fill('\0');
	if (text.size() < customText_.size()) {
		std::ranges::copy(text, customText_.begin());
	}
	customMessage_.clear();
	if (std::ssize(input->values) > algorithm().maxSize) {
		notes.push_back(std::format("{} uses the first {} numbers.", algorithm().name, algorithm().maxSize));
	}
	showValues_ = input->showNumbers;
	view_ = View::Animation;
	regenerate();
	seek(scenario.step);
	return {};
}

void SortMode::regenerate() {
	int maxSize = algorithm().maxSize;
	if (customInput_) {
		input_.assign(customValues_.begin(),
		              customValues_.begin() + std::min<std::ptrdiff_t>(std::ssize(customValues_), maxSize));
		size_ = static_cast<int>(input_.size());
	} else {
		size_ = std::clamp(size_, 2, maxSize);
		input_ = makeData(size_, ALL_DISTRIBUTIONS[distributionIndex_], static_cast<std::uint64_t>(seed_));
	}
	restartRun();
	restartRace();
}

std::vector<int> SortMode::raceInput() const {
	int maxSize = race_.maxSize();
	if (customInput_) {
		return {customValues_.begin(),
		        customValues_.begin() + std::min<std::ptrdiff_t>(std::ssize(customValues_), maxSize)};
	}
	return makeData(std::clamp(size_, 2, maxSize), ALL_DISTRIBUTIONS[distributionIndex_],
	                static_cast<std::uint64_t>(seed_));
}

void SortMode::restartRace() {
	if (view_ == View::Race) {
		race_.start(raceInput());
	}
}

void SortMode::restartRun() {
	stopRun(); // the old generator reads the old tracer: drop it first
	tracer_ = std::make_unique<SortTracer>(input_);
	startRun(SortState::initial(input_), algorithm().run(*tracer_));
	scannedEvents_ = 0;
	countsUsed_ = 0;
	if (!input_.empty()) {
		auto [lo, hi] = std::ranges::minmax(input_);
		inputLo_ = lo;
		inputHi_ = hi;
	}
	soundCursor_ = player_.cursor();
	soundJumps_ = player_.jumps();
	sweep_.clear();
}

bool SortMode::applyCustomInput() {
	ParsedNumbers parsed = parseNumbers(customText_.data(), MAX_CUSTOM_VALUE);
	if (parsed.values.empty()) {
		customMessage_ = "Type whole numbers separated by spaces or commas.";
		return false;
	}
	std::vector<int>& values = parsed.values;
	bool clamped = parsed.clamped;
	bool negative = parsed.negative;
	customValues_ = values;
	customInput_ = true;
	customMessage_.clear();
	if (negative) {
		customMessage_ += "Minus signs were ignored (0..999 only). ";
	}
	if (clamped) {
		customMessage_ += "Numbers above 999 became 999. ";
	}
	if (std::ssize(values) > algorithm().maxSize) {
		customMessage_ += std::format("{} uses the first {} numbers.", algorithm().name, algorithm().maxSize);
	}
	regenerate();
	return true;
}

std::string_view SortMode::view() const {
	return view_ == View::Race ? "race" : view_ == View::Benchmark ? "benchmark" : "animation";
}

void SortMode::switchView(std::string_view to) {
	if (to == view()) {
		return;
	}
	if (to == "animation") {
		view_ = View::Animation;
	} else {
		view_ = to == "race" ? View::Race : View::Benchmark;
		player_.pause();
		if (view_ == View::Race) {
			restartRace();
		}
	}
}

void SortMode::controls() {
	// Animation | Race | Benchmark, as the web app's switch at the top of the controls
	int shown = view_ == View::Race ? 1 : view_ == View::Benchmark ? 2 : 0;
	int picked = ui::segmented("show", {"Animation", "Race", "Benchmark"}, shown,
	                           {"Watch one algorithm sort, step by step",
	                            "2 to 4 algorithms sort the same input side by side, one operation per tick",
	                            "Count the work of several algorithms for n = 8 .. 2048 and plot it"});
	if (picked >= 0) {
		switchView(picked == 1 ? "race" : picked == 2 ? "benchmark" : "animation");
	}

	if (view_ == View::Race) {
		if (race_.controls()) {
			restartRace();
		}
	}
	if (view_ != View::Race &&
	    ui::beginSection(view_ == View::Benchmark ? "Highlight" : "Algorithm", "algorithm")) {
		ImGui::SetNextItemWidth(-1.f);
		if (ImGui::BeginCombo("##algorithm", std::string(algorithm().name).c_str(),
		                      ImGuiComboFlags_HeightLarge)) {
			auto all = sortAlgorithms();
			for (int i = 0; i < static_cast<int>(all.size()); i++) {
				const auto& entry = all[static_cast<size_t>(i)];
				if (i == 0 || entry.family != all[static_cast<size_t>(i) - 1].family) {
					ImGui::SeparatorText(std::string(entry.family).c_str());
				}
				bool selected = i == algorithmIndex_;
				if (ImGui::Selectable(std::string(entry.name).c_str(), selected)) {
					algorithmIndex_ = i;
					regenerate();
				}
				if (selected) {
					ImGui::SetItemDefaultFocus();
				}
			}
			ImGui::EndCombo();
		}
		ui::endSection();
	}
	if (view_ == View::Benchmark) {
		benchmark_.controls();
		return;
	}
	int maxSize = view_ == View::Race ? race_.maxSize() : algorithm().maxSize;

	if (ui::beginSection("Input")) {
		inputSection(maxSize);
		ui::endSection();
	}

	if (view_ == View::Race) {
		if (ui::beginSection("Colours")) {
			if (ImGui::BeginTable("legend", 2)) {
				for (auto [color, label] :
				     {std::pair{theme::COMPARE, "compared"}, std::pair{theme::SWAP, "swapped"},
				      std::pair{theme::WRITE, "written"}, std::pair{theme::SORTED, "in final place"}}) {
					ImGui::TableNextColumn();
					ui::legend(color, label);
				}
				ImGui::EndTable();
			}
			ui::endSection();
		}
		return;
	}

	if (ui::beginSection("View")) {
		ui::checkbox("Numbers", &showValues_);
		ImGui::SetItemTooltip("Values on the bars and indexes below them (when the bars are wide enough).\n"
		                      "The compared, swapped or written values are always labelled.");
		ImGui::SameLine();
		motionCheckbox();
		soundCheckbox();
		ui::endSection();
	}

	if (ui::beginSection("Colours")) {
		if (ImGui::BeginTable("legend", 2)) {
			for (auto [color, label] :
			     {std::pair{theme::COMPARE, "compared"}, std::pair{theme::SWAP, "swapped"},
			      std::pair{theme::WRITE, "written"}, std::pair{theme::PIVOT, "pivot / held"},
			      std::pair{theme::SORTED, "in final place"},
			      std::pair{theme::BAR_DIMMED, "outside the range"}}) {
				ImGui::TableNextColumn();
				ui::legend(color, label);
			}
			ImGui::EndTable();
		}
		ui::endSection();
	}
}

// The Input section: the random input's size, order and seed, or the numbers typed in
void SortMode::inputSection(int maxSize) {
	if (customInput_) {
		ImGui::TextColored(ui::ACCENT, "Sorting your %zu numbers",
		                   view_ == View::Race ? raceInput().size() : input_.size());
		if (ImGui::Button("Back to random input", ImVec2{-1.f, 0.f})) {
			customInput_ = false;
			regenerate();
		}
	} else {
		ui::field("Size");
		if (ImGui::SliderInt("##size", &size_, 2, maxSize, "%d", ImGuiSliderFlags_AlwaysClamp)) {
			regenerate();
		}
		ui::field("Order");
		std::string previewText(distributionName(ALL_DISTRIBUTIONS[distributionIndex_]));
		if (ImGui::BeginCombo("##order", previewText.c_str())) {
			for (int i = 0; i < static_cast<int>(std::size(ALL_DISTRIBUTIONS)); i++) {
				std::string label(distributionName(ALL_DISTRIBUTIONS[i]));
				if (ImGui::Selectable(label.c_str(), i == distributionIndex_)) {
					distributionIndex_ = i;
					regenerate();
				}
			}
			ImGui::EndCombo();
		}
		ui::field("Seed");
		if (ImGui::InputInt("##seed", &seed_)) {
			regenerate();
		}
		if (ImGui::Button("New random input (R)", ImVec2{-1.f, 0.f})) {
			seed_ = nextSeed(seed_);
			regenerate();
		}
	}
	ui::hint("Or type your own numbers (0..999):");
	ImGui::SetNextItemWidth(-scale::px(62.f));
	bool entered = ImGui::InputTextWithHint("##custom", "e.g. 42 7 19 3 25", customText_.data(),
	                                        customText_.size(), ImGuiInputTextFlags_EnterReturnsTrue);
	ImGui::SameLine();
	if (ImGui::Button("Sort", ImVec2{-1.f, 0.f}) || entered) {
		applyCustomInput();
	}
	if (!customMessage_.empty()) {
		ImGui::PushTextWrapPos(0.f);
		ImGui::TextColored(ui::WARNING, "%s", customMessage_.c_str());
		ImGui::PopTextWrapPos();
	}
}

Caption SortMode::captionFor(const Event* event) const {
	const SortState& s = player_.state();
	auto value = [&](int i, bool aux) { return (aux ? s.aux : s.values)[static_cast<size_t>(i)]; };
	auto named = [&](int i, bool aux) {
		return std::format("{}[{}] = {}", aux ? "aux" : "a", i, value(i, aux));
	};
	if (!event) {
		return {{"Press "}, {"Play", theme::COMPARE}, {" (Space) or step with "}, {"→", theme::COMPARE}};
	}
	if (player_.atEnd()) {
		return {{"Sorted ✓", theme::SORTED},
		        {std::format("  {} comparisons, {} swaps, {} writes", s.comparisons, s.swaps,
		                     s.writes + s.auxWrites),
		         MUTED}};
	}
	switch (event->type) {
	case EventType::Compare: {
		bool auxA = event->flags & operand::AUX_A;
		bool auxB = event->flags & operand::AUX_B;
		bool held = event->flags & operand::CONST_B;
		int left = value(event->a, auxA);
		int right = held ? static_cast<int>(event->old) : value(event->b, auxB);
		const char* relation = event->value < 0 ? "<" : event->value > 0 ? ">" : "=";
		return {{"Compare "},
		        {named(event->a, auxA), theme::COMPARE},
		        {" with "},
		        {held ? std::format("held value {}", right) : named(event->b, auxB), theme::COMPARE},
		        {"   →   "},
		        {std::format("{} {} {}", left, relation, right)}};
	}
	case EventType::Swap:
		// The state is after the swap: a holds what b had
		return {{"Swap "},
		        {std::format("a[{}] = {}", event->a, value(event->b, false)), theme::SWAP},
		        {"  ↔  "},
		        {std::format("a[{}] = {}", event->b, value(event->a, false)), theme::SWAP}};
	case EventType::Set:
		if (event->b >= 0) {
			return {{"Copy "},
			        {named(event->b, true), theme::COMPARE},
			        {"  →  "},
			        {std::format("a[{}]", event->a), theme::WRITE},
			        {std::format("  (was {})", event->old), MUTED}};
		}
		return {{"Write "},
		        {std::to_string(event->value), theme::WRITE},
		        {std::format(" into a[{}]", event->a)},
		        {std::format("  (was {})", event->old), MUTED}};
	case EventType::AuxSet:
		if (event->b >= 0) {
			return {{"Copy "},
			        {named(event->b, false), theme::COMPARE},
			        {"  →  "},
			        {std::format("aux[{}]", event->a), theme::WRITE}};
		}
		return {{"Copy "},
		        {std::to_string(event->value), theme::WRITE},
		        {std::format(" into aux[{}]", event->a)},
		        {std::format("  (was {})", event->old), MUTED}};
	case EventType::CountSet:
		if (event->b >= 0) {
			return {{"Count "},
			        {named(event->b, false), theme::COMPARE},
			        {"   →   "},
			        {std::format("counts[{}] = {}", event->a, event->value), theme::WRITE}};
		}
		return {{std::format("counts[{}] = ", event->a)},
		        {std::to_string(event->value), theme::WRITE},
		        {std::format("  (was {})", event->old), MUTED}};
	case EventType::MarkSorted:
		return {{named(event->a, false), theme::SORTED}, {" is in its final place"}};
	case EventType::Pivot:
		if (event->a < 0) {
			return {{"No pivot / held value", MUTED}};
		}
		return {{"Pivot / held value: "}, {named(event->a, false), theme::PIVOT}};
	case EventType::Range:
		if (event->a < 0) {
			return {{"Back to the whole array"}};
		}
		return {{"Now working on "},
		        {std::format("a[{}..{}]", event->a, event->b), theme::BAR},
		        {std::format("  ({} values)", event->b - event->a + 1), MUTED}};
	case EventType::Call:
	case EventType::Return:
		return callCaption(*event);
	case EventType::Message:
		return {{tracer_->messages()[static_cast<size_t>(event->a)]}};
	default: // graph events do not occur in sorting
		return {};
	}
}

// Quiz questions: which values are compared or swapped next
std::string SortMode::describe(const Event& event) const {
	if (event.type == EventType::Compare) {
		std::string left = std::format("{}[{}]", event.flags & operand::AUX_A ? "aux" : "a", event.a);
		std::string right = event.flags & operand::CONST_B
		                        ? std::string("the held value")
		                        : std::format("{}[{}]", event.flags & operand::AUX_B ? "aux" : "a", event.b);
		return "compare " + left + " with " + right;
	}
	if (event.type == EventType::Swap) {
		return std::format("swap a[{}] and a[{}]", std::min(event.a, event.b), std::max(event.a, event.b));
	}
	return {};
}

void SortMode::info() {
	if (view_ == View::Race) {
		race_.info();
		return;
	}
	const SortAlgorithm& algo = algorithm();
	ui::title(algo.name, algo.family);
	ui::paragraph(algo.description);
	auto complexity = [&algo] {
		if (!ui::beginSection("Complexity")) {
			return;
		}
		ui::chips({{"Best", std::string(algo.complexity.best)},
		           {"Average", std::string(algo.complexity.average)},
		           {"Worst", std::string(algo.complexity.worst)}});
		ui::chips({{"Memory", std::string(algo.complexity.space)},
		           {"Stable", algo.stable ? "yes" : "no"},
		           {"In place", algo.inPlace ? "yes" : "no"}});
		ui::endSection();
	};
	if (view_ == View::Benchmark) {
		benchmark_.info(algo);
		complexity();
		return;
	}

	const SortState& state = player_.state();
	std::vector<std::pair<std::string, std::string>> counters{
	    {"comparisons", std::to_string(state.comparisons)},
	    {"swaps", std::to_string(state.swaps)},
	    {"writes", std::to_string(state.writes)}};
	if (algo.usesAux || algo.usesCounts) {
		counters.emplace_back("helper writes", std::to_string(state.auxWrites));
	}
	progressSections(std::move(counters));
	quizSection();
	complexity();
}

void SortMode::playback() {
	if (view_ == View::Benchmark) {
		benchmark_.bar();
	} else if (view_ == View::Race) {
		race_.bar();
	} else {
		PlayerMode::playback();
	}
}

bool SortMode::selectView(std::string_view view) {
	if (view == "benchmark") {
		view_ = View::Benchmark;
		benchmark_.runToEnd();
		return true;
	}
	if (view == "race") {
		view_ = View::Race;
		restartRace();
		return true;
	}
	view_ = View::Animation;
	return view == "animation";
}

bool SortMode::setOption(std::string_view name, std::string_view value) {
	if (name == "sound") {
		if (value != "on" && value != "off") {
			return false;
		}
		sound_ = value == "on";
		return true;
	}
	return PlayerMode::setOption(name, value);
}

void SortMode::soundCheckbox() {
	ui::checkbox("Sound", &sound_);
	ImGui::SetItemTooltip("A short tone for each comparison and write: low values sound low, high values\n"
	                      "high. At fast playback only the newest steps are heard. A sweep at the end.");
	ImGui::SameLine();
	ImGui::BeginDisabled(!sound_);
	ImGui::SetNextItemWidth(-1.f);
	ImGui::SliderInt("##volume", &volume_, 0, 100, "volume %d%%", ImGuiSliderFlags_AlwaysClamp);
	ImGui::EndDisabled();
}

void SortMode::playSound(double seconds, bool playing) {
	soundClock_ += seconds;
	std::size_t from = soundCursor_;
	std::size_t cursor = player_.cursor();
	bool jumped = player_.jumps() != soundJumps_;
	soundCursor_ = cursor;
	soundJumps_ = player_.jumps();
	if (!sound_ || jumped || cursor < from) {
		sweep_.clear(); // silent while seeking or stepping back
		return;
	}
	const SortState& state = player_.state();
	if (sound::audibleAdvance(from, cursor, playing, player_.speed(), seconds)) {
		std::span<const Event> applied(player_.history().data() + from, cursor - from);
		auto fraction = sound::newestTone(applied, state, inputLo_, inputHi_);
		double length = sound::toneSeconds(playing ? player_.speed() : StepClock::HAND_SPEED);
		if (fraction && throttle_.admit(soundClock_)) {
			synth_.play(sound::pitch(*fraction), length, volume_);
		}
		if (player_.atEnd()) {
			sweep_ = sound::sweep(state.values, inputLo_, inputHi_);
			sweepNext_ = 0;
			sweepStart_ = soundClock_ + length;
		}
	}
	// The finish sweep, one tone at a time
	constexpr double GAP = sound::SWEEP_SECONDS / sound::SWEEP_TONES;
	while (sweepNext_ < sweep_.size() && soundClock_ >= sweepStart_ + GAP * static_cast<double>(sweepNext_)) {
		synth_.play(sound::pitch(sweep_[sweepNext_++]), sound::SWEEP_TONE, volume_);
	}
}

void SortMode::seek(std::size_t step) {
	if (view_ == View::Race) {
		race_.seek(static_cast<long long>(step));
	} else {
		PlayerMode::seek(step);
	}
}

void SortMode::update(double seconds) {
	if (view_ == View::Benchmark) {
		benchmark_.update(seconds);
		return;
	}
	if (view_ == View::Race) {
		race_.update(seconds);
		return;
	}
	bool wasPlaying = player_.playing();
	updatePlayer(seconds);
	playSound(seconds, wasPlaying || player_.playing());
	// The counts strip shows the entries the algorithm uses (10 digits, sqrt(n) buckets, max + 1 keys)
	const auto& history = player_.history();
	for (; scannedEvents_ < history.size(); scannedEvents_++) {
		const Event& event = history[scannedEvents_];
		if (event.type == EventType::CountSet) {
			countsUsed_ = std::max(countsUsed_, event.a + 1);
		}
	}
}

bool SortMode::keyPressed(const sf::Event::KeyPressed& key) {
	if (view_ == View::Benchmark) {
		if (key.code == sf::Keyboard::Key::R) {
			benchmark_.start();
			return true;
		}
		if (key.code == sf::Keyboard::Key::Space) {
			benchmark_.toggleRunning();
			return true;
		}
		return false;
	}
	if (view_ == View::Race && key.code != sf::Keyboard::Key::R) {
		return race_.keyPressed(key);
	}
	if (key.code == sf::Keyboard::Key::R) {
		customInput_ = false;
		seed_ = nextSeed(seed_);
		regenerate();
		return true;
	}
	return playbackKey(key);
}

void SortMode::draw(sf::RenderTarget& target, sf::FloatRect area) {
	if (view_ == View::Benchmark) {
		benchmark_.draw(area, algorithm());
		return;
	}
	if (view_ == View::Race) {
		race_.draw(target, area);
		return;
	}
	const SortAlgorithm& algo = algorithm();
	const SortState& state = player_.state();
	const Event* event = player_.current();
	// The step being animated (just applied, or just undone when stepping back) and how far it is
	syncMotion();
	const Event* moving = animatedEvent();
	bool forward = motion_.forward();
	float t = moving ? static_cast<float>(motion_.progress()) : 1.f;
	float ease = easeInOut(t);
	float out = easeOut(t);
	auto movingIs = [&](EventType type) { return moving && moving->type == type; };
	// A value copied between the array and aux flies from one strip to the other
	bool flightFromAux = movingIs(EventType::Set) && forward && algo.usesAux && moving->b >= 0;
	bool flightToAux = movingIs(EventType::AuxSet) && forward && moving->b >= 0;

	caption::draw(area, captionFor(event));
	area.position.y += caption::height();
	area.size.y -= caption::height();

	// The bars on top; the helper strips (aux, counts) below them
	enum class Strip { Values, Aux, Counts };
	std::vector<std::pair<Strip, float>> strips{{Strip::Values, 1.f}};
	if (algo.usesAux) {
		strips.emplace_back(Strip::Aux, 0.3f);
	}
	if (algo.usesCounts) {
		strips.emplace_back(Strip::Counts, 0.22f);
	}
	using scale::px;
	const float STRIP_GAP = px(34.f);
	const float POINTER_ROW = px(50.f); // indexes, the range bracket and pointers under the bars
	const float LABEL_ROOM = px(36.f);  // values (and the compare bracket) above the tallest bar
	float weights = 0;
	for (const auto& strip : strips) {
		weights += strip.second;
	}
	float available = area.size.y - STRIP_GAP * static_cast<float>(strips.size() - 1) - POINTER_ROW;

	auto highlighted = [&](int i, Strip strip) -> std::optional<sf::Color> {
		if (!event) {
			return std::nullopt;
		}
		bool aux = strip == Strip::Aux;
		switch (event->type) {
		case EventType::Compare:
			if (strip != Strip::Counts && ((event->a == i && aux == bool(event->flags & operand::AUX_A)) ||
			                               (event->b == i && !(event->flags & operand::CONST_B) &&
			                                aux == bool(event->flags & operand::AUX_B)))) {
				return theme::COMPARE;
			}
			break;
		case EventType::Swap:
			if (strip == Strip::Values && (event->a == i || event->b == i)) {
				return theme::SWAP;
			}
			break;
		case EventType::Set:
			if (strip == Strip::Values && event->a == i) {
				return theme::WRITE;
			}
			if (strip == Strip::Aux && event->b == i) {
				return theme::COMPARE; // where the written value comes from
			}
			break;
		case EventType::AuxSet:
			if (strip == Strip::Aux && event->a == i) {
				return theme::WRITE;
			}
			if (strip == Strip::Values && event->b == i) {
				return theme::COMPARE;
			}
			break;
		case EventType::CountSet:
			if (strip == Strip::Counts && event->a == i) {
				return theme::WRITE;
			}
			if (strip == Strip::Values && event->b == i) {
				return theme::COMPARE; // the value whose key is being counted
			}
			break;
		default:
			break;
		}
		return std::nullopt;
	};

	ImDrawList* text = ImGui::GetBackgroundDrawList();
	float fontSize = ImGui::GetFontSize();
	sf::VertexArray shapes(sf::PrimitiveType::Triangles);
	// Bars in flight, drawn over everything else: swapped bars, values copied between array and aux
	sf::VertexArray flying(sf::PrimitiveType::Triangles);
	std::optional<BarRow> valuesRow; // where the array and aux bars are, for a flying copy
	std::optional<BarRow> auxRow;
	float y = area.position.y;
	for (const auto& [strip, weight] : strips) {
		float stripHeight = available * weight / weights + (strip == Strip::Values ? POINTER_ROW : 0.f);
		sf::FloatRect stripArea{{area.position.x, y}, {area.size.x, stripHeight}};
		y += stripHeight + STRIP_GAP;
		if (strip != Strip::Values) {
			sf::RectangleShape line({area.size.x, 1.f});
			line.setPosition({area.position.x, stripArea.position.y - STRIP_GAP / 2.f});
			line.setFillColor(theme::BAR_DIMMED);
			target.draw(line);
			const char* label = strip == Strip::Aux ? "aux (helper array)" : "counts";
			text->AddText({area.position.x, stripArea.position.y - STRIP_GAP / 2.f + px(2.f)}, toU32(MUTED),
			              label);
		}

		// What this strip shows
		const std::vector<int>* values = &state.values;
		std::vector<int> counts;
		if (strip == Strip::Aux) {
			values = &state.aux;
		} else if (strip == Strip::Counts) {
			counts.assign(state.counts.begin(), state.counts.begin() + countsUsed_);
			values = &counts;
		}
		std::size_t count = values->size();
		if (count == 0) {
			continue;
		}
		float maxValue = 1.f;
		for (int value : *values) {
			maxValue = std::max(maxValue, static_cast<float>(value));
		}
		sf::FloatRect barsArea = stripArea;
		barsArea.position.y += LABEL_ROOM;
		barsArea.size.y -= LABEL_ROOM + (strip == Strip::Values ? POINTER_ROW : 0.f);
		BarRow row{barsArea, count, maxValue};
		if (strip == Strip::Values) {
			valuesRow = row;
		} else if (strip == Strip::Aux) {
			auxRow = row;
		}

		// Where each entry is drawn: its slot (fractional while travelling), its value (growing or
		// shrinking while written) and how far it is lifted out of the row
		std::vector<float> slotOf(count);
		std::vector<float> valueOf(count);
		std::vector<float> liftOf(count, 0.f);
		std::vector<bool> inFlight(count, false);
		for (std::size_t i = 0; i < count; i++) {
			slotOf[i] = static_cast<float>(i);
			valueOf[i] = static_cast<float>((*values)[i]);
		}
		auto inside = [count](int i) { return i >= 0 && static_cast<std::size_t>(i) < count; };
		if (strip == Strip::Values && movingIs(EventType::Swap) && inside(moving->a) && inside(moving->b)) {
			// The two bars change places along arcs, one over and one under
			auto a = static_cast<std::size_t>(moving->a);
			auto b = static_cast<std::size_t>(moving->b);
			float distance = std::abs(static_cast<float>(moving->a - moving->b));
			float lift = std::min(px(70.f), row.area.size.y * 0.18f + distance * row.slot() * 0.15f);
			float arc = std::sin(std::numbers::pi_v<float> * ease) * lift;
			slotOf[a] = static_cast<float>(b) + (static_cast<float>(a) - static_cast<float>(b)) * ease;
			slotOf[b] = static_cast<float>(a) + (static_cast<float>(b) - static_cast<float>(a)) * ease;
			liftOf[a] = -arc;
			liftOf[b] = arc * 0.35f;
			inFlight[a] = inFlight[b] = true;
		}
		if (strip == Strip::Values && movingIs(EventType::Set) && inside(moving->a)) {
			auto a = static_cast<std::size_t>(moving->a);
			if (flightFromAux) {
				valueOf[a] = -1.f; // flies in from aux (drawn below)
			} else {
				// A plain write grows or shrinks the bar to its new height
				auto from = static_cast<float>(forward ? moving->old : moving->value);
				valueOf[a] = std::min(maxValue, from + (valueOf[a] - from) * out);
			}
		}
		if (strip == Strip::Counts && movingIs(EventType::CountSet) && forward && inside(moving->a)) {
			auto a = static_cast<std::size_t>(moving->a);
			auto from = static_cast<float>(moving->old);
			valueOf[a] = std::min(maxValue, from + (valueOf[a] - from) * out);
		}

		sf::VertexArray bars(sf::PrimitiveType::Triangles);
		float barWidth = row.slot() - row.gap();
		for (std::size_t i = 0; i < count; i++) {
			if (valueOf[i] < 0.f) {
				continue;
			}
			int index = static_cast<int>(i);
			sf::Color color = strip == Strip::Values ? theme::BAR : theme::AUX;
			auto highlight = highlighted(index, strip);
			if (highlight) {
				color = *highlight;
			} else if (strip == Strip::Values) {
				if (index == state.pivot) {
					color = theme::PIVOT;
				} else if (state.sorted[i]) {
					// A bar that reaches its final place turns green
					bool sweeping = movingIs(EventType::MarkSorted) && forward && moving->a == index;
					color = sweeping ? motion::mix(theme::BAR, theme::SORTED, out) : theme::SORTED;
				} else if (state.rangeLo >= 0 && (index < state.rangeLo || index > state.rangeHi)) {
					color = theme::BAR_DIMMED;
				}
			}
			if (strip == Strip::Aux && movingIs(EventType::AuxSet) && forward && moving->a == index) {
				color.a = static_cast<std::uint8_t>(255.f * out); // fades in as the copy lands
			}
			float v = valueOf[i];
			sf::FloatRect rect{{row.left(slotOf[i]), row.top(v) + liftOf[i]}, {barWidth, row.height(v)}};
			if (inFlight[i]) {
				addGlow(flying, rect, color, 0.8f);
				addRect(flying, rect, color);
				patterns::addRect(flying, rect, color, color);
				continue;
			}
			if (highlight && movingIs(EventType::Compare) && strip != Strip::Counts) {
				addGlow(bars, rect, *highlight, 1.f - out); // a flash as the two are compared
			}
			addRect(bars, rect, color);
			patterns::addRect(bars, rect, color, color);
		}
		target.draw(bars);

		// Numbers: every value when the bars are wide enough, the highlighted ones always
		float slot = barWidth;
		bool allValues = showValues_ && slot >= px(14.f);
		for (std::size_t i = 0; i < count; i++) {
			auto highlight = highlighted(static_cast<int>(i), strip);
			if ((!allValues || (strip == Strip::Aux && (*values)[i] == 0)) && !highlight) {
				continue; // unused helper slots are 0: no label
			}
			if (valueOf[i] < 0.f) {
				continue; // still in flight
			}
			std::string label = std::to_string((*values)[i]);
			float size = highlight ? fontSize : fittingSize(label, slot - 2.f, fontSize * 0.85f);
			ImVec2 center{row.centerX(slotOf[i]), row.top(valueOf[i]) + liftOf[i] - size / 2.f - px(3.f)};
			caption::label(center, label, highlight ? toU32(*highlight) : toU32(TEXT, 210), size,
			               highlight.has_value());
		}

		float base = row.baseline();
		if (strip == Strip::Counts && showValues_ && slot >= px(12.f)) {
			// Which key / digit / bucket each counter is for
			for (std::size_t i = 0; i < count; i++) {
				caption::label({row.centerX(static_cast<float>(i)), base + px(9.f)}, std::to_string(i),
				               toU32(MUTED), fittingSize(std::to_string(i), slot, fontSize * 0.75f), false);
			}
		}
		if (strip != Strip::Values) {
			continue;
		}

		// Compare: a bracket over the two bars with the outcome, dropping into place
		if (event && event->type == EventType::Compare &&
		    !(event->flags & (operand::AUX_A | operand::AUX_B | operand::CONST_B)) && inside(event->a) &&
		    inside(event->b) && event->a != event->b) {
			float settle = event == moving ? out : 1.f;
			float xa = row.centerX(static_cast<float>(event->a));
			float xb = row.centerX(static_cast<float>(event->b));
			float top = std::min(row.top(valueOf[static_cast<size_t>(event->a)]),
			                     row.top(valueOf[static_cast<size_t>(event->b)]));
			float by = std::max(top - fontSize - px(14.f), stripArea.position.y) - (1.f - settle) * px(10.f);
			sf::Color color = theme::COMPARE;
			color.a = static_cast<std::uint8_t>(255.f * std::max(0.35f, settle));
			float thick = std::max(1.f, px(2.f));
			float left = std::min(xa, xb);
			addRect(shapes, {{left, by}, {std::abs(xb - xa), thick}}, color);
			addRect(shapes, {{xa - thick / 2.f, by}, {thick, px(7.f)}}, color);
			addRect(shapes, {{xb - thick / 2.f, by}, {thick, px(7.f)}}, color);
			// value = sign of a - b; written left to right
			int sign = static_cast<int>(event->value) * (event->a < event->b ? 1 : -1);
			const char* relation = sign < 0 ? "<" : sign > 0 ? ">" : "=";
			caption::label({(xa + xb) / 2.f, by - fontSize * 0.55f}, relation, toU32(theme::COMPARE, color.a),
			               fontSize, true);
		}

		// Indexes, pointers to the highlighted bars and the pivot, and the active range
		if (showValues_ && slot >= px(20.f)) {
			for (std::size_t i = 0; i < count; i++) {
				std::string index = std::to_string(i);
				caption::label({row.centerX(static_cast<float>(i)), base + px(9.f)}, index, toU32(MUTED, 200),
				               std::max(px(11.f), fittingSize(index, slot, fontSize * 0.75f)), false);
			}
		}
		auto pointer = [&](float position, sf::Color color, const std::string& label) {
			float x = row.centerX(position);
			addTriangle(shapes, {x, base + px(25.f)}, px(8.f), color);
			if (!label.empty()) {
				caption::label({x, base + px(42.f)}, label, toU32(theme::readable(color, theme::CANVAS)),
				               fontSize * 0.8f, false);
			}
		};
		if (state.rangeLo >= 0) {
			// A new range slides over from the previous one
			auto lo = static_cast<float>(state.rangeLo);
			auto hi = static_cast<float>(state.rangeHi);
			if (movingIs(EventType::Range) && forward && pairFirst(moving->old) >= 0) {
				auto oldLo = static_cast<float>(pairFirst(moving->old));
				auto oldHi = static_cast<float>(pairSecond(moving->old));
				lo = oldLo + (lo - oldLo) * ease;
				hi = oldHi + (hi - oldHi) * ease;
			}
			float x0 = row.left(lo);
			float x1 = row.left(hi) + slot;
			float thick = std::max(1.f, px(2.f));
			addRect(shapes, {{x0, base + px(19.f)}, {x1 - x0, thick}}, theme::BAR);
			addRect(shapes, {{x0, base + px(16.f)}, {thick, px(5.f)}}, theme::BAR);
			addRect(shapes, {{x1 - thick, base + px(16.f)}, {thick, px(5.f)}}, theme::BAR);
		}
		// The call stack row under the mouse: the range that call works on, in the accent colour
		if (hoveredFrame_ >= 0 && static_cast<size_t>(hoveredFrame_) < state.frames.size()) {
			const Frame& frame = state.frames[static_cast<size_t>(hoveredFrame_)];
			auto [lo, hi] = algo.calls[static_cast<size_t>(frame.kind)].rangeOf(frame);
			if (lo >= 0 && hi >= lo && hi < static_cast<int>(count)) {
				float x0 = row.left(static_cast<float>(lo));
				float x1 = row.left(static_cast<float>(hi)) + slot;
				float thick = std::max(2.f, px(3.f));
				addRect(shapes, {{x0, base + px(23.f)}, {x1 - x0, thick}}, theme::CALL_HOVER);
				addRect(shapes, {{x0, base + px(14.f)}, {thick, px(12.f)}}, theme::CALL_HOVER);
				addRect(shapes, {{x1 - thick, base + px(14.f)}, {thick, px(12.f)}}, theme::CALL_HOVER);
			}
		}
		if (state.pivot >= 0) {
			// A new pivot: the marker slides over from the previous one
			auto position = static_cast<float>(state.pivot);
			if (movingIs(EventType::Pivot) && forward && moving->old >= 0) {
				auto old = static_cast<float>(moving->old);
				position = old + (position - old) * ease;
			}
			pointer(position, theme::PIVOT, slot >= px(40.f) ? "pivot" : "");
		}
		if (event) {
			auto mark = [&](int i, sf::Color color) {
				if (inside(i)) {
					pointer(static_cast<float>(i), color, std::to_string(i));
				}
			};
			switch (event->type) {
			case EventType::Compare:
				if (!(event->flags & operand::AUX_A)) {
					mark(event->a, theme::COMPARE);
				}
				if (!(event->flags & (operand::AUX_B | operand::CONST_B))) {
					mark(event->b, theme::COMPARE);
				}
				break;
			case EventType::Swap:
				mark(event->a, theme::SWAP);
				mark(event->b, theme::SWAP);
				break;
			case EventType::Set:
				mark(event->a, theme::WRITE);
				break;
			case EventType::AuxSet:
				mark(event->b, theme::COMPARE);
				break;
			case EventType::CountSet:
				mark(event->b, theme::COMPARE);
				break;
			default:
				break;
			}
		}
	}
	target.draw(shapes);

	// The copied value on its way from aux to the array (or back), drawn over both strips
	if ((flightFromAux || flightToAux) && valuesRow && auxRow) {
		const BarRow& source = flightFromAux ? *auxRow : *valuesRow;
		const BarRow& goal = flightFromAux ? *valuesRow : *auxRow;
		auto from = static_cast<float>(moving->b);
		auto to = static_cast<float>(moving->a);
		auto v = static_cast<float>(moving->value);
		sf::FloatRect start{{source.left(from), source.top(v)},
		                    {source.slot() - source.gap(), source.height(v)}};
		sf::FloatRect end{{goal.left(to), goal.top(v)}, {goal.slot() - goal.gap(), goal.height(v)}};
		auto lerp = [ease](float a, float b) { return a + (b - a) * ease; };
		sf::FloatRect rect{{lerp(start.position.x, end.position.x), lerp(start.position.y, end.position.y)},
		                   {lerp(start.size.x, end.size.x), lerp(start.size.y, end.size.y)}};
		sf::Color color = theme::WRITE;
		color.a = 220;
		addGlow(flying, rect, theme::WRITE, 0.8f);
		addRect(flying, rect, color);
	}
	target.draw(flying);
}
