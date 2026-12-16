#pragma once

#include <algorithm>
#include <cstddef>
#include <limits>

// How far the animation of the step shown has got, for drawings that animate a step (swapped bars
// travel, a cell fades in, a particle runs along an edge). Only a single step forward or back
// animates; jumps (a seek, a restart, several steps in one frame) and fast playback land at once, so
// long runs stay fast. Works on the player's cursor and jump count (Player::jumps()), so it needs
// neither the player nor a window.
//
// Each frame: tick(seconds), then observe() after the player moved (and again before drawing, in case
// a button moved it after the update). progress() is then 0 right after a step and 1 at rest.
class StepClock {
public:
	static constexpr double HAND_SPEED = 4.0;    // a step by hand takes as long as at 4 steps/s
	static constexpr double MAX_DURATION = 0.32; // seconds: slow playback does not drag the motion
	static constexpr double FULL_SPEED = 30.0;   // steps/s: effects at full strength up to here,
	static constexpr double MAX_SPEED = 60.0;    // fading to nothing here; faster playback jumps
	static constexpr double LIVE_SECONDS = 5.0;  // idle effects run this long after the last change

	// Moves the time on (the last frame took `seconds`). Held clocks stand still.
	void tick(double seconds) {
		if (holding_) {
			return;
		}
		time_ += seconds;
		frame_ = seconds;
	}

	// The player shows step `cursor` after `jumps` jumps; playing at `speed` steps per second
	void observe(std::size_t cursor, std::size_t jumps, bool playing, double speed) {
		if (cursor == cursor_ && jumps == jumps_) {
			return;
		}
		bool single = jumps == jumps_ && (cursor == cursor_ + 1 || cursor + 1 == cursor_);
		forward_ = holding_ || cursor > cursor_;
		cursor_ = cursor;
		jumps_ = jumps;
		lastChange_ = time_;
		double stepsPerSecond = playing ? std::max(speed, 1e-3) : HAND_SPEED;
		strength_ = std::clamp((MAX_SPEED - stepsPerSecond) / (MAX_SPEED - FULL_SPEED), 0.0, 1.0);
		duration_ = std::min(MAX_DURATION, 1.0 / stepsPerSecond);
		// A step that lasts less than a frame would only flicker
		if (enabled_ && single && strength_ > 0.0 && duration_ >= frame_) {
			changedAt_ = time_;
		} else {
			changedAt_ = -std::numeric_limits<double>::infinity();
			epoch_++;
		}
	}

	// 0..1 through the animation of the step shown; 1 = at rest (also after a jump, or when off)
	double progress() const {
		if (holding_) {
			return held_;
		}
		if (!enabled_ || duration_ <= 0.0) {
			return 1.0;
		}
		return std::clamp((time_ - changedAt_) / duration_, 0.0, 1.0);
	}
	bool animating() const { return progress() < 1.0; }
	// True when the step animated went forward; false when it was undone (stepping back)
	bool forward() const { return forward_; }
	// 1 for hand steps and slow playback, falling to 0 at MAX_SPEED: effects that outlast a step
	// (fades, ripples, pulses) scale with it, so they thin out and vanish as playback speeds up
	double strength() const { return enabled_ ? (holding_ ? 1.0 : strength_) : 0.0; }
	// Seconds the animation of one step takes
	double duration() const { return duration_; }
	// Seconds since the start (stands still while held): for effects that run on, like pulses
	double time() const { return time_; }
	// Idle effects (pulses, marching dashes) run for a while after the step shown changed, then settle,
	// so a paused drawing stands still (and a GIF recording of it stops growing). liveliness() is 1
	// while they run, falling to 0 over the last second (0 when off); liveTime() is the time to drive
	// them with, which stops when they have settled.
	double liveliness() const {
		return enabled_ ? std::clamp(LIVE_SECONDS - (time_ - lastChange_), 0.0, 1.0) : 0.0;
	}
	double liveTime() const { return std::min(time_, lastChange_ + LIVE_SECONDS); }
	// Changes whenever the step shown changed without animating: drawings that fade items on their
	// own time (cells, nodes) put everything at rest then
	std::size_t epoch() const { return epoch_; }

	// Off: nothing animates (the "Smooth motion" setting)
	void setEnabled(bool on) { enabled_ = on; }
	bool enabled() const { return enabled_; }
	// Holds the animation at `fraction` of the step shown, as if that step was just taken forward
	// (screenshots of a step half-way). A negative fraction lets the clock run again.
	void hold(double fraction) {
		holding_ = fraction >= 0.0;
		held_ = std::clamp(fraction, 0.0, 1.0);
		forward_ = forward_ || holding_;
	}
	bool holding() const { return holding_; }

private:
	double time_ = 0.0;
	double frame_ = 0.0;
	double changedAt_ = -std::numeric_limits<double>::infinity();
	double lastChange_ = 0.0;
	double duration_ = MAX_DURATION;
	double strength_ = 1.0;
	double held_ = 1.0;
	std::size_t cursor_ = 0;
	std::size_t jumps_ = 0;
	std::size_t epoch_ = 0;
	bool forward_ = true;
	bool enabled_ = true;
	bool holding_ = false;
};
