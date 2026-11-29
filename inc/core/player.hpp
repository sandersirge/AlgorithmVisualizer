#pragma once

#include "core/event.hpp"
#include "core/generator.hpp"

#include <algorithm>
#include <cmath>
#include <cstddef>
#include <utility>
#include <vector>

// Plays an algorithm's events on a visual state: step forward and back, jump to any recorded step,
// play at a speed in steps per second. Events are pulled from the algorithm's generator only when
// they are needed (or by prefetch()) and recorded, so stepping back undoes recorded events.
//
// State needs free functions apply(State&, const Event&) and undo(State&, const Event&).
template <typename State>
class Player {
public:
	// Safety limit for algorithms that run very long (bogo sort, stooge sort, large inputs)
	static constexpr std::size_t DEFAULT_LIMIT = 2'000'000;
	static constexpr double MIN_SPEED = 0.5;
	static constexpr double MAX_SPEED = 20'000.0;

	void load(State initial, Generator<Event> generator, std::size_t limit = DEFAULT_LIMIT) {
		generator_ = std::move(generator);
		state_ = std::move(initial);
		history_.clear();
		cursor_ = 0;
		limit_ = limit;
		finished_ = false;
		limitReached_ = false;
		playing_ = false;
		accumulator_ = 0;
		breakCursor_ = static_cast<std::size_t>(-1);
	}

	// Drops the generator (do this before destroying the data it reads)
	void clear() { load(State{}, Generator<Event>{}); }

	// Applies the next event. Returns false at the end.
	bool stepForward() {
		if (cursor_ == history_.size() && !pull()) {
			return false;
		}
		apply(state_, history_[cursor_]);
		cursor_++;
		return true;
	}

	// Undoes the last applied event. Returns false at step 0.
	bool stepBack() {
		if (cursor_ == 0) {
			return false;
		}
		cursor_--;
		undo(state_, history_[cursor_]);
		return true;
	}

	// Coarse steps: from the start of one larger step (a pass, a merge, a node expansion: an event with
	// Event::begins) to the start of the next, so the state shows a whole step done. Breakpoints are
	// ignored. Returns false when there was nothing to do.
	bool stepUnitForward() {
		if (!stepForward()) {
			return false;
		}
		while (hasNext() && !history_[cursor_].begins) {
			stepForward();
		}
		return true;
	}

	// Back to the start of the current larger step, or of the previous one when already at a start
	bool stepUnitBack() {
		if (!stepBack()) {
			return false;
		}
		while (cursor_ > 0 && !history_[cursor_].begins) {
			stepBack();
		}
		return true;
	}

	// Breakpoints: playing pauses right after an event on one of these pseudocode lines
	void setBreakpoints(std::vector<bool> lines) { breakpoints_ = std::move(lines); }
	const std::vector<bool>& breakpoints() const { return breakpoints_; }
	// True while paused on the event where playback hit a breakpoint (still set on that line)
	bool atBreakpoint() const {
		return !playing_ && breakCursor_ == cursor_ && cursor_ > 0 && onBreakpoint(history_[cursor_ - 1]);
	}

	// Goes to the state after `step` events (pulls more events if needed; stops at the end)
	void seek(std::size_t step) {
		while (cursor_ > step && stepBack()) {
		}
		while (cursor_ < step && stepForward()) {
		}
	}

	void restart() {
		pause();
		seek(0);
	}

	// Runs the algorithm to its end (or the limit) and shows the final state
	void toEnd() {
		pause();
		while (pull()) {
		}
		seek(history_.size());
	}

	// Records up to `budget` more events without changing what is shown. Returns how many.
	std::size_t prefetch(std::size_t budget) {
		std::size_t pulled = 0;
		while (pulled < budget && pull()) {
			pulled++;
		}
		return pulled;
	}

	void play() {
		if (atEnd()) {
			restart();
		}
		playing_ = true;
	}
	void pause() {
		playing_ = false;
		accumulator_ = 0;
	}
	void togglePlay() { playing_ ? pause() : play(); }
	bool playing() const { return playing_; }

	void setSpeed(double stepsPerSecond) { speed_ = std::clamp(stepsPerSecond, MIN_SPEED, MAX_SPEED); }
	double speed() const { return speed_; }

	// Advances by speed * seconds steps while playing; pauses at the end or at a breakpoint
	void update(double seconds) {
		if (!playing_) {
			return;
		}
		accumulator_ += seconds * speed_;
		// Never more than one second worth of steps at once (e.g. after the window was dragged)
		accumulator_ = std::min(accumulator_, std::max(1.0, speed_));
		while (accumulator_ >= 1.0) {
			accumulator_ -= 1.0;
			if (!stepForward()) {
				pause();
				return;
			}
			if (onBreakpoint(history_[cursor_ - 1])) {
				pause();
				breakCursor_ = cursor_;
				return;
			}
		}
	}

	const State& state() const { return state_; }
	// The last applied event, or nullptr at step 0
	const Event* current() const { return cursor_ == 0 ? nullptr : &history_[cursor_ - 1]; }
	// The event the next stepForward() would apply (pulled from the generator if needed), or nullptr
	// at the end. The pointer is valid until the next pull.
	const Event* peek() { return hasNext() ? &history_[cursor_] : nullptr; }
	const std::vector<Event>& history() const { return history_; }
	std::size_t cursor() const { return cursor_; }
	std::size_t recorded() const { return history_.size(); }
	// True when the generator has finished (or the limit was hit), so recorded() is the total
	bool finished() const { return finished_; }
	bool limitReached() const { return limitReached_; }
	bool atEnd() const { return finished_ && cursor_ == history_.size(); }

private:
	// True when another event can be applied (pulls it from the generator if needed)
	bool hasNext() { return cursor_ < history_.size() || pull(); }

	bool onBreakpoint(const Event& event) const {
		return event.line >= 0 && static_cast<std::size_t>(event.line) < breakpoints_.size() &&
		       breakpoints_[static_cast<std::size_t>(event.line)];
	}

	bool pull() {
		if (finished_) {
			return false;
		}
		if (history_.size() >= limit_) {
			finished_ = true;
			limitReached_ = generator_.next().has_value(); // more steps were coming
			return false;
		}
		auto event = generator_.next();
		if (!event) {
			finished_ = true;
			return false;
		}
		history_.push_back(*event);
		return true;
	}

	Generator<Event> generator_;
	State state_{};
	std::vector<Event> history_;
	std::size_t cursor_ = 0;
	std::size_t limit_ = DEFAULT_LIMIT;
	bool finished_ = true;
	bool limitReached_ = false;
	bool playing_ = false;
	double speed_ = 20.0;
	double accumulator_ = 0;
	std::vector<bool> breakpoints_;                          // by pseudocode line
	std::size_t breakCursor_ = static_cast<std::size_t>(-1); // where playing last stopped at a breakpoint
};
