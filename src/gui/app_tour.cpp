// The short tour (first start, About, the search palette): what is outlined, the panels and cards it opens
// for a step and puts back afterwards, and the card with its buttons. The steps, the keys, when it starts by
// itself and where the card goes come from gui/tour.hpp.
//
// While it is shown it takes every key and the mouse only reaches its card: clicks beside it do nothing.
#include "gui/app.hpp"
#include "gui/bar_button.hpp"
#include "gui/scale.hpp"
#include "gui/theme.hpp"
#include "gui/tour.hpp"
#include "gui/ui.hpp"

#include <imgui.h>

#include <algorithm>
#include <array>
#include <cmath>
#include <format>
#include <iterator>
#include <string>
#include <vector>

namespace {

using scale::px;
namespace tokens = theme::tokens;

// Unscaled: the card's width, the outline's distance from what it is around, and how dark the rest gets
constexpr float WIDTH = 320.f;
constexpr float AROUND = 4.f;
constexpr float SHADE_DARK = 0.45f;
constexpr float SHADE_LIGHT = 0.3f;

// The tabs' names in the settings keys, in the order of App::modes_
constexpr std::string_view TABS[] = {"sort", "grid", "graph", "structures"};

ImVec4 vec4(sf::Color c, float alpha = 1.f) {
	return {c.r / 255.f, c.g / 255.f, c.b / 255.f, c.a / 255.f * alpha};
}

ImU32 u32(ImVec4 c) {
	return ImGui::GetColorU32(c);
}

// Everything except the holes, as rectangles that do not overlap (so the shade is even)
void shade(ImDrawList* draw, tour::Rect window, const std::vector<tour::Rect>& holes, ImU32 colour) {
	std::vector<float> xs{window.x, window.right()};
	std::vector<float> ys{window.y, window.bottom()};
	for (const tour::Rect& h : holes) {
		xs.insert(xs.end(), {h.x, h.right()});
		ys.insert(ys.end(), {h.y, h.bottom()});
	}
	std::ranges::sort(xs);
	std::ranges::sort(ys);
	for (std::size_t j = 0; j + 1 < ys.size(); j++) {
		for (std::size_t i = 0; i + 1 < xs.size(); i++) {
			const float x = (xs[i] + xs[i + 1]) / 2.f;
			const float y = (ys[j] + ys[j + 1]) / 2.f;
			const bool hole = std::ranges::any_of(holes, [&](const tour::Rect& h) {
				return x > h.x && x < h.right() && y > h.y && y < h.bottom();
			});
			if (!hole && xs[i] < xs[i + 1] && ys[j] < ys[j + 1]) {
				draw->AddRectFilled({xs[i], ys[j]}, {xs[i + 1], ys[j + 1]}, colour);
			}
		}
	}
}

} // namespace

std::vector<tour::Step> App::tourSteps() const {
	const Mode& tab = *modes_[static_cast<std::size_t>(active_)];
	return tour::steps(TABS[static_cast<std::size_t>(active_) % std::size(TABS)],
	                   !tab.toolbarItems().empty());
}

bool App::tourPoints(std::string_view part) const {
	return tour_ && tour::points(tour_->step, part);
}

void App::startTour(int step) {
	endTour(false);
	Tour& t = tour_.emplace();
	t.layout = layout_;
	t.focus = focus_;
	setFocus(false);
	dragging_.reset();
	showTourStep(step);
}

void App::showTourStep(int step) {
	Tour& t = *tour_;
	const std::vector<tour::Step> all = tourSteps();
	t.at = std::clamp(step, 0, static_cast<int>(all.size()) - 1);
	t.step = all[static_cast<std::size_t>(t.at)];
	// What the last step opened goes back first
	restoreTourPanels();
	std::vector<std::string_view> cards;
	// The tabs and the algorithm list are in the left panel (a collapsed one keeps its search button)
	if (tourPoints("tabs") || tourPoints("controls")) {
		layout_.leftOpen = true;
		cards = {"algorithm", "structure", "racers"};
	}
	if (tourPoints("explanation")) {
		layout_.rightOpen = true;
		cards = {"current_step", "pseudocode"};
	}
	for (std::string_view card : cards) {
		std::string key = sections::key(TABS[static_cast<std::size_t>(active_) % std::size(TABS)], card);
		if (!ui::sectionStore().open(key)) {
			ui::sectionStore().set(key, true);
			tourUnfolded_.push_back(std::move(key));
		}
	}
}

void App::restoreTourPanels() {
	layout_ = tour_->layout;
	for (const std::string& key : tourUnfolded_) {
		ui::sectionStore().set(key, false);
	}
	tourUnfolded_.clear();
}

void App::endTour(bool done) {
	if (!tour_) {
		return;
	}
	restoreTourPanels();
	focus_ = tour_->focus;
	tour_.reset();
	if (done) {
		tourDone_ = true;
		if (!settingsFile_.empty()) {
			// At once: it must not come back when the program is not closed the usual way
			Settings settings = Settings::load(settingsFile_);
			settings.setBool(tour::DONE_KEY, true);
			(void)settings.save(settingsFile_);
		}
	}
}

void App::moveTour(tour::Move move) {
	if (move == tour::Move::None) {
		return;
	}
	const auto next = tour::moved(tour_->at, move, static_cast<int>(tourSteps().size()));
	if (next) {
		showTourStep(*next);
	} else {
		endTour(true);
	}
}

void App::tourKey(const sf::Event::KeyPressed& key) {
	using Key = sf::Keyboard::Key;
	if (key.control || key.alt || key.system) {
		return;
	}
	moveTour(tour::keyMove(key.code == Key::Enter    ? "Enter"
	                       : key.code == Key::Right  ? "ArrowRight"
	                       : key.code == Key::Left   ? "ArrowLeft"
	                       : key.code == Key::Escape ? "Escape"
	                                                 : ""));
}

// Inside a panel's scrolling part: from its top while a step points into it, then back to where it was
void App::tourScroll(panel_layout::Side side) {
	const bool left = side == panel_layout::Side::Left;
	std::optional<float>& kept = tourScroll_[left ? 0 : 1];
	if (tourPoints(left ? "controls" : "explanation")) {
		if (!kept) {
			kept = ImGui::GetScrollY();
		}
		ImGui::SetScrollY(0.f);
	} else if (kept) {
		ImGui::SetScrollY(*kept);
		kept.reset();
	}
}

// What the step points at, in window pixels: only what is on the screen now
std::vector<tour::Rect> App::tourTargets() const {
	const auto size = sf::Vector2f(window_.getSize());
	const float height = size.y - statusHeight();
	const float left = leftWidth();
	const float right = rightWidth();
	std::vector<tour::Rect> out;
	auto add = [&](tour::Rect r) {
		// Whole pixels, with a little space around, inside the window
		const float edge = std::round(px(tokens::BORDER));
		const float around = px(AROUND);
		const float x0 = std::max(edge, std::round(r.x - around));
		const float y0 = std::max(edge, std::round(r.y - around));
		const float x1 = std::min(size.x - edge, std::round(r.right() + around));
		const float y1 = std::min(size.y - edge, std::round(r.bottom() + around));
		if (r.width > 1.f && r.height > 1.f && x1 - x0 > 4.f * around && y1 - y0 > 4.f * around) {
			out.push_back({x0, y0, x1 - x0, y1 - y0});
		}
	};
	const bool controls = tourPoints("controls");
	if (tourPoints("tabs")) {
		// With the controls below them: one outline around both, the gap between is no use
		tour::Rect r = tourTabs_;
		if (controls && tourControls_.width > 1.f) {
			r.height = tourControls_.bottom() - r.y;
		}
		add(r);
	} else if (controls) {
		add(tourControls_);
	}
	if (tourPoints("playback") && mode().view() != "benchmark") {
		const float bar = px(theme::PLAYBACK_HEIGHT);
		const float inside = px(AROUND);
		add({left + inside, height - bar + inside, size.x - left - right - 2.f * inside, bar - 2.f * inside});
	}
	if (tourPoints("explanation") && mode().view() == "animation") {
		const float inside = px(AROUND);
		add({size.x - right + inside, inside, right - 2.f * inside, height - 2.f * inside});
	}
	if (tourPoints("toolbar") && toolbarHeight() > 0.f) {
		const float inside = px(AROUND);
		add({left + inside, inside, size.x - left - right - 2.f * inside, toolbarHeight() - 2.f * inside});
	}
	if (tourPoints("search")) {
		add(tourSearch_);
	}
	if (tourPoints("corner")) {
		// The last two buttons of the toolbar, or alone in the drawing's corner (App::toolBar)
		const float button = std::round(px(bar::BUTTON));
		if (toolbarHeight() > 0.f) {
			const float both = 2.f * button + px(2.f);
			add({size.x - right - px(tokens::SPACE_3) - both, (toolbarHeight() - bar::buttonHeight()) / 2.f,
			     both, bar::buttonHeight()});
		} else if (!recording_) {
			const float both = 2.f * button + px(tokens::SPACE_1);
			const sf::FloatRect area = canvasArea();
			add({area.position.x + area.size.x - both, area.position.y, both, bar::buttonHeight()});
		}
	}
	return out;
}

void App::tourCard() {
	if (!tour_) {
		return;
	}
	const auto size = sf::Vector2f(window_.getSize());
	const tour::Rect window{0.f, 0.f, size.x, size.y};
	// One window over everything, always in front: nothing below it gets the mouse
	ImGui::SetNextWindowPos({0.f, 0.f});
	ImGui::SetNextWindowSize({size.x, size.y});
	ImGui::SetNextWindowFocus();
	ImGui::PushStyleVar(ImGuiStyleVar_WindowPadding, ImVec2{0.f, 0.f});
	ImGui::PushStyleVar(ImGuiStyleVar_WindowBorderSize, 0.f);
	ImGui::Begin("##tour", nullptr,
	             ImGuiWindowFlags_NoDecoration | ImGuiWindowFlags_NoMove | ImGuiWindowFlags_NoBackground |
	                 ImGuiWindowFlags_NoSavedSettings | ImGuiWindowFlags_NoNav);
	ImGui::PopStyleVar(2);

	const theme::Colors& t = theme::colors();
	const ui::Fonts& fonts = ui::fonts();
	const tour::Step& step = tour_->step;
	const int count = static_cast<int>(tourSteps().size());
	const bool last = tour_->at + 1 >= count;
	const std::string title(step.title);
	const std::string text(step.text);
	const int at = tour_->at + 1;
	const std::string number = std::vformat(tour::COUNT, std::make_format_args(at, count));

	// The card's size: the title, the wrapped text and a row of buttons
	const float pad = px(tokens::SPACE_4);
	tour::Rect card{.width = std::round(std::min(px(WIDTH) * theme::textScale(), size.x - 2.f * pad))};
	const float inner = card.width - 2.f * pad;
	auto measure = [&](ImFont* font, const std::string& what) {
		if (font) {
			ImGui::PushFont(font);
		}
		const float height = ImGui::CalcTextSize(what.c_str(), nullptr, false, inner).y;
		if (font) {
			ImGui::PopFont();
		}
		return height;
	};
	const float titleHeight = measure(fonts.strong, title);
	const float textHeight = measure(nullptr, text);
	card.height = std::round(2.f * pad + titleHeight + px(tokens::SPACE_1) + textHeight +
	                         px(tokens::SPACE_4) + ImGui::GetFrameHeight());
	const std::vector<tour::Rect> targets = tourTargets();
	card = tour::place(targets, card, window, px(tokens::SPACE_3));
	card.x = std::round(card.x);
	card.y = std::round(card.y);

	// The rest a little darker, the outlines, the card
	ImDrawList* draw = ImGui::GetWindowDrawList();
	const float radius = px(tokens::RADIUS_CARD);
	const bool dark = theme::look() == theme::Look::Dark;
	shade(draw, window, targets, u32({0.f, 0.f, 0.f, dark ? SHADE_DARK : SHADE_LIGHT}));
	for (const tour::Rect& r : targets) {
		// ImGui draws half a pixel inside the edge: undone, so that the 2 px line is sharp
		draw->AddRect({r.x - 0.5f, r.y - 0.5f}, {r.right() + 0.5f, r.bottom() + 0.5f}, u32(ui::ACCENT),
		              px(tokens::RADIUS_CONTROL), 0, px(tokens::FOCUS_RING));
	}
	// Each step's card fades in
	const std::string id = std::format("tour{}", tour_->at);
	ImGui::PushStyleVar(ImGuiStyleVar_Alpha, std::max(0.05f, ui::appear(ImGui::GetID(id.c_str()), true)));
	draw->AddRectFilled({card.x, card.y}, {card.right(), card.bottom()}, u32(vec4(t.popup)), radius);
	draw->AddRect({card.x, card.y}, {card.right(), card.bottom()}, u32(vec4(t.borderStrong)), radius, 0,
	              px(tokens::BORDER));
	float y = card.y + pad;
	auto write = [&](ImFont* font, const std::string& what, ImVec4 colour) {
		if (font) {
			ImGui::PushFont(font);
		}
		ImGui::SetCursorScreenPos({card.x + pad, y});
		ImGui::PushTextWrapPos(card.x + pad + inner);
		ImGui::PushStyleColor(ImGuiCol_Text, colour);
		ImGui::TextUnformatted(what.c_str());
		ImGui::PopStyleColor();
		ImGui::PopTextWrapPos();
		if (font) {
			ImGui::PopFont();
		}
	};
	write(fonts.strong, title, ui::ACCENT);
	y += titleHeight + px(tokens::SPACE_1);
	write(nullptr, text, vec4(t.uiText));
	y += textHeight + px(tokens::SPACE_4) + (ImGui::GetFrameHeight() - ImGui::GetTextLineHeight()) / 2.f;
	write(nullptr, number, ui::MUTED);

	// The buttons from the right: Next, Back, Skip (on the last step Done does the same)
	tour::Move move = tour::Move::None;
	float x = card.right() - pad;
	const float row = card.bottom() - pad - ImGui::GetFrameHeight();
	auto button = [&](std::string_view label, ui::ButtonKind kind, const char* tip, tour::Move does) {
		const std::string name(label);
		const float width = std::round(ImGui::CalcTextSize(name.c_str()).x +
		                               2.f * std::max(ImGui::GetStyle().FramePadding.x, px(tokens::SPACE_3)));
		x -= width;
		ImGui::SetCursorScreenPos({x, row});
		if (ui::button(name.c_str(), {width, 0.f}, kind, tip)) {
			move = does;
		}
		x -= px(tokens::SPACE_2);
	};
	button(last ? tour::DONE : tour::NEXT, ui::ButtonKind::Primary, "Enter or \u2192", tour::Move::Next);
	ImGui::BeginDisabled(tour_->at == 0);
	button(tour::BACK, ui::ButtonKind::Secondary, "\u2190", tour::Move::Back);
	ImGui::EndDisabled();
	if (!last) {
		button(tour::SKIP, ui::ButtonKind::Secondary, "End the tour  (Esc)", tour::Move::Skip);
	}
	ImGui::PopStyleVar();
	ImGui::End();
	moveTour(move);
}
