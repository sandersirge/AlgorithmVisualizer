#include "gui/tour.hpp"

#include <algorithm>
#include <array>
#include <charconv>
#include <format>

namespace tour {

namespace {

constexpr Step STEPS[] = {
    {"choose", "", "Choose an algorithm", "Pick a tab, then an algorithm at the top of the controls.",
     "tabs controls"},
    {"play", "", "Watch it run",
     "Play and step with the buttons, or with Space, \u2190 and \u2192. Drag the slider to go to any step.",
     "playback"},
    {"explain", "", "Follow each step",
     "The explanation says what a step does and marks its line in the code. Click a line to set a "
     "breakpoint: playing stops there.",
     "explanation"},
    {"edit", "grid", "Draw on the grid",
     "Paint walls and weights with the tools above the drawing, or right-click a cell.", "toolbar"},
    {"edit", "graph", "Edit the graph",
     "Pick a tool above the drawing, or right-click a node, an edge or an empty place.", "toolbar"},
    {"edit", "", "Draw your own input",
     "The Grid and Graph tabs have tools for it above the drawing, and a menu on right-click.", "tabs"},
    {"find", "", "Find everything else",
     "Search (Ctrl+K) finds algorithms and actions, focus mode (Z) hides the panels and ? lists every "
     "shortcut.",
     "search corner"},
};

constexpr std::string_view LABELS[] = {BACK, NEXT, DONE, SKIP, COUNT, SHOW};

bool overlap(const Rect& a, const Rect& b) {
	return a.x < b.right() && b.x < a.right() && a.y < b.bottom() && b.y < a.bottom();
}

} // namespace

std::vector<Step> steps(std::string_view tab, bool toolbar) {
	const std::string_view own = toolbar ? tab : "";
	std::vector<Step> out;
	out.reserve(std::size(STEPS));
	for (const Step& s : STEPS) {
		// The tab's version of a step comes before the general one
		if ((s.tab.empty() || s.tab == own) && (out.empty() || out.back().id != s.id)) {
			out.push_back(s);
		}
	}
	return out;
}

bool points(const Step& step, std::string_view part) {
	return std::format(" {} ", step.parts).contains(std::format(" {} ", part));
}

Move keyMove(std::string_view key) {
	if (key == "Enter" || key == "ArrowRight") {
		return Move::Next;
	}
	return key == "ArrowLeft" ? Move::Back : key == "Escape" ? Move::Skip : Move::None;
}

std::optional<int> moved(int step, Move move, int count) {
	if (move == Move::Skip || (move == Move::Next && step + 1 >= count)) {
		return std::nullopt;
	}
	return move == Move::Next ? step + 1 : move == Move::Back ? std::max(0, step - 1) : step;
}

bool starts(const Launch& launch) {
	if (!launch.keeps || launch.automated || launch.content) {
		return false;
	}
	return launch.done ? !*launch.done : !launch.saved;
}

std::optional<int> parseOption(std::string_view value, int count) {
	if (value == "on" || value == "off") {
		return value == "on" ? 0 : -1;
	}
	int step = 0;
	const char* last = value.data() + value.size();
	auto [end, error] = std::from_chars(value.data(), last, step);
	if (error != std::errc{} || end != last || step < 1 || step > count) {
		return std::nullopt;
	}
	return step - 1;
}

Rect place(std::span<const Rect> targets, Rect card, Rect window, float gap) {
	const float minX = window.x + gap;
	const float minY = window.y + gap;
	const float maxX = std::max(minX, window.right() - gap - card.width);
	const float maxY = std::max(minY, window.bottom() - gap - card.height);
	auto at = [&](float x, float y) { return Rect{x, y, card.width, card.height}; };
	if (targets.empty()) {
		return at(std::max(minX, window.x + (window.width - card.width) / 2.f),
		          std::max(minY, window.y + (window.height - card.height) / 2.f));
	}
	const Rect& t = targets.back();
	// Centred along a wide target, from the top of a tall one
	const float alongX = std::clamp(t.x + (t.width - card.width) / 2.f, minX, maxX);
	const float alongY = std::clamp(t.y, minY, maxY);
	const Rect below = at(alongX, t.bottom() + gap);
	const Rect above = at(alongX, t.y - gap - card.height);
	const Rect right = at(t.right() + gap, alongY);
	const Rect left = at(t.x - gap - card.width, alongY);
	const std::array<Rect, 4> wide{below, above, right, left};
	const std::array<Rect, 4> tall{right, left, below, above};
	for (const Rect& r : t.width >= t.height ? wide : tall) {
		const bool inside = r.x >= minX && r.x <= maxX && r.y >= minY && r.y <= maxY;
		if (inside && std::ranges::none_of(targets, [&](const Rect& o) { return overlap(r, o); })) {
			return r;
		}
	}
	const bool roomBelow = window.bottom() - t.bottom() >= t.y - window.y;
	return at(alongX, roomBelow ? maxY : minY);
}

std::string listing() {
	std::string text;
	for (const Step& s : STEPS) {
		text += std::format("{}|{}|{}|{}|{}\n", s.id, s.tab, s.title, s.text, s.parts);
	}
	for (std::string_view label : LABELS) {
		text += std::format("{}\n", label);
	}
	return text;
}

std::uint32_t listingHash() {
	// Over the UTF-8 bytes
	std::uint32_t hash = 0x811C9DC5U;
	for (char c : listing()) {
		hash = (hash ^ static_cast<unsigned char>(c)) * 0x01000193U;
	}
	return hash;
}

} // namespace tour
