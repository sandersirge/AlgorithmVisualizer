// The search palette (Ctrl+K, or the button in the left panel's header): a text field and the list of
// what it finds. What can be found, the matching and the order come from gui/search.hpp; this draws them
// and does what is chosen, through the same code as the combo boxes, buttons and keys.
#include "gui/app.hpp"
#include "gui/bar_button.hpp"
#include "gui/scale.hpp"
#include "gui/search.hpp"
#include "gui/theme.hpp"
#include "gui/ui.hpp"

#include <imgui.h>

#include <algorithm>
#include <charconv>
#include <cmath>
#include <format>
#include <string>

namespace {

using scale::px;
namespace tokens = theme::tokens;

// Unscaled: the palette's width and the list's greatest height
constexpr float WIDTH = 600.f;
constexpr float LIST_HEIGHT = 420.f;
// The top of the palette, as a share of the window: it stays there while the list grows and shrinks
constexpr float TOP = 0.14f;
// PageUp and PageDown move this far
constexpr int PAGE = 8;

// The tabs' names in gui/search.hpp, in the order of App::modes_
constexpr std::string_view TABS[] = {"sort", "grid", "graph", "structures"};

ImVec4 vec4(sf::Color c, float alpha = 1.f) {
	return {c.r / 255.f, c.g / 255.f, c.b / 255.f, c.a / 255.f * alpha};
}

ImU32 u32(ImVec4 c) {
	return ImGui::GetColorU32(c);
}

// Text in the current font with its matched letters in another colour; returns where it ends
float marked(ImVec2 p, std::string_view text, const std::vector<search::Mark>& marks, ImVec4 colour,
             ImVec4 markColour) {
	ImDrawList* draw = ImGui::GetWindowDrawList();
	float x = p.x;
	auto piece = [&](std::size_t from, std::size_t to, ImVec4 ink, bool line) {
		if (to <= from) {
			return;
		}
		const char* begin = text.data() + from;
		const char* end = text.data() + to;
		float width = ImGui::CalcTextSize(begin, end).x;
		draw->AddText({x, p.y}, u32(ink), begin, end);
		if (line) {
			// Also underlined: not by colour alone
			float y = p.y + ImGui::GetTextLineHeight() - px(1.f);
			draw->AddLine({x, y}, {x + width, y}, u32(ink), std::max(1.f, px(1.f)));
		}
		x += width;
	};
	std::size_t at = 0;
	for (const search::Mark& m : marks) {
		piece(at, m.at, colour, false);
		piece(m.at, m.at + m.length, markColour, true);
		at = m.at + m.length;
	}
	piece(at, text.size(), colour, false);
	return x;
}

} // namespace

bool App::searchButton() {
	return bar::button("search",
	                   bar::Face{.icon = bar::SEARCH_ICON, .text = {}, .raised = true, .soft = true},
	                   "Search algorithms and actions  (Ctrl+K)");
}

void App::openSearch(std::string_view query) {
	searchOpen_ = true;
	searchOpening_ = true;
	searchText_.fill('\0');
	std::copy_n(query.begin(), std::min(query.size(), searchText_.size() - 1), searchText_.begin());
	const ToolbarLook undo = mode().toolbarLook("undo");
	const ToolbarLook redo = mode().toolbarLook("redo");
	const bool edits = !mode().toolbarItems().empty();
	searchEntries_ = search::entries({.tab = TABS[static_cast<std::size_t>(active_) % std::size(TABS)],
	                                  .view = mode().view(),
	                                  .dark = theme::look() == theme::Look::Dark,
	                                  .standardPalette = theme::palette() == theme::Palette::Standard,
	                                  .reducedMotion = layout_.reducedMotion,
	                                  .focus = focus_,
	                                  .canUndo = edits && undo.enabled,
	                                  .canRedo = edits && redo.enabled});
	searchResults_.clear();
}

void App::searchPalette() {
	constexpr const char* ID = "Search";
	if (!searchOpen_) {
		return;
	}
	bool changed = searchOpening_;
	if (searchOpening_) {
		ImGui::OpenPopup(ID);
		searchOpening_ = false;
	}
	auto window = sf::Vector2f(window_.getSize());
	float margin = px(tokens::SPACE_5);
	float width = std::min(px(WIDTH) * std::sqrt(theme::textScale()), window.x - 2.f * margin);
	ImGui::SetNextWindowPos({std::round((window.x - width) / 2.f), std::round(window.y * TOP)});
	ImGui::SetNextWindowSize({width, 0.f});
	// A dialog, as About and the shortcut list
	ImGui::PushStyleVar(ImGuiStyleVar_Alpha, std::max(0.05f, ui::appear(ImGui::GetID(ID), true)));
	ImGui::PushStyleVar(ImGuiStyleVar_WindowRounding, px(tokens::RADIUS_CARD));
	ImGui::PushStyleVar(ImGuiStyleVar_WindowPadding, ImVec2{px(tokens::SPACE_4), px(tokens::SPACE_4)});
	ImGui::PushStyleVar(ImGuiStyleVar_WindowBorderSize, px(tokens::BORDER));
	// The arrows move through the list (below), not the keyboard focus
	constexpr ImGuiWindowFlags FLAGS =
	    ImGuiWindowFlags_NoTitleBar | ImGuiWindowFlags_NoResize | ImGuiWindowFlags_NoNav;
	bool shown = ImGui::BeginPopupModal(ID, nullptr, FLAGS);
	ImGui::PopStyleVar(4);
	if (!shown) {
		searchOpen_ = false;
		return;
	}
	const ImGuiIO& io = ImGui::GetIO();
	const bool appearing = ImGui::IsWindowAppearing();
	const theme::Colors& t = theme::colors();
	const ui::Fonts& fonts = ui::fonts();

	// The field always has the keyboard
	ImVec2 start = ImGui::GetCursorScreenPos();
	float icon = ImGui::GetFrameHeight();
	bar::drawLines(ImGui::GetWindowDrawList(), {start.x + px(10.f), start.y + icon / 2.f}, px(bar::ICON),
	               bar::SEARCH_ICON, u32(ui::MUTED));
	ImGui::SetCursorScreenPos({start.x + px(28.f), start.y});
	ImGui::SetNextItemWidth(-1.f);
	if (appearing || !ImGui::IsAnyItemActive()) {
		ImGui::SetKeyboardFocusHere();
	}
	if (ImGui::InputTextWithHint("##query", "Search algorithms, mazes, graphs and actions",
	                             searchText_.data(), searchText_.size())) {
		changed = true;
	}
	if (changed) {
		searchResults_ = search::find(searchEntries_, searchText_.data(), recent_,
		                              TABS[static_cast<std::size_t>(active_) % std::size(TABS)]);
		searchSelected_ = 0;
		searchScroll_ = true;
	}
	const int count = static_cast<int>(searchResults_.size());
	for (auto [key, step] : {std::pair{ImGuiKey_DownArrow, 1}, std::pair{ImGuiKey_UpArrow, -1},
	                         std::pair{ImGuiKey_PageDown, PAGE}, std::pair{ImGuiKey_PageUp, -PAGE}}) {
		if (ImGui::IsKeyPressed(key)) {
			searchSelected_ = search::move(searchSelected_, step, count);
			searchScroll_ = true;
		}
	}
	int chosen = -1;
	if (!appearing && count > 0 &&
	    (ImGui::IsKeyPressed(ImGuiKey_Enter, false) || ImGui::IsKeyPressed(ImGuiKey_KeypadEnter, false))) {
		chosen = searchSelected_;
	}

	// The results: the name, then where it is from and its shortcut at the right end
	ImGui::Dummy({0.f, px(tokens::SPACE_1)});
	const float row = ImGui::GetTextLineHeight() + px(tokens::SPACE_3);
	const float heading = ImGui::GetTextLineHeight() + px(tokens::SPACE_2);
	const auto headings = static_cast<float>(
	    std::ranges::count_if(searchResults_, [](const search::Result& r) { return !r.heading.empty(); }));
	const float content = std::max(static_cast<float>(count) * row + headings * heading, row);
	const float height =
	    std::min({content, px(LIST_HEIGHT), window.y * (0.96f - TOP) - 5.f * ImGui::GetFrameHeight()});
	ImGui::PushStyleVar(ImGuiStyleVar_ItemSpacing, ImVec2{0.f, 0.f});
	ImGui::BeginChild("results", {0.f, height}, ImGuiChildFlags_None, ImGuiWindowFlags_NoNav);
	ImDrawList* draw = ImGui::GetWindowDrawList();
	if (count == 0) {
		ImGui::SetCursorPos({px(tokens::SPACE_2), px(tokens::SPACE_3) / 2.f});
		ui::hint("Nothing found");
	}
	const bool overList = ImGui::IsWindowHovered();
	float y = ImGui::GetCursorScreenPos().y;
	const float left = ImGui::GetCursorScreenPos().x;
	const float right = left + ImGui::GetContentRegionAvail().x;
	const float clipTop = ImGui::GetWindowPos().y;
	const float clipBottom = clipTop + ImGui::GetWindowHeight();
	const float first = y;
	for (int i = 0; i < count; i++) {
		const search::Result& result = searchResults_[static_cast<std::size_t>(i)];
		const search::Entry& entry = searchEntries_[result.entry];
		const float top = y; // with its heading, so that scrolling to the first result shows it
		if (!result.heading.empty()) {
			if (fonts.small) {
				ImGui::PushFont(fonts.small);
			}
			draw->AddText({left + px(tokens::SPACE_2), y + px(tokens::SPACE_1)}, u32(ui::ACCENT2),
			              result.heading.data(), result.heading.data() + result.heading.size());
			if (fonts.small) {
				ImGui::PopFont();
			}
			y += heading;
		}
		const ImVec2 min{left, y};
		const ImVec2 max{right, y + row};
		y += row;
		if (searchScroll_ && i == searchSelected_) {
			if (top < clipTop) {
				ImGui::SetScrollY(top - first);
			} else if (max.y > clipBottom) {
				ImGui::SetScrollY(max.y - first - ImGui::GetWindowHeight());
			}
		}
		if (max.y < clipTop || min.y > clipBottom) {
			continue;
		}
		if (overList && ImGui::IsMouseHoveringRect(min, max)) {
			// The mouse selects when it moves, so the keys are not overruled by where it rests
			if (io.MouseDelta.x != 0.f || io.MouseDelta.y != 0.f) {
				searchSelected_ = i;
			}
			if (ImGui::IsMouseClicked(ImGuiMouseButton_Left)) {
				chosen = i;
			}
		}
		const bool selected = i == searchSelected_;
		if (selected) {
			draw->AddRectFilled(min, max, u32(vec4(t.tabSelected)), px(tokens::RADIUS_CONTROL));
		}
		const ImVec4 ink = vec4(t.uiText);
		const ImVec4 mark = selected ? ink : ui::ACCENT;
		const float textY = y - row + (row - ImGui::GetTextLineHeight()) / 2.f;
		const float nameEnd = marked({left + px(tokens::SPACE_2), textY}, entry.name, result.name, ink, mark);
		if (fonts.small) {
			ImGui::PushFont(fonts.small);
		}
		float end = right - px(tokens::SPACE_2);
		if (!entry.key.empty()) {
			end -= bar::capsWidth(entry.key);
			bar::keyCaps({end, min.y + (row - bar::capHeight()) / 2.f}, entry.key);
			end -= px(tokens::SPACE_3);
		}
		// Cut off rather than over the name
		const float detailWidth = ImGui::CalcTextSize(entry.detail.c_str()).x;
		const float detailX = std::max(end - detailWidth, nameEnd + px(tokens::SPACE_4));
		draw->PushClipRect({detailX, min.y}, {end, max.y}, true);
		marked({detailX, min.y + (row - ImGui::GetTextLineHeight()) / 2.f}, entry.detail, result.detail,
		       selected ? ink : ui::MUTED, mark);
		draw->PopClipRect();
		if (fonts.small) {
			ImGui::PopFont();
		}
	}
	searchScroll_ = false;
	ImGui::SetCursorScreenPos({left, first});
	ImGui::Dummy({1.f, y - first});
	ImGui::EndChild();
	ImGui::Dummy({0.f, px(tokens::SPACE_1)});
	ImGui::PopStyleVar();

	// What the keys do, and how much was found
	if (fonts.small) {
		ImGui::PushFont(fonts.small);
	}
	ImGui::Separator();
	ImVec2 foot = ImGui::GetCursorScreenPos();
	float x = foot.x;
	for (auto [keys, what] :
	     {std::pair{"\u2191 \u2193", "choose"}, std::pair{"Enter", "open"}, std::pair{"Esc", "close"}}) {
		x = bar::keyCaps({x, foot.y}, keys) + px(tokens::SPACE_1);
		ImGui::GetWindowDrawList()->AddText({x, foot.y + px(tokens::SPACE_1) / 2.f}, u32(ui::MUTED), what);
		x += ImGui::CalcTextSize(what).x + px(tokens::SPACE_4);
	}
	const std::string found = std::format("{} result{}", count, count == 1 ? "" : "s");
	const float foundX = foot.x + ImGui::GetContentRegionAvail().x - ImGui::CalcTextSize(found.c_str()).x;
	if (foundX > x && searchText_[0] != '\0') {
		ImGui::GetWindowDrawList()->AddText({foundX, foot.y + px(tokens::SPACE_1) / 2.f}, u32(ui::MUTED),
		                                    found.c_str());
	}
	ImGui::Dummy({0.f, bar::capHeight()});
	if (fonts.small) {
		ImGui::PopFont();
	}

	// Escape, Ctrl+K again or a click beside it closes
	bool beside = ImGui::IsMouseClicked(ImGuiMouseButton_Left) &&
	              !ImGui::IsWindowHovered(ImGuiHoveredFlags_RootAndChildWindows);
	bool again = (io.KeyCtrl || io.KeySuper) && ImGui::IsKeyPressed(ImGuiKey_K, false);
	bool close = !appearing && (beside || again || ImGui::IsKeyPressed(ImGuiKey_Escape));
	if (close || chosen >= 0) {
		searchOpen_ = false;
		ImGui::CloseCurrentPopup();
	}
	ImGui::EndPopup();
	if (chosen >= 0) {
		// A copy: the choice may open the palette's entries anew
		const search::Entry entry = searchEntries_[searchResults_[static_cast<std::size_t>(chosen)].entry];
		choose(entry);
	}
}

void App::choose(const search::Entry& entry) {
	if (entry.kind == search::Kind::Action) {
		doAction(entry.key_id());
		return;
	}
	const auto* tab = std::ranges::find(TABS, std::string_view(entry.tab));
	if (tab == std::end(TABS)) {
		return;
	}
	active_ = static_cast<int>(tab - std::begin(TABS));
	forcedTab_ = active_;
	if (entry.kind == search::Kind::Algorithm) {
		// A race does not show the selected algorithm; the benchmark highlights it
		if (mode().view() == "race") {
			mode().switchView("animation");
		}
		(void)mode().selectAlgorithm(entry.key_id());
		search::remember(recent_, entry.id);
		return;
	}
	int index = 0;
	const std::string_view number = entry.key_id();
	std::from_chars(number.data(), number.data() + number.size(), index);
	(void)mode().selectPreset(index);
}

void App::doAction(std::string_view id) {
	using Key = sf::Keyboard::Key;
	auto press = [this](Key code) {
		(void)mode().keyPressed({.code = code,
		                         .scancode = sf::Keyboard::Scancode::Unknown,
		                         .alt = false,
		                         .control = false,
		                         .shift = false,
		                         .system = false});
	};
	if (id.starts_with("tab_")) {
		const auto* tab = std::ranges::find(TABS, id.substr(4));
		active_ = static_cast<int>(tab - std::begin(TABS)) % static_cast<int>(std::size(TABS));
		forcedTab_ = active_;
	} else if (id.starts_with("view_")) {
		mode().switchView(id.substr(5));
	} else if (id == "play") {
		press(Key::Space);
	} else if (id == "restart") {
		press(Key::Home);
	} else if (id == "end") {
		press(Key::End);
	} else if (id == "random") {
		press(Key::R);
	} else if (id == "undo" || id == "redo") {
		mode().toolbarAction(id);
	} else if (id == "theme_dark" || id == "theme_light") {
		theme::set(id == "theme_dark" ? theme::Look::Dark : theme::Look::Light, theme::palette());
	} else if (id == "palette_safe" || id == "palette_standard") {
		theme::set(theme::look(),
		           id == "palette_safe" ? theme::Palette::ColourBlind : theme::Palette::Standard);
	} else if (id == "motion_off" || id == "motion_on") {
		layout_.reducedMotion = id == "motion_off";
	} else if (id == "focus_on" || id == "focus_off") {
		setFocus(id == "focus_on");
	} else if (id == "fold" || id == "unfold") {
		ui::setAllSections(panel_layout::Side::Left, id == "unfold");
		ui::setAllSections(panel_layout::Side::Right, id == "unfold");
	} else if (id == "help") {
		openShortcuts_ = true;
	} else if (id == "tour") {
		startTour(0);
	} else if (id == "about") {
		openAbout_ = true;
	}
}
