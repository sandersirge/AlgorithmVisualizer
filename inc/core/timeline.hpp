#pragma once

#include <algorithm>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <format>
#include <optional>
#include <string>
#include <string_view>
#include <vector>

// The marks on the step slider: small ticks where the whole steps (passes, merges, node expansions)
// start, and breakpoint marks. Which steps get a mark at a slider width, what a click snaps to and the
// text for the step under the pointer. No drawing here; web/src/app/shared/timeline.ts is the same, with
// the same tests. Steps are playback positions (0 = the start, n = after n events) and pixels are measured
// from the slider's position of step 0; `width` is the distance to the position of the last step.
namespace timeline {

inline constexpr double TICK_SPACING = 6.0;   // the closest two ticks get, in pixels at scale 1
inline constexpr double BREAK_SPACING = 12.0; // the same for breakpoint marks, which are wider
inline constexpr double SNAP_DISTANCE = 5.0;  // a click this close to a breakpoint mark goes to it
inline constexpr double DRAG_DISTANCE = 4.0;  // a press that moved further is a drag, which never snaps
// Rounding must not drop every other one of evenly spaced marks
inline constexpr double ROUNDING = 1e-6;

using Steps = std::vector<std::uint32_t>; // ascending

struct Marks {
	Steps ticks;
	Steps breakpoints;
	bool operator==(const Marks&) const = default;
};

inline double position(std::size_t step, std::size_t total, double width) {
	return total == 0 ? 0.0 : static_cast<double>(step) / static_cast<double>(total) * width;
}

// The step under a pixel, clamped to the run
inline std::size_t stepAt(double x, std::size_t total, double width) {
	if (width <= 0.0) {
		return 0;
	}
	double share = std::clamp(x / width, 0.0, 1.0);
	return static_cast<std::size_t>(std::floor(share * static_cast<double>(total) + 0.5));
}

// Every how many units get a tick, like a ruler: the first of 1, 2, 5, 10, 20, 50, ... that keeps `count`
// ticks at least `spacing` apart on average
inline std::size_t tickStride(std::size_t count, double width, double spacing) {
	double needed = static_cast<double>(count) * spacing;
	for (std::size_t power = 1;; power *= 10) {
		for (std::size_t factor : {1U, 2U, 5U}) {
			// Without a width nothing fits: one tick at most
			if (static_cast<double>(power * factor) * width >= needed || power * factor >= count) {
				return power * factor;
			}
		}
	}
}

// The marks to draw. Breakpoint marks closer than their spacing become one (the first). Ticks give
// way to each other and to a breakpoint mark over them (within half their spacing). The work depends on the
// width, not on the length of the run.
inline Marks layout(const Steps& starts, const Steps& breaks, std::size_t total, double width,
                    double tickSpacing = TICK_SPACING, double breakSpacing = BREAK_SPACING) {
	Marks marks;
	if (total == 0 || width <= 0.0) {
		return marks;
	}
	auto at = [&](std::uint32_t step) { return position(step, total, width); };
	for (auto it = breaks.begin(); it != breaks.end();) {
		marks.breakpoints.push_back(*it);
		double next = at(*it) + breakSpacing - ROUNDING;
		it = std::partition_point(it + 1, breaks.end(), [&](std::uint32_t step) { return at(step) < next; });
	}
	std::size_t stride = tickStride(starts.size(), width, tickSpacing);
	const double cover = tickSpacing / 2.0;
	auto mark = marks.breakpoints.begin();
	double last = -tickSpacing;
	for (std::size_t i = stride - 1; i < starts.size(); i += stride) {
		double x = at(starts[i]);
		while (mark != marks.breakpoints.end() && at(*mark) <= x - cover) {
			++mark;
		}
		bool nearMark = mark != marks.breakpoints.end() && at(*mark) < x + cover;
		if (x - last >= tickSpacing - ROUNDING && !nearMark) {
			marks.ticks.push_back(starts[i]);
			last = x;
		}
	}
	return marks;
}

// The breakpoint mark a click at x goes to: the nearest within `distance`, if any
inline std::optional<std::size_t> snap(double x, const Steps& marks, std::size_t total, double width,
                                       double distance = SNAP_DISTANCE) {
	std::optional<std::size_t> best;
	double closest = distance + 2.0 * ROUNDING; // exactly at the limit is still within reach
	for (std::uint32_t step : marks) {
		double away = std::abs(position(step, total, width) - x);
		if (away < closest - ROUNDING) { // halfway between two marks: the first, on every compiler
			closest = away;
			best = step;
		}
	}
	return best;
}

// The number of the unit a step is in (1 = the first; 0 = before the first)
inline std::size_t unitNumber(const Steps& starts, std::size_t step) {
	return static_cast<std::size_t>(std::ranges::upper_bound(starts, step) - starts.begin());
}

struct HoverText {
	std::string title;  // "Step 12 · pass 3"
	std::string detail; // "Line 5: if a[j] > a[j + 1]"; empty for a step without a line
	bool operator==(const HoverText&) const = default;
};

// The text for the step under the pointer. `line` is the pseudocode line of the step's event (0-based, -1
// = none) and `code` its text. The caption itself needs the state at that step, so it is not shown.
inline HoverText hoverText(std::size_t step, const Steps& starts, std::string_view unit, int line,
                           std::string_view code, bool breakpoint) {
	HoverText text{.title = std::format("Step {}", step), .detail = {}};
	std::size_t number = unitNumber(starts, step);
	if (!unit.empty() && number > 0) {
		bool begins = starts[number - 1] == step;
		text.title += std::format(" · {}{} {}", begins ? "start of " : "", unit, number);
	}
	if (line >= 0 && !code.empty()) {
		code.remove_prefix(std::min(code.find_first_not_of(' '), code.size()));
		text.detail = std::format("{} {}: {}", breakpoint ? "Breakpoint, line" : "Line", line + 1, code);
	}
	return text;
}

// Where the units and the breakpoint hits of a run are. update() reads only the events recorded since the
// last call; a new run or other breakpoints start over.
class Index {
public:
	// run: a number that changes with every new run; history: its recorded events
	template <typename History>
	void update(std::size_t run, const History& history, const std::vector<bool>& breakpoints) {
		if (run != run_) {
			run_ = run;
			scanned_ = 0;
			starts_.clear();
			breaks_.clear();
			lines_ = breakpoints;
			revision_++;
		} else if (lines_ != breakpoints) {
			lines_ = breakpoints;
			breaks_.clear();
			for (std::size_t i = 0; i < scanned_; i++) {
				addBreak(i, history[i].line);
			}
			revision_++;
		}
		if (scanned_ < history.size()) {
			revision_++;
		}
		for (; scanned_ < history.size(); scanned_++) {
			// A unit starts at the step before its first event is applied: coarse steps stop there
			if (history[scanned_].begins) {
				starts_.push_back(static_cast<std::uint32_t>(scanned_));
			}
			addBreak(scanned_, history[scanned_].line);
		}
	}

	const Steps& starts() const { return starts_; }
	// The steps right after an event on a breakpoint line, where playing pauses
	const Steps& breaks() const { return breaks_; }
	bool isBreak(std::size_t step) const { return std::ranges::binary_search(breaks_, step); }
	// Changes whenever the lists may have
	std::size_t revision() const { return revision_; }

private:
	void addBreak(std::size_t event, int line) {
		if (line >= 0 && static_cast<std::size_t>(line) < lines_.size() &&
		    lines_[static_cast<std::size_t>(line)]) {
			breaks_.push_back(static_cast<std::uint32_t>(event + 1));
		}
	}

	std::size_t run_ = static_cast<std::size_t>(-1);
	std::size_t scanned_ = 0;
	std::size_t revision_ = 0;
	Steps starts_;
	Steps breaks_;
	std::vector<bool> lines_; // the breakpoints breaks_ was made for
};

} // namespace timeline
