#pragma once

#include <cstdint>
#include <optional>
#include <span>
#include <string>
#include <string_view>
#include <vector>

// The short tour of the app on the first start: its steps (texts and what they point at), when it starts by
// itself, what the keys do and where its card goes. No window or ImGui here, so gui_logic_test checks it;
// the web app has the same tables and rules in web/src/app/shared/tour.ts (tour.spec.ts mirrors the tests).
namespace tour {

struct Step {
	std::string_view id;
	// The tab whose toolbar the step is about; empty: any tab without its own version of the step
	std::string_view tab;
	std::string_view title, text;
	// What is outlined, separated by spaces; the card goes beside the last one that is visible:
	// tabs, controls (choosing the algorithm), playback, explanation, toolbar, search, corner (the focus
	// and "?" buttons)
	std::string_view parts;
};

// The buttons and other words, in the order of listing(); COUNT's two numbers are the step and how many
inline constexpr std::string_view BACK = "Back", NEXT = "Next", DONE = "Done", SKIP = "Skip",
                                  COUNT = "{} of {}", SHOW = "Show the tour";

// The steps to show on a tab ("sort", "grid", "graph", "structures"). toolbar: its edit tools are there now
// (not in the grid's race).
std::vector<Step> steps(std::string_view tab, bool toolbar);
bool points(const Step& step, std::string_view part);

enum class Move { None, Back, Next, Skip };
// Enter and Right go on, Left goes back, Escape ends it; every other key does nothing while it is shown.
// Keys by their web names: "ArrowRight", ...
Move keyMove(std::string_view key);
// The step after a move, nullopt when the tour is over. Back stays on the first step.
std::optional<int> moved(int step, Move move, int count);

// Whether the tour starts by itself
struct Launch {
	bool keeps = true;                       // settings are kept (else it would come back every time)
	bool saved = false;                      // there are settings of an earlier run
	std::optional<bool> done = std::nullopt; // the setting app.tour_done; false: it was shown and not ended
	bool automated = false;                  // screenshots, recordings, tests
	bool content = false;                    // started to open something: a scenario, a link with options
};
bool starts(const Launch& launch);
inline constexpr std::string_view DONE_KEY = "app.tour_done";

// The option tour=on, tour=N (a step from 1) or tour=off: the step to start with (-1: off), nullopt for
// anything else
std::optional<int> parseOption(std::string_view value, int count);

struct Rect {
	float x = 0.f, y = 0.f, width = 0.f, height = 0.f;
	float right() const { return x + width; }
	float bottom() const { return y + height; }
	bool operator==(const Rect&) const = default;
};
// Where a card (its position is ignored) goes in a window: beside the last target, over none of them, `gap`
// from it and from the window's edges. Below or above wide targets, right or left of tall ones, else where
// there is room; when it fits nowhere, over the target's end at the window's edge; without targets in the
// middle.
Rect place(std::span<const Rect> targets, Rect card, Rect window, float gap);

// The tables as text, and its FNV-1a hash: the same as the web app's
std::string listing();
std::uint32_t listingHash();

} // namespace tour
