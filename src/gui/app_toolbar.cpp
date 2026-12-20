// The toolbar above the drawing area (or its last buttons alone in the drawing's corner, in tabs without
// edit tools and in focus mode) and the shortcut list it opens. The items, the narrow-window rules and the
// shortcuts come from gui/toolbar.hpp, what an item does from the tab (Mode::toolbarAction); this draws them.
#include "gui/app.hpp"
#include "gui/bar_button.hpp"
#include "gui/scale.hpp"
#include "gui/theme.hpp"
#include "gui/toolbar.hpp"
#include "gui/ui.hpp"

#include <imgui.h>

#include <algorithm>
#include <array>
#include <cmath>
#include <cstdlib>
#include <format>
#include <string>
#include <vector>

namespace {

using scale::px;
namespace tokens = theme::tokens;

using bar::BUTTON;
using bar::Face;
using bar::faceWidth;

// Unscaled: the weight slider
constexpr float SLIDER = 96.f;
// The shortcut list: its width and the key column
constexpr float LIST_WIDTH = 820.f;
constexpr float KEY_COLUMN = 128.f;

// The tabs' names in the shortcut table, in the order of App::modes_
constexpr std::string_view TABS[] = {"sort", "grid", "graph", "structures"};

ImVec4 vec4(sf::Color c, float alpha = 1.f) {
	return {c.r / 255.f, c.g / 255.f, c.b / 255.f, c.a / 255.f * alpha};
}

ImU32 u32(ImVec4 c) {
	return ImGui::GetColorU32(c);
}

// A row of controls with 5 px above and below (40 px at text size 100%, as the web app's panel bars)
float barHeight() {
	return std::round(px(10.f) + px(tokens::CONTROL_HEIGHT) * theme::textScale());
}

std::string tipOf(const toolbar::Item& item) {
	return item.key.empty() ? std::string(item.tip) : std::format("{}  ({})", item.tip, item.key);
}

} // namespace

float App::toolbarHeight() const {
	return modes_[static_cast<std::size_t>(active_)]->toolbarItems().empty()
	           ? 0.f
	           : std::round(barHeight() * toolbarShown_.value());
}

// The button that enters and leaves focus mode, beside the "?"
bool App::focusButton(bool raised) {
	const Face face{.icon = focus_ ? bar::LEAVE_FOCUS_ICON : bar::FOCUS_ICON, .text = {}, .raised = raised};
	return bar::button("focus", face,
	                   focus_ ? "Leave focus mode: show the panels again  (Z or Esc)"
	                          : "Focus mode: the drawing fills the window  (Z)");
}

void App::setFocus(bool on) {
	focus_ = on;
	if (on) {
		dragging_.reset();
	}
}

void App::toolBar() {
	auto items = mode().toolbarItems();
	auto size = sf::Vector2f(window_.getSize());
	constexpr ImGuiWindowFlags FLAGS = ImGuiWindowFlags_NoDecoration | ImGuiWindowFlags_NoMove |
	                                   ImGuiWindowFlags_NoSavedSettings | ImGuiWindowFlags_NoFocusOnAppearing;
	ImGui::PushStyleVar(ImGuiStyleVar_WindowMinSize, ImVec2{1.f, 1.f});
	if (toolbarHeight() <= 0.f) {
		// No edit tools, or focus mode: the last two buttons in the corner beside the caption. Not in a
		// recording of the area.
		const float gap = px(tokens::SPACE_1);
		const float both = 2.f * std::round(px(BUTTON)) + gap;
		caption::setSideRoom(both + px(tokens::SPACE_2));
		if (!recording_) {
			const toolbar::Item& help = toolbar::graphItems().back();
			sf::FloatRect area = canvasArea();
			ImGui::SetNextWindowPos({area.position.x + area.size.x - both, area.position.y});
			ImGui::SetNextWindowSize({both, bar::buttonHeight()});
			ImGui::PushStyleVar(ImGuiStyleVar_WindowPadding, ImVec2{0.f, 0.f});
			ImGui::PushStyleVar(ImGuiStyleVar_WindowBorderSize, 0.f);
			ImGui::Begin("##help_button", nullptr, FLAGS | ImGuiWindowFlags_NoBackground);
			ImGui::PopStyleVar(2);
			if (focusButton(true)) {
				setFocus(!focus_);
			}
			ImGui::SameLine(0.f, gap);
			if (bar::button("help", Face{.icon = help.icon, .text = {}, .raised = true}, tipOf(help))) {
				openShortcuts_ = true;
			}
			ImGui::End();
		}
		ImGui::PopStyleVar();
		return;
	}
	caption::setSideRoom(0.f);

	// On the way into and out of focus mode the bar slides past the top of the window
	float height = barHeight();
	float top = toolbarHeight() - height;
	float left = leftWidth();
	float width = size.x - left - rightWidth();
	ImGui::SetNextWindowPos({left, top});
	ImGui::SetNextWindowSize({width, height});
	ImGui::PushStyleVar(ImGuiStyleVar_WindowPadding, ImVec2{0.f, 0.f});
	ImGui::PushStyleVar(ImGuiStyleVar_WindowBorderSize, 0.f);
	ImGui::Begin("Toolbar", nullptr, FLAGS | ImGuiWindowFlags_NoBringToFrontOnFocus);
	ImGui::PopStyleVar(3);
	ImDrawList* draw = ImGui::GetWindowDrawList();
	const ImU32 border = u32(vec4(theme::colors().border));
	draw->AddLine({left, top + height - px(tokens::BORDER) / 2.f},
	              {left + width, top + height - px(tokens::BORDER) / 2.f}, border, px(tokens::BORDER));

	// Every item's face with and without its label, and which of them fit
	std::vector<Face> faces;
	faces.reserve(items.size());
	std::vector<float> labelled;
	labelled.reserve(items.size());
	std::vector<float> compact;
	compact.reserve(items.size());
	for (const toolbar::Item& item : items) {
		ToolbarLook look = mode().toolbarLook(item.id);
		if (item.kind == toolbar::Kind::Value) {
			// The zoom as text (as wide as its longest), the weight as a slider while its tool is active
			bool slider = item.id == "brush";
			float w = !look.shown ? 0.f : slider ? px(SLIDER) : faceWidth(Face{.icon = {}, .text = "1200%"});
			faces.push_back({.icon = {}, .text = look.text});
			labelled.push_back(w);
			compact.push_back(w);
			continue;
		}
		Face face{.icon = item.icon, .text = {}, .active = look.active, .enabled = look.enabled};
		compact.push_back(faceWidth(face));
		face.text = item.wide ? std::string(item.label) : std::string{};
		labelled.push_back(faceWidth(face));
		faces.push_back(std::move(face));
	}
	float gap = px(2.f);
	float divider = 2.f * px(tokens::SPACE_2) - gap;
	float pad = px(tokens::SPACE_3);
	// The focus button, beside the "?", is in every tab and so not one of the items
	float focusRoom = std::round(px(BUTTON)) + gap;
	toolbar::Fit fit = toolbar::fit(items, labelled, compact, width - 2.f * pad - focusRoom, gap, divider,
	                                std::round(px(BUTTON)));

	float button = bar::buttonHeight();
	float y = top + std::round((height - button) / 2.f);
	float x = left + pad;
	int last = items.front().group;
	std::string_view clicked;
	auto more = [&](float at) {
		ImGui::SetCursorScreenPos({at, y});
		if (bar::button("more", Face{.icon = toolbar::MORE_ICON, .text = {}}, "More")) {
			ImGui::OpenPopup("more");
		}
		ImVec2 corner = ImGui::GetItemRectMax();
		ImGui::SetNextWindowPos({corner.x, corner.y + px(tokens::SPACE_1)}, ImGuiCond_Always, {1.f, 0.f});
	};
	for (std::size_t i = 0; i < items.size(); i++) {
		const toolbar::Item& item = items[i];
		bool help = item.id == "help";
		if (help) {
			// At the right end, the focus button and the More button before it
			x = std::max(x + gap + focusRoom, left + width - pad - compact[i]);
			ImGui::SetCursorScreenPos({x - focusRoom, y});
			if (focusButton(false)) {
				setFocus(!focus_);
			}
			if (fit.overflow) {
				more(x - focusRoom - gap - std::round(px(BUTTON)));
				if (ImGui::BeginPopup("more")) {
					for (std::size_t k = 0; k < items.size(); k++) {
						if (fit.shown[k]) {
							continue;
						}
						bool zoom = items[k].id == "zoom";
						std::string label = zoom ? std::format("{} ({})", items[k].label, faces[k].text)
						                         : std::string(items[k].label);
						if (ImGui::MenuItem(label.c_str(), std::string(items[k].key).c_str(), false,
						                    faces[k].enabled)) {
							clicked = items[k].id;
						}
						ui::tooltip(std::string(items[k].tip).c_str());
					}
					ImGui::EndPopup();
				}
			}
		} else if (!fit.shown[i] || compact[i] <= 0.f) {
			continue;
		} else if (item.group != last) {
			float line = x + (divider - gap) / 2.f;
			draw->AddLine({line, y + px(tokens::SPACE_1)}, {line, y + button - px(tokens::SPACE_1)}, border,
			              px(tokens::BORDER));
			x += divider;
			last = item.group;
		}
		float w = fit.labels ? labelled[i] : compact[i];
		if (item.id == "brush") {
			ImGui::SetCursorScreenPos({x, top + std::round((height - ImGui::GetFrameHeight()) / 2.f)});
			ImGui::SetNextItemWidth(w);
			if (int* weight = mode().brushWeight()) {
				ImGui::SliderInt("##brush", weight, 1, 9, "%d", ImGuiSliderFlags_AlwaysClamp);
			}
			ui::tooltip(std::string(item.tip).c_str());
		} else {
			Face face = faces[i];
			if (!fit.labels && item.kind != toolbar::Kind::Value) {
				face.text.clear();
			}
			bool value = item.kind == toolbar::Kind::Value;
			ImGui::SetCursorScreenPos({value ? x + std::round((w - faceWidth(face)) / 2.f) : x, y});
			if (bar::button(item.id, face, tipOf(item))) {
				clicked = item.id;
			}
		}
		x += w + gap;
	}
	ImGui::End();
	if (clicked == "help") {
		openShortcuts_ = true;
	} else if (!clicked.empty()) {
		mode().toolbarAction(clicked);
	}
}

void App::shortcutList() {
	constexpr const char* ID = "Keyboard shortcuts";
	if (openShortcuts_) {
		ImGui::OpenPopup(ID);
		openShortcuts_ = false;
	}
	auto window = sf::Vector2f(window_.getSize());
	float margin = px(tokens::SPACE_5);
	float width = std::min(px(LIST_WIDTH) * std::sqrt(theme::textScale()), window.x - 2.f * margin);
	ImGui::SetNextWindowPos({window.x / 2.f, window.y / 2.f}, ImGuiCond_Always, ImVec2{0.5f, 0.5f});
	ImGui::SetNextWindowSize({width, 0.f});
	ImGui::SetNextWindowSizeConstraints({width, 0.f}, {width, window.y - 2.f * margin});
	// A dialog, as About
	bool open = ImGui::IsPopupOpen(ID);
	ImGui::PushStyleVar(ImGuiStyleVar_Alpha, std::max(0.05f, ui::appear(ImGui::GetID(ID), open)));
	ImGui::PushStyleVar(ImGuiStyleVar_WindowRounding, px(tokens::RADIUS_CARD));
	ImGui::PushStyleVar(ImGuiStyleVar_WindowPadding, ImVec2{px(tokens::SPACE_5), px(tokens::SPACE_4)});
	ImGui::PushStyleVar(ImGuiStyleVar_WindowBorderSize, px(tokens::BORDER));
	bool shown = ImGui::BeginPopupModal(ID, nullptr, ImGuiWindowFlags_NoTitleBar | ImGuiWindowFlags_NoResize);
	ImGui::PopStyleVar(4);
	if (!shown) {
		return;
	}
	const ui::Fonts& fonts = ui::fonts();
	const theme::Colors& t = theme::colors();
	ImVec2 start = ImGui::GetCursorScreenPos();
	float end = start.x + ImGui::GetContentRegionAvail().x;
	if (fonts.heading) {
		ImGui::PushFont(fonts.heading);
	}
	ImGui::TextColored(ui::ACCENT, "%s", ID);
	if (fonts.heading) {
		ImGui::PopFont();
	}
	ImGui::SameLine(0.f, px(tokens::SPACE_3));
	ui::hint("%s", mode().name());
	ImVec2 below = ImGui::GetCursorScreenPos();
	ImGui::SetCursorScreenPos({end - px(BUTTON), start.y});
	bool close = bar::button("close", Face{.icon = bar::CLOSE_ICON, .text = {}}, "Close  (Esc)");
	ImGui::SetCursorScreenPos(below);

	// The groups in order, in two columns of about the same height
	std::vector<toolbar::Shortcut> rows = toolbar::shortcuts(TABS[static_cast<std::size_t>(active_) % 4]);
	std::size_t split = 0;
	auto fromMiddle = [&](std::size_t i) { return std::abs(2 * static_cast<int>(i) - std::ssize(rows)); };
	for (std::size_t i = 1; i < rows.size(); i++) {
		if (rows[i].group != rows[i - 1].group && (split == 0 || fromMiddle(i) < fromMiddle(split))) {
			split = i;
		}
	}
	ImFont* small = fonts.small;
	if (ImGui::BeginTable("shortcuts", 2, ImGuiTableFlags_SizingStretchSame)) {
		std::string_view group;
		ImGui::TableNextColumn();
		for (std::size_t i = 0; i < rows.size(); i++) {
			const toolbar::Shortcut& row = rows[i];
			if (i == split && i > 0) {
				ImGui::TableNextColumn();
			}
			if (row.group != group) {
				group = row.group;
				ui::section(std::string(group).c_str());
			}
			if (small) {
				ImGui::PushFont(small);
			}
			// The key caps, then what they do beside them
			ImVec2 p = ImGui::GetCursorScreenPos();
			float x = bar::keyCaps(p, row.keys);
			float column = std::max(p.x + px(KEY_COLUMN) * theme::textScale(), x + px(tokens::SPACE_1));
			ImGui::SetCursorScreenPos({column, p.y + px(tokens::SPACE_1) / 2.f});
			ImGui::PushTextWrapPos(0.f);
			ImGui::PushStyleColor(ImGuiCol_Text, vec4(t.paragraph));
			ImGui::TextWrapped("%s", std::string(row.what).c_str());
			ImGui::PopStyleColor();
			ImGui::PopTextWrapPos();
			if (small) {
				ImGui::PopFont();
			}
		}
		ImGui::EndTable();
	}
	// Escape, "?" again or a click beside it
	const ImGuiIO& io = ImGui::GetIO();
	bool beside = ImGui::IsMouseClicked(ImGuiMouseButton_Left) &&
	              !ImGui::IsWindowHovered(ImGuiHoveredFlags_RootAndChildWindows);
	bool again = std::ranges::find(io.InputQueueCharacters, ImWchar{'?'}) != io.InputQueueCharacters.end();
	if (close || ((beside || again || ImGui::IsKeyPressed(ImGuiKey_Escape)) && !ImGui::IsWindowAppearing())) {
		ImGui::CloseCurrentPopup();
	}
	ImGui::EndPopup();
}
