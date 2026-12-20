#include "gui/context_popup.hpp"

#include "gui/scale.hpp"
#include "gui/theme.hpp"
#include "gui/ui.hpp"

#include <imgui.h>

#include <algorithm>
#include <array>
#include <cmath>
#include <format>

using context_menu::Item;
using context_menu::Kind;
using context_menu::Target;
using scale::px;

namespace {

constexpr const char* POPUP = "##context_menu";
// Unscaled: one weight of the row 1 to 9, and the edge's weight field
constexpr float WEIGHT_CELL = 22.f;
constexpr float NUMBER_FIELD = 120.f;

// The shortcut pressed this frame, as the table writes it
std::string_view pressedShortcut() {
	const ImGuiIO& io = ImGui::GetIO();
	if (io.WantTextInput) {
		return {};
	}
	if (io.KeyCtrl) {
		if (ImGui::IsKeyPressed(ImGuiKey_Y, false) ||
		    (io.KeyShift && ImGui::IsKeyPressed(ImGuiKey_Z, false))) {
			return "Ctrl+Y";
		}
		return ImGui::IsKeyPressed(ImGuiKey_Z, false) ? "Ctrl+Z" : "";
	}
	constexpr std::array<std::pair<ImGuiKey, std::string_view>, 4> KEYS{
	    {{ImGuiKey_Delete, "Delete"}, {ImGuiKey_Backspace, "Delete"}, {ImGuiKey_L, "L"}, {ImGuiKey_F, "F"}}};
	for (const auto& [key, name] : KEYS) {
		if (ImGui::IsKeyPressed(key, false)) {
			return name;
		}
	}
	return {};
}

} // namespace

void ContextPopup::open(Target target, sf::Vector2f at, bool byKey) {
	target_ = target;
	at_ = at;
	size_ = {};
	byKey_ = byKey;
	opening_ = true;
	closing_ = false;
	beside_.reset();
}

void ContextPopup::hide() {
	target_ = Target::None;
	shown_ = opening_ = closing_ = false;
	beside_.reset();
}

std::optional<ContextPopup::Pick> ContextPopup::draw(const context_menu::State& state,
                                                     const std::string& name, long long weight) {
	if (target_ == Target::None) {
		shown_ = false;
		return std::nullopt;
	}
	bool first = opening_;
	if (opening_) {
		ImGui::OpenPopup(POPUP);
		opening_ = false;
	}
	// Inside the window; the size is known from the second frame on (ImGui hides the first one)
	ImVec2 window = ImGui::GetIO().DisplaySize;
	float margin = px(theme::tokens::SPACE_2);
	ImGui::SetNextWindowPos({std::max(margin, std::min(at_.x, window.x - size_.x - margin)),
	                         std::max(margin, std::min(at_.y, window.y - size_.y - margin))});
	if (!ImGui::BeginPopup(POPUP)) {
		if (shown_ && ImGui::IsMouseClicked(ImGuiMouseButton_Right) &&
		    !ImGui::IsWindowHovered(ImGuiHoveredFlags_AnyWindow)) {
			ImVec2 at = ImGui::GetIO().MouseClickedPos[ImGuiMouseButton_Right];
			beside_ = sf::Vector2f{at.x, at.y};
		}
		shown_ = false;
		target_ = Target::None;
		return std::nullopt;
	}
	shown_ = true;
	if (first && byKey_) {
		ImGui::SetNavCursorVisible(true); // the first item is marked
	}
	std::optional<Pick> pick;
	if (std::string_view title = context_menu::heading(target_); !title.empty()) {
		ui::hint("%s %s", std::string(title).c_str(), name.c_str());
	}
	int group = 0;
	for (const Item& item : context_menu::items(target_)) {
		if (item.group != group) {
			ImGui::Separator();
			group = item.group;
		}
		std::string label(context_menu::label(item, state));
		bool on = context_menu::enabled(item.id, state);
		if (item.kind == Kind::Number) {
			int value = static_cast<int>(weight);
			ImGui::SetNextItemWidth(px(NUMBER_FIELD));
			if (ImGui::InputInt(label.c_str(), &value)) {
				pick = Pick{item.id, value};
			}
		} else if (item.kind == Kind::Weights) {
			// The weights under the label, the cell's own one marked
			ImGui::BeginDisabled(!on);
			ImGui::TextUnformatted(label.c_str());
			ImGui::PushStyleVar(ImGuiStyleVar_SelectableTextAlign, ImVec2{0.5f, 0.5f});
			for (int w = 1; w <= 9; w++) {
				if (w > 1) {
					ImGui::SameLine(0.f, px(2.f));
				}
				if (ImGui::Selectable(std::format("{}##weight", w).c_str(), state.weight == w,
				                      ImGuiSelectableFlags_None, {px(WEIGHT_CELL), 0.f})) {
					pick = Pick{item.id, w};
				}
			}
			ImGui::PopStyleVar();
			ImGui::EndDisabled();
		} else if (ImGui::MenuItem(label.c_str(), std::string(item.key).c_str(), false, on)) {
			pick = Pick{item.id};
		}
	}
	if (const Item* item = context_menu::byKey(target_, pressedShortcut());
	    !first && item && context_menu::enabled(item->id, state)) {
		pick = Pick{item->id};
		closing_ = true;
	}
	if (closing_) {
		closing_ = false;
		ImGui::CloseCurrentPopup();
	}
	size_ = {ImGui::GetWindowWidth(), ImGui::GetWindowHeight()};
	ImGui::EndPopup();
	return pick;
}

bool ContextPopup::keyPressed(const sf::Event::KeyPressed& key) {
	if (!shown_) {
		return false;
	}
	using Key = sf::Keyboard::Key;
	if (key.code == Key::Up || key.code == Key::Down || key.code == Key::Home || key.code == Key::End ||
	    key.code == Key::Left || key.code == Key::Right) {
		// The app keeps these from ImGui until its focus frame shows: the first one marks an item, the
		// next ones move
		ImGui::SetNavCursorVisible(true);
	} else if (key.code == Key::Escape) {
		close();
	}
	return true;
}

std::optional<sf::Vector2f> ContextPopup::takePressBeside() {
	auto at = beside_;
	beside_.reset();
	return at;
}

bool context_menu::opensMenu(const sf::Event::KeyPressed& key) {
	using Key = sf::Keyboard::Key;
	if (key.control || key.alt || key.system) {
		return false;
	}
	return key.code == Key::Menu || (key.code == Key::F10 && key.shift);
}
