// The status bar along the bottom of the window: the state pill (with a pulsing dot while something
// runs), the tab and algorithm, the step and speed, the input, the look and the last message. The text
// and which items a narrow window hides come from gui/status_bar.hpp; this draws them.
#include "gui/app.hpp"
#include "gui/playback.hpp"
#include "gui/scale.hpp"
#include "gui/status_bar.hpp"
#include "gui/theme.hpp"
#include "gui/ui.hpp"

#include <imgui.h>

#include <algorithm>
#include <array>
#include <cmath>
#include <numbers>
#include <string>

namespace {

ImVec4 vec4(sf::Color c, float alpha = 1.f) {
	return {c.r / 255.f, c.g / 255.f, c.b / 255.f, alpha};
}

ImU32 u32(sf::Color c, float alpha = 1.f) {
	return ImGui::GetColorU32(vec4(c, alpha));
}

sf::Color mixed(sf::Color a, sf::Color b, float t) {
	auto channel = [t](std::uint8_t x, std::uint8_t y) {
		return static_cast<std::uint8_t>(std::lround(x + (y - x) * t));
	};
	return {channel(a.r, b.r), channel(a.g, b.g), channel(a.b, b.b)};
}

// The pill's colour per state (the web app's status bar uses the same roles)
sf::Color stateColour(status_bar::State state, const theme::Colors& t) {
	using status_bar::State;
	switch (state) {
	case State::Playing:
	case State::RaceRunning:
		return t.success;
	case State::Finished:
	case State::Quiz:
	case State::Benchmark:
		return t.accent;
	case State::Editing:
		return t.warning;
	case State::Recording:
		return t.swap;
	case State::RaceFinished:
		return t.gold;
	case State::Ready:
	case State::Paused:
	case State::RacePaused:
		break;
	}
	return t.accent2;
}

// States that show a pulsing dot (something runs)
bool pulses(status_bar::State state) {
	using status_bar::State;
	return state == State::Playing || state == State::RaceRunning || state == State::Recording ||
	       state == State::Benchmark;
}

// The end of `text` that fits in `width`, with an ellipsis in front (paths keep their file name)
std::string fitEnd(const std::string& text, float width) {
	if (ImGui::CalcTextSize(text.c_str()).x <= width) {
		return text;
	}
	std::size_t start = 0;
	while (start < text.size()) {
		start++;
		while (start < text.size() && (static_cast<unsigned char>(text[start]) & 0xC0) == 0x80) {
			start++; // not inside a UTF-8 character
		}
		std::string shown = "…" + text.substr(start);
		if (ImGui::CalcTextSize(shown.c_str()).x <= width) {
			return shown;
		}
	}
	return "…";
}

} // namespace

float App::statusHeight() const {
	return statusBarOn_ ? std::round(scale::px(status_bar::HEIGHT) * theme::textScale()) : 0.f;
}

void App::watchNotices() {
	// A new export or scenario message becomes the notice (an emptied one does not)
	for (auto [message, seen] :
	     {std::pair{&exportMessage_, &seenExport_}, {&scenarioMessage_, &seenScenario_}}) {
		if (*message != *seen) {
			*seen = *message;
			if (!message->empty()) {
				notice_ = *message;
				noticeClock_.restart();
			}
		}
	}
}

void App::statusBar() {
	watchNotices();
	if (!statusBarOn_) {
		return;
	}
	using scale::px;
	namespace tokens = theme::tokens;
	using status_bar::Item;
	const theme::Colors& t = theme::colors();
	auto size = sf::Vector2f(window_.getSize());
	float height = statusHeight();
	ImGui::SetNextWindowPos(ImVec2{0.f, size.y - height});
	ImGui::SetNextWindowSize(ImVec2{size.x, height});
	ImGui::PushStyleVar(ImGuiStyleVar_WindowPadding, ImVec2{0.f, 0.f});
	ImGui::PushStyleColor(ImGuiCol_WindowBg, vec4(t.statusBar));
	ImGui::Begin("Status", nullptr,
	             ImGuiWindowFlags_NoMove | ImGuiWindowFlags_NoResize | ImGuiWindowFlags_NoCollapse |
	                 ImGuiWindowFlags_NoTitleBar | ImGuiWindowFlags_NoBringToFrontOnFocus |
	                 ImGuiWindowFlags_NoScrollbar | ImGuiWindowFlags_NoScrollWithMouse |
	                 ImGuiWindowFlags_NoNav);
	ImGui::PopStyleColor();
	ImGui::PopStyleVar();
	const ui::Fonts& fonts = ui::fonts();
	if (fonts.small) {
		ImGui::PushFont(fonts.small);
	}
	ImDrawList* draw = ImGui::GetWindowDrawList();
	ImVec2 origin = ImGui::GetWindowPos();
	draw->AddLine(origin, {origin.x + size.x, origin.y}, u32(t.border), px(tokens::BORDER));

	// What to show
	status_bar::Info info = mode().status();
	info.tab = mode().name();
	if (recording_) {
		info.state = status_bar::State::Recording;
		info.frames = recording_->gif->frames();
	}
	double age = noticeClock_.getElapsedTime().asSeconds();
	float noticeAlpha = notice_.empty() ? 0.f : status_bar::noticeAlpha(age);
	if (noticeAlpha <= 0.f) {
		notice_.clear();
	}
	std::array<std::string, status_bar::ITEMS> texts;
	auto text = [&texts](Item item) -> std::string& { return texts[static_cast<std::size_t>(item)]; };
	text(Item::State) = status_bar::pillText(info);
	text(Item::Tab) = info.tab;
	text(Item::Algorithm) = info.algorithm;
	text(Item::Step) = status_bar::stepText(info);
	text(Item::Speed) = status_bar::speedText(info.speed, info.operations);
	text(Item::Input) = info.input;
	text(Item::Look) = status_bar::lookText(theme::lookId(theme::look()), theme::paletteId(theme::palette()));
	text(Item::Size) = status_bar::sizeText(scale::factor(), theme::textSize());
	float pad = px(tokens::SPACE_3);
	float available = size.x - 2.f * pad;
	// Long messages show their end (a path's file name), in at most 40% of the bar
	text(Item::Notice) =
	    notice_.empty() ? std::string{} : fitEnd(notice_, std::max(px(80.f), available * 0.4f));

	float pillPad = px(tokens::SPACE_2);
	float dot = px(6.f);
	std::array<float, status_bar::ITEMS> widths{};
	for (std::size_t i = 0; i < status_bar::ITEMS; i++) {
		widths[i] = texts[i].empty() ? 0.f : ImGui::CalcTextSize(texts[i].c_str()).x;
	}
	widths[static_cast<std::size_t>(Item::State)] += 2.f * pillPad + dot + px(tokens::SPACE_2);
	float gap = px(tokens::SPACE_4);
	auto shown = status_bar::fit(widths, available, gap);
	auto width = [&widths](Item item) { return widths[static_cast<std::size_t>(item)]; };
	auto visible = [&shown](Item item) { return shown[static_cast<std::size_t>(item)]; };

	float lineHeight = ImGui::GetTextLineHeight();
	float textY = origin.y + std::round((height - lineHeight) / 2.f);
	float dividerTop = origin.y + px(tokens::SPACE_1) + px(2.f);
	float dividerBottom = origin.y + height - px(tokens::SPACE_1) - px(2.f);
	// An item: plain text, or a button (with a tooltip) whose text brightens on hover. Returns true
	// when clicked.
	auto item = [&](Item which, float x, sf::Color colour, const char* tip, bool divider) {
		const std::string& label = text(which);
		bool clicked = false;
		if (tip) {
			ImGui::SetCursorScreenPos({x, origin.y});
			ImGui::PushID(static_cast<int>(which));
			clicked = ImGui::InvisibleButton("item", {width(which), height});
			bool hovered = ImGui::IsItemHovered();
			ImGui::PopID();
			ui::tooltip(tip);
			if (hovered) {
				colour = t.uiText;
				draw->AddLine({x, textY + lineHeight}, {x + width(which), textY + lineHeight},
				              u32(colour, 0.6f), px(tokens::BORDER));
			}
		}
		float alpha = which == Item::Notice ? noticeAlpha : 1.f;
		draw->AddText({x, textY}, u32(colour, alpha), label.c_str());
		if (divider) {
			float line = x - gap / 2.f;
			draw->AddLine({line, dividerTop}, {line, dividerBottom}, u32(t.border), px(tokens::BORDER));
		}
		return clicked;
	};

	// Left: the pill, the tab, the algorithm
	float x = origin.x + pad;
	{
		sf::Color colour = stateColour(info.state, t);
		sf::Color fill = mixed(t.statusBar, colour, 0.18f);
		sf::Color ink = theme::readable(colour, fill);
		float pillHeight = std::min(height - px(6.f), lineHeight + px(4.f));
		float top = origin.y + std::round((height - pillHeight) / 2.f);
		ImVec2 min{x, top};
		ImVec2 max{x + width(Item::State), top + pillHeight};
		draw->AddRectFilled(min, max, u32(fill), pillHeight / 2.f);
		draw->AddRect(min, max, u32(colour, 0.45f), pillHeight / 2.f, 0, px(tokens::BORDER));
		// The dot pulses while something runs (steady with reduced motion)
		float pulse = 1.f;
		if (pulses(info.state) && !ui::reducedMotion()) {
			float phase = statusClock_.getElapsedTime().asSeconds() * 2.f * std::numbers::pi_v<float> / 1.6f;
			pulse = 0.55f + 0.45f * (0.5f + 0.5f * std::cos(phase));
		}
		ImVec2 centre{x + pillPad + dot / 2.f, top + pillHeight / 2.f};
		if (pulses(info.state) && !ui::reducedMotion()) {
			draw->AddCircleFilled(centre, dot / 2.f + px(3.f) * (1.f - pulse), u32(colour, 0.35f * pulse));
		}
		draw->AddCircleFilled(centre, dot / 2.f, u32(colour, pulse));
		draw->AddText({x + pillPad + dot + px(tokens::SPACE_2), textY}, u32(ink), text(Item::State).c_str());
		x += width(Item::State) + gap;
	}
	for (Item which : {Item::Tab, Item::Algorithm}) {
		if (visible(which)) {
			item(which, x, which == Item::Tab ? t.uiMuted : t.uiText, nullptr, which == Item::Algorithm);
			x += width(which) + gap;
		}
	}
	float leftEnd = x - gap;

	// Right (from the right edge): the notice, the size, the look, the input
	float right = origin.x + size.x - pad;
	for (Item which : {Item::Notice, Item::Size, Item::Look, Item::Input}) {
		if (!visible(which)) {
			continue;
		}
		float at = right - width(which);
		bool dividerAfter = right < origin.x + size.x - pad; // a divider to its right
		if (which == Item::Notice) {
			std::string path = status_bar::noticePath(notice_);
			sf::Color colour =
			    status_bar::noticeIsError(notice_) ? theme::readable(t.swap, t.statusBar) : t.accent;
			if (item(which, at, colour, path.empty() ? nullptr : "Click to copy the path", false) &&
			    !path.empty()) {
				ImGui::SetClipboardText(path.c_str());
				notice_ = "Copied the path";
				noticeClock_.restart();
			}
		} else if (which == Item::Look) {
			if (item(which, at, t.uiMuted, "Switch between the dark and light theme (About: View)", false)) {
				theme::set(theme::look() == theme::Look::Dark ? theme::Look::Light : theme::Look::Dark,
				           theme::palette());
			}
		} else {
			item(which, at, t.uiMuted, nullptr, false);
		}
		if (dividerAfter) {
			float line = right + gap / 2.f;
			draw->AddLine({line, dividerTop}, {line, dividerBottom}, u32(t.border), px(tokens::BORDER));
		}
		right = at - gap;
	}
	float rightStart = right + gap;

	// Middle: the step and speed, centred in the window when there is room, else after the left items
	float middle = 0.f;
	int middleCount = 0;
	for (Item which : {Item::Step, Item::Speed}) {
		if (visible(which)) {
			middle += width(which) + (middleCount++ > 0 ? gap : 0.f);
		}
	}
	if (middleCount > 0) {
		float centred = origin.x + (size.x - middle) / 2.f;
		x = std::clamp(centred, leftEnd + gap, std::max(leftEnd + gap, rightStart - gap - middle));
		bool first = true;
		for (Item which : {Item::Step, Item::Speed}) {
			if (!visible(which)) {
				continue;
			}
			if (which == Item::Step) {
				item(which, x, t.uiText, nullptr, false);
			} else if (item(which, x, t.uiMuted, "Change the speed (+ and - also work)", !first)) {
				playback::focusSpeed = true;
			}
			first = false;
			x += width(which) + gap;
		}
	}
	if (fonts.small) {
		ImGui::PopFont();
	}
	ImGui::End();
}
