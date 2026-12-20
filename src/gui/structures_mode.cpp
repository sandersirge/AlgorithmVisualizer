// The data structures tab: settings, the structure list, the operation list, runs and captions
#include "gui/structures_mode.hpp"

#include "core/random.hpp"
#include "gui/playback.hpp"
#include "gui/scale.hpp"
#include "gui/theme.hpp"
#include "gui/ui.hpp"

#include <imgui.h>

#include <algorithm>
#include <charconv>
#include <cstdint>
#include <format>
#include <span>

using scale::px;

namespace {

const sf::Color& MUTED = theme::MUTED;

int nextSeed(int seed) {
	return Rng(static_cast<std::uint64_t>(seed) * 7919 + 1).uniform(1, 999'999);
}

bool isHash(StructureKind kind) {
	return kind == StructureKind::HashChaining || kind == StructureKind::HashProbing;
}

const char* hint(StructureKind kind) {
	switch (kind) {
	case StructureKind::Heap:
		return "e.g. build 9 4 7 1, insert 3, extract";
	case StructureKind::UnionFind:
		return "e.g. union 1 2, union 3 4, find 2";
	default:
		return "e.g. insert 50 30 70, delete 30, find 70";
	}
}

const char* relation(long long sign) {
	return sign < 0 ? "<" : sign > 0 ? ">" : "=";
}

} // namespace

StructuresMode::StructuresMode() : PlayerMode("structures", 3) {
	structure_ = &dataStructures()[0];
	selectAlgorithm("avl");
}

bool StructuresMode::selectAlgorithm(std::string_view id) {
	const DataStructure* found = findDataStructure(id);
	if (!found) {
		return false;
	}
	structure_ = found;
	// Typed operations stay when they suit the new structure
	if (typed_ && applyTyped(appliedText_)) {
		return true;
	}
	typed_ = false;
	typedMessage_.clear();
	regenerate();
	return true;
}

bool StructuresMode::setOption(std::string_view name, std::string_view value) {
	if (name == "ops") {
		typedText_.fill('\0');
		std::copy_n(value.begin(), std::min(value.size(), typedText_.size() - 1), typedText_.begin());
		return applyTyped(typedText_.data());
	}
	if (name == "size" || name == "seed") {
		int number = 0;
		auto [end, error] = std::from_chars(value.data(), value.data() + value.size(), number);
		if (error != std::errc{} || end != value.data() + value.size()) {
			return false;
		}
		if (name == "size") {
			size_ = std::clamp(number, MIN_SIZE, MAX_SIZE);
		} else {
			seed_ = std::clamp(number, 1, 999'999);
		}
		typed_ = false;
		regenerate();
		return true;
	}
	return PlayerMode::setOption(name, value);
}

void StructuresMode::saveSettings(Settings& settings) const {
	settings.set("structures.algorithm", structure_->id);
	settings.setInt("structures.size", size_);
	settings.setInt("structures.seed", seed_);
	settings.set("structures.typed", typed_ ? appliedText_ : std::string(typedText_.data()));
	settings.setBool("structures.use_typed", typed_);
	saveSpeed(settings);
}

void StructuresMode::loadSettings(const Settings& settings) {
	size_ = static_cast<int>(settings.getInt("structures.size", size_, MIN_SIZE, MAX_SIZE));
	seed_ = static_cast<int>(settings.getInt("structures.seed", seed_, 1, 999'999));
	std::string typed = settings.getString("structures.typed", "");
	typedText_.fill('\0');
	std::copy_n(typed.begin(), std::min(typed.size(), typedText_.size() - 1), typedText_.begin());
	typed_ = false;
	if (!selectAlgorithm(settings.getString("structures.algorithm", ""))) {
		regenerate();
	}
	if (settings.getBool("structures.use_typed", false) && !applyTyped(typedText_.data())) {
		typedMessage_.clear();
	}
	loadSpeed(settings);
}

bool StructuresMode::applyTyped(const std::string& text) {
	ParsedOperations parsed = parseOperations(text, kind());
	typedError_ = !parsed.error.empty();
	typedMessage_ = typedError_ ? parsed.error : parsed.note;
	if (typedError_) {
		return false;
	}
	typed_ = true;
	appliedText_ = text;
	ops_ = std::move(parsed.operations);
	restartRun();
	return true;
}

std::optional<Scenario> StructuresMode::scenario() const {
	return Scenario{std::string(structure_->id), player_.cursor(), StructuresInput{ops_}};
}

std::string StructuresMode::loadScenario(const Scenario& scenario, std::vector<std::string>& notes) {
	const auto* input = std::get_if<StructuresInput>(&scenario.input);
	if (!input) {
		return "Not a data structures scenario.";
	}
	const DataStructure* found = findDataStructure(scenario.algorithm);
	const DataStructure* structure = found ? found : structure_;
	std::vector<Operation> operations = input->operations;
	if (std::string error = checkOperations(operations, structure->kind); !error.empty()) {
		return error;
	}
	if (!found && !scenario.algorithm.empty()) {
		notes.push_back(
		    std::format("Unknown structure \"{}\": kept {}.", scenario.algorithm, structure->name));
	}
	structure_ = structure;
	appliedText_ = operationsText(operations, kind());
	typedText_.fill('\0');
	if (appliedText_.size() < typedText_.size()) {
		std::ranges::copy(appliedText_, typedText_.begin());
	}
	typed_ = true;
	typedError_ = false;
	typedMessage_.clear();
	ops_ = std::move(operations);
	restartRun();
	seek(scenario.step);
	return {};
}

void StructuresMode::regenerate() {
	if (typed_) {
		restartRun();
		return;
	}
	ops_ = randomOperations(kind(), size_, static_cast<std::uint64_t>(seed_));
	restartRun();
}

void StructuresMode::restartRun() {
	stopRun(); // the old generator reads the old operations and tracer: drop it first
	runOps_ = std::make_unique<std::vector<Operation>>(ops_);
	tracer_ = std::make_unique<StructureTracer>();
	startRun(StructureState{}, structure_->run(*tracer_, *runOps_));
}

int StructuresMode::currentOperation() const {
	int started = static_cast<int>(player_.state().ops.size());
	return started - 1 - (isHash(kind()) ? 1 : 0);
}

void StructuresMode::seekOperation(int k) {
	int wanted = k + (isHash(kind()) ? 1 : 0); // the hash tables' own Create comes first
	std::size_t from = 0;
	int seen = 0;
	while (true) {
		const std::vector<Event>& history = player_.history();
		for (std::size_t i = from; i < history.size(); i++) {
			if (history[i].type == EventType::StructOp && seen++ == wanted) {
				player_.pause();
				player_.seek(i + 1);
				player_.holdAtGate();
				return;
			}
		}
		from = history.size();
		if (player_.finished() || player_.prefetch(4096) == 0) {
			return;
		}
	}
}

void StructuresMode::update(double seconds) {
	updatePlayer(seconds);
}

bool StructuresMode::keyPressed(const sf::Event::KeyPressed& key) {
	if (key.code == sf::Keyboard::Key::R) {
		typed_ = false;
		seed_ = nextSeed(seed_);
		regenerate();
		return true;
	}
	return playbackKey(key);
}

// Panels -----------------------------------------------------------------------------------------

void StructuresMode::controls() {
	if (ui::beginSection("Structure")) {
		ImGui::SetNextItemWidth(-1.f);
		if (ImGui::BeginCombo("##structure", std::string(structure_->name).c_str(),
		                      ImGuiComboFlags_HeightLarge)) {
			std::span<const DataStructure> all = dataStructures();
			for (std::size_t i = 0; i < all.size(); i++) {
				if (i == 0 || all[i].family != all[i - 1].family) {
					ImGui::SeparatorText(std::string(all[i].family).c_str());
				}
				if (ImGui::Selectable(std::string(all[i].name).c_str(), &all[i] == structure_)) {
					selectAlgorithm(all[i].id);
				}
			}
			ImGui::EndCombo();
		}
		ui::endSection();
	}

	if (ui::beginSection("Operations")) {
		if (typed_) {
			ImGui::TextColored(ui::ACCENT, "Running your %zu operations",
			                   static_cast<std::size_t>(std::ranges::count_if(ops_, [](const Operation& op) {
				                   return op.kind != StructOpKind::Create;
			                   })));
			if (ImGui::Button("Back to random operations", ImVec2{-1.f, 0.f})) {
				typed_ = false;
				typedMessage_.clear();
				regenerate();
			}
		} else {
			ui::field(kind() == StructureKind::UnionFind ? "Elements" : "Keys");
			if (ImGui::SliderInt("##size", &size_, MIN_SIZE, MAX_SIZE, "%d", ImGuiSliderFlags_AlwaysClamp)) {
				regenerate();
			}
			ui::field("Seed");
			if (ImGui::InputInt("##seed", &seed_)) {
				seed_ = std::clamp(seed_, 1, 999'999);
				regenerate();
			}
			if (ImGui::Button("New random operations (R)", ImVec2{-1.f, 0.f})) {
				seed_ = nextSeed(seed_);
				regenerate();
			}
		}
		ui::hint("Or type your own (%s):", std::string(structure_->operations).c_str());
		ImGui::SetNextItemWidth(-px(52.f));
		bool entered = ImGui::InputTextWithHint("##typed", hint(kind()), typedText_.data(), typedText_.size(),
		                                        ImGuiInputTextFlags_EnterReturnsTrue);
		ImGui::SameLine();
		if (ImGui::Button("Run", ImVec2{-1.f, 0.f}) || entered) {
			applyTyped(typedText_.data());
		}
		if (!typedMessage_.empty()) {
			ImGui::PushTextWrapPos(0.f);
			ImGui::TextColored(ui::WARNING, "%s", typedMessage_.c_str());
			ImGui::PopTextWrapPos();
		}
		ui::endSection();
	}

	// The list: click an operation to jump to its start
	if (ui::beginSection("Operation list")) {
		int current = currentOperation();
		float rows = std::min(static_cast<float>(ops_.size()), 9.f);
		if (ImGui::BeginChild("##ops", ImVec2{0.f, rows * ImGui::GetTextLineHeightWithSpacing() + px(8.f)},
		                      ImGuiChildFlags_Borders)) {
			for (int i = 0; i < static_cast<int>(ops_.size()); i++) {
				std::string label = std::format("{:>3}  {}##op{}", i + 1,
				                                operationText(ops_[static_cast<size_t>(i)], kind()), i);
				bool done = i < current;
				if (done) {
					ImGui::PushStyleColor(ImGuiCol_Text, ui::MUTED);
				}
				if (ImGui::Selectable(label.c_str(), i == current)) {
					seekOperation(i);
				}
				if (done) {
					ImGui::PopStyleColor();
				}
				if (i == current && player_.playing()) {
					ImGui::SetScrollHereY(0.5f);
				}
			}
		}
		ImGui::EndChild();
		ui::endSection();
	}

	if (ui::beginSection("View")) {
		motionCheckbox();
		ui::endSection();
	}

	if (ui::beginSection("Colours")) {
		if (kind() == StructureKind::RedBlack) {
			ui::legend(theme::colors().redNode, "red node");
			ui::legend(theme::colors().blackNode, "black node");
		}
		ui::legend(theme::COMPARE, "compared / walked past");
		ui::legend(theme::SORTED, "found");
		ui::legend(theme::FRONTIER, "being worked on");
		if (kind() == StructureKind::Avl || kind() == StructureKind::RedBlack) {
			ui::legend(theme::PIVOT, "rotation pivot");
		}
		ui::legend(theme::WRITE, "just written");
		if (kind() == StructureKind::HashProbing) {
			ui::legend(theme::BAR_DIMMED, "× tombstone (deleted)");
		}
		ui::endSection();
	}

	if (ui::beginSection("Keys")) {
		ui::keys("Space", "play / pause");
		ui::keys("← →", "step back / forward");
		ui::keys("Shift+← →", "a whole operation");
		ui::keys("R", "new random operations");
		ui::endSection();
	}
}

void StructuresMode::info() {
	ui::title(structure_->name, structure_->family);
	ui::paragraph(structure_->description);
	if (ui::beginSection("Complexity")) {
		ui::chips({{"Time", std::string(structure_->time)}, {"Memory", std::string(structure_->space)}});
		ui::endSection();
	}

	const StructureState& s = player_.state();
	int started = std::max(0, currentOperation() + 1);
	std::vector<std::pair<std::string, std::string>> counters{
	    {"operation", std::format("{} / {}", started, ops_.size())},
	    {"comparisons", std::to_string(s.comparisons)},
	    {"writes", std::to_string(s.writes)},
	};
	switch (kind()) {
	case StructureKind::Heap:
		counters.emplace_back("keys", std::to_string(s.arraySize(0)));
		break;
	case StructureKind::Avl:
	case StructureKind::RedBlack:
		counters.emplace_back("rotations", std::to_string(s.rotations));
		counters.emplace_back("keys", std::to_string(s.liveNodes()));
		break;
	case StructureKind::SearchTree:
		counters.emplace_back("keys", std::to_string(s.liveNodes()));
		break;
	case StructureKind::HashChaining: {
		int m = std::max(1, s.arraySize(0));
		counters.emplace_back("load factor", std::format("{}/{} = {:.2f}", s.liveNodes(), s.arraySize(0),
		                                                 static_cast<double>(s.liveNodes()) / m));
		break;
	}
	case StructureKind::HashProbing: {
		int m = std::max(1, s.arraySize(0));
		auto keys = std::ranges::count_if(s.arrays[0], [](long long v) { return v >= 0; });
		auto tombstones = std::ranges::count(s.arrays[0], TOMBSTONE);
		counters.emplace_back("load factor", std::format("{}/{} = {:.2f}", keys, s.arraySize(0),
		                                                 static_cast<double>(keys) / m));
		counters.emplace_back("tombstones", std::to_string(tombstones));
		break;
	}
	case StructureKind::UnionFind: {
		int sets = 0;
		for (int i = 0; i < s.arraySize(0); i++) {
			sets += s.cell(0, i) == i;
		}
		counters.emplace_back("sets", std::to_string(sets));
		break;
	}
	}
	progressSections(std::move(counters));
}

// Words ------------------------------------------------------------------------------------------

std::string StructuresMode::nodeKey(int node) const {
	const StructureState& s = player_.state();
	if (node < 0 || node >= static_cast<int>(s.nodes.size())) {
		return "nil";
	}
	return std::to_string(s.node(node).key);
}

std::string StructuresMode::cellName(int array, int index) const {
	switch (kind()) {
	case StructureKind::Heap:
		return std::format("a[{}]", index);
	case StructureKind::HashChaining:
		return std::format("bucket[{}]", index);
	case StructureKind::HashProbing:
		return std::format("slot[{}]", index);
	default:
		return std::format("{}[{}]", array == 0 ? "parent" : "rank", index);
	}
}

std::string StructuresMode::cellValue(int /*array*/, long long value) const {
	if (kind() == StructureKind::HashChaining) {
		return value < 0 ? std::string("nil") : nodeKey(static_cast<int>(value));
	}
	if (value == TOMBSTONE) {
		return "tombstone";
	}
	if (value == EMPTY_CELL) {
		return "empty";
	}
	return std::to_string(value);
}

Caption StructuresMode::captionFor(const Event* event) const {
	const StructureState& s = player_.state();
	if (!event) {
		return {{"Press "},
		        {"Play", theme::COMPARE},
		        {" (Space) or step with "},
		        {"→", theme::COMPARE},
		        {"   ·   R: new operations", MUTED}};
	}
	if (player_.atEnd()) {
		return {
		    {"Done ✓", theme::SORTED},
		    {std::format("  {} operations, {} comparisons, {} writes", ops_.size(), s.comparisons, s.writes),
		     MUTED}};
	}
	const char* links[] = {kind() == StructureKind::HashChaining ? "next" : "left", "right", "parent"};
	switch (event->type) {
	case EventType::StructOp: {
		auto opKind = static_cast<StructOpKind>(event->a);
		if (opKind == StructOpKind::Create) {
			std::string what = kind() == StructureKind::UnionFind
			                       ? std::format("{} sets: every element is its own root", event->value)
			                   : kind() == StructureKind::HashChaining
			                       ? std::format("an empty table of {} buckets", event->value)
			                       : std::format("an empty table of {} slots", event->value);
			return {{"Start with "}, {what, theme::FRONTIER}};
		}
		Operation op{.kind = opKind, .a = static_cast<int>(event->value), .b = event->b};
		std::string text = operationText(op, kind());
		if (opKind == StructOpKind::Build) {
			text = std::format("build-heap from {} keys", event->value);
		}
		return {{std::format("Operation {} of {}: ", currentOperation() + 1, ops_.size())},
		        {text, theme::COMPARE}};
	}
	case EventType::StructNew:
		return {{"New node "}, {std::to_string(event->value), theme::WRITE}};
	case EventType::StructFree:
		return {{"Free the node "}, {std::to_string(event->value), theme::SWAP}};
	case EventType::StructKey:
		return {{std::format("key of node {} = ", event->old)}, {std::to_string(event->value), theme::WRITE}};
	case EventType::StructLink:
		if (event->a < 0) {
			return {{"root = "},
			        {nodeKey(event->c), theme::WRITE},
			        {std::format("  (was {})", nodeKey(static_cast<int>(event->old))), MUTED}};
		}
		return {{std::format("{}.{} = ", nodeKey(event->a), links[event->b])},
		        {nodeKey(event->c), theme::WRITE},
		        {std::format("  (was {})", nodeKey(static_cast<int>(event->old))), MUTED}};
	case EventType::StructInfo:
		if (event->b == HEIGHT_LABEL) {
			return {{std::format("height({}) = ", nodeKey(event->a))},
			        {std::to_string(event->value), theme::WRITE},
			        {std::format("  (was {})", event->old), MUTED}};
		}
		return {{nodeKey(event->a)},
		        {event->value == RED ? " turns red" : " turns black",
		         event->value == RED ? theme::colors().redNode : MUTED}};
	case EventType::StructCell: {
		std::string name = cellName(event->b, event->a);
		if (event->flags == 1) {
			return {{"Swap "},
			        {std::format("{} = {}", name, event->old), theme::SWAP},
			        {" and "},
			        {std::format("{} = {}", cellName(event->b, event->c), event->value), theme::SWAP}};
		}
		if (event->flags == 2) {
			return {
			    {"… and "}, {std::format("{} = {}", name, event->value), theme::SWAP}, {": swapped", MUTED}};
		}
		Caption caption{{std::format("{} = ", name)}, {cellValue(event->b, event->value), theme::WRITE}};
		if (event->c >= 0) {
			caption.push_back({std::format("  (from {})", cellName(event->b, event->c)), MUTED});
		} else if (kind() == StructureKind::UnionFind && event->line == 6) {
			caption.push_back({"  (path compression)", MUTED});
		} else if (event->old != EMPTY_CELL || kind() != StructureKind::Heap) {
			caption.push_back({std::format("  (was {})", cellValue(event->b, event->old)), MUTED});
		}
		return caption;
	}
	case EventType::StructResize: {
		const char* what = kind() == StructureKind::HashChaining  ? "buckets"
		                   : kind() == StructureKind::HashProbing ? "slots"
		                                                          : "cells";
		std::string array = kind() == StructureKind::UnionFind ? (event->a == 0 ? "parent" : "rank")
		                    : kind() == StructureKind::Heap    ? "a"
		                                                       : "the table";
		return {{std::format("{} has ", array)},
		        {std::format("{} {}", event->value, what), theme::WRITE},
		        {std::format("  (was {})", event->old), MUTED}};
	}
	case EventType::StructCompare: {
		std::string there = event->b < 0 ? nodeKey(event->a)
		                                 : std::format("{} = {}", cellName(event->b, event->a),
		                                               cellValue(event->b, s.cell(event->b, event->a)));
		std::string what = kind() == StructureKind::UnionFind ? std::format("rank {}", event->value)
		                                                      : std::to_string(event->value);
		return {{"Compare "},
		        {what, theme::COMPARE},
		        {" with "},
		        {there, theme::COMPARE},
		        {std::format("   →   {} {} {}", event->value, relation(event->old),
		                     event->b < 0 ? nodeKey(event->a)
		                                  : cellValue(event->b, s.cell(event->b, event->a)))}};
	}
	case EventType::StructMark: {
		std::string item = event->b < 0 ? nodeKey(event->a) : cellName(event->b, event->a);
		switch (static_cast<StructMarkKind>(event->value)) {
		case StructMarkKind::Pivot: {
			bool left = event->line == 19 || event->line == 32;
			return {{std::format("Rotate {} at ", left ? "left" : "right")}, {item, theme::PIVOT}};
		}
		case StructMarkKind::Found:
			if (kind() == StructureKind::UnionFind) {
				return {{std::format("{} is a root: ", event->a)}, {"the set's name", theme::SORTED}};
			}
			return {{"Found "},
			        {event->b < 0 ? item : std::format("{} in {}", s.cell(event->b, event->a), item),
			         theme::SORTED}};
		case StructMarkKind::Path:
			if (kind() == StructureKind::UnionFind) {
				return {{"Walk up: "},
				        {item, theme::COMPARE},
				        {std::format(" = {}", s.cell(0, event->a)), MUTED}};
			}
			if (event->b >= 0 && s.cell(event->b, event->a) == TOMBSTONE) {
				return {{"Probe "}, {item, theme::COMPARE}, {": a tombstone, go on", MUTED}};
			}
			if (event->b >= 0) {
				return {{"Probe "}, {item, theme::COMPARE}, {": taken, go on", MUTED}};
			}
			return {{"Walk to "}, {item, theme::COMPARE}};
		case StructMarkKind::Focus: {
			const StructOperation& op = s.ops.back();
			if (kind() == StructureKind::HashChaining || kind() == StructureKind::HashProbing) {
				return {{std::format("{} mod {} = {}: ", op.value, s.arraySize(0), event->a)},
				        {std::format("start at {}", item), theme::FRONTIER}};
			}
			if (kind() == StructureKind::Heap) {
				return {{"siftDown("}, {std::to_string(event->a), theme::FRONTIER}, {")"}};
			}
			if (kind() == StructureKind::Avl && event->line == 9) {
				return {
				    {"Check "}, {item, theme::FRONTIER}, {": update its height, check its balance", MUTED}};
			}
			if (kind() == StructureKind::RedBlack && event->line == 2) {
				return {{item, theme::FRONTIER}, {" has a red parent: fix it", MUTED}};
			}
			if (kind() == StructureKind::RedBlack && event->line == 20) {
				return {
				    {"The paths through "}, {item, theme::FRONTIER}, {" are one black node short", MUTED}};
			}
			return {{"The smallest key on the right: "}, {item, theme::FRONTIER}};
		}
		default:
			return {{"Clear the mark of "}, {item}};
		}
	}
	case EventType::Message:
		if (tracer_ && event->a >= 0 && event->a < static_cast<int>(tracer_->messages().size())) {
			return {{tracer_->messages()[static_cast<size_t>(event->a)]}};
		}
		return {{"…"}};
	default:
		return {{"…"}};
	}
}

std::string StructuresMode::describe(const Event& event) const {
	switch (event.type) {
	case EventType::StructCompare:
		if (event.b < 0) {
			return std::format("compare {} with node {}", event.value, nodeKey(event.a));
		}
		return std::format("compare {} with {}", event.value, cellName(event.b, event.a));
	case EventType::StructMark:
		if (static_cast<StructMarkKind>(event.value) == StructMarkKind::Pivot) {
			bool left = event.line == 19 || event.line == 32;
			return std::format("rotate {} at {}", left ? "left" : "right", nodeKey(event.a));
		}
		return {};
	case EventType::StructCell:
		if (event.flags == 1) {
			return std::format("swap {} and {}", cellName(event.b, event.a), cellName(event.b, event.c));
		}
		return {};
	case EventType::StructInfo:
		if (event.b == COLOUR_LABEL) {
			return std::format("{} turns {}", nodeKey(event.a), event.value == RED ? "red" : "black");
		}
		return {};
	default:
		return {};
	}
}
