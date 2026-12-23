#include "gui/panel_layout.hpp"

#include "core/settings.hpp"

#include <algorithm>
#include <cmath>
#include <cstdlib>
#include <optional>
#include <string>

namespace panel_layout {

const Limits& limits(Side side) {
	return side == Side::Left ? LEFT : RIGHT;
}

float clampWidth(Side side, float width) {
	const Limits& l = limits(side);
	return std::isfinite(width) ? std::clamp(width, l.min, l.max) : l.initial;
}

float room(Side side, float other, float window) {
	const Limits& l = limits(side);
	return std::max(l.min, std::min(l.max, window - MIDDLE_SHARE * window - other));
}

Drag drag(Side side, float wanted, float before, float other, float window) {
	const Limits& l = limits(side);
	if (wanted < l.min - SNAP) {
		return {false, clampWidth(side, before)};
	}
	return {true, std::min(std::max(wanted, l.min), room(side, other, window))};
}

float fit(float left, float right, float window) {
	float allowed = window - MIDDLE_SHARE * window;
	float total = left + right;
	return total > allowed && total > 0.f ? std::max(0.f, allowed) / total : 1.f;
}

float easeOut(float t) {
	t = std::clamp(t, 0.f, 1.f);
	return 1.f - (1.f - t) * (1.f - t) * (1.f - t);
}

void Tween::jump(float value) {
	from_ = to_ = value_ = value;
	t_ = 1.f;
}

void Tween::retarget(float target) {
	if (target == to_) {
		return;
	}
	from_ = value_;
	to_ = target;
	t_ = value_ == target ? 1.f : 0.f;
}

bool Tween::step(float dt) {
	if (!moving()) {
		return false;
	}
	if (dt > 0.f) {
		t_ = std::min(1.f, t_ + dt / DURATION);
		value_ = t_ >= 1.f ? to_ : from_ + (to_ - from_) * easeOut(t_);
		// Rounding must not carry it past the target
		value_ = from_ < to_ ? std::min(value_, to_) : std::max(value_, to_);
	}
	return moving();
}

float shown(const State& state, Side side, bool focus) {
	return focus ? 0.f : state.shown(side);
}

void panelKey(State& state, bool& focus, Side side) {
	state.open(side) = focus || !state.open(side);
	focus = false;
}

namespace {

constexpr std::string_view LEFT_WIDTH = "layout.left_width";
constexpr std::string_view RIGHT_WIDTH = "layout.right_width";
constexpr std::string_view LEFT_OPEN = "layout.left_open";
constexpr std::string_view RIGHT_OPEN = "layout.right_open";
constexpr std::string_view REDUCED_MOTION = "app.reduced_motion";

bool parseSwitch(std::string_view text, bool& out) {
	if (text == "on" || text == "true" || text == "1") {
		out = true;
		return true;
	}
	if (text == "off" || text == "false" || text == "0") {
		out = false;
		return true;
	}
	return false;
}

// A switch setting (true/false, 1/0 or on/off as in --option), or the fallback
bool readSwitch(const Settings& settings, std::string_view key, bool fallback) {
	bool on = fallback;
	std::optional<std::string> text = settings.get(key);
	return text && parseSwitch(*text, on) ? on : fallback;
}

} // namespace

State load(const Settings& settings) {
	State state;
	state.leftWidth = static_cast<float>(settings.getDouble(LEFT_WIDTH, LEFT.initial, LEFT.min, LEFT.max));
	state.rightWidth =
	    static_cast<float>(settings.getDouble(RIGHT_WIDTH, RIGHT.initial, RIGHT.min, RIGHT.max));
	// Older versions kept only whether the panels were open
	state.leftOpen = readSwitch(settings, LEFT_OPEN, readSwitch(settings, "app.left_panel", true));
	state.rightOpen = readSwitch(settings, RIGHT_OPEN, readSwitch(settings, "app.right_panel", true));
	state.reducedMotion = readSwitch(settings, REDUCED_MOTION, false);
	return state;
}

void save(const State& state, Settings& settings) {
	settings.setInt(LEFT_WIDTH, std::lround(state.leftWidth));
	settings.setInt(RIGHT_WIDTH, std::lround(state.rightWidth));
	settings.setBool(LEFT_OPEN, state.leftOpen);
	settings.setBool(RIGHT_OPEN, state.rightOpen);
	settings.setBool(REDUCED_MOTION, state.reducedMotion);
}

bool isOption(std::string_view name) {
	return name == LEFT_WIDTH || name == RIGHT_WIDTH || name == LEFT_OPEN || name == RIGHT_OPEN ||
	       name == REDUCED_MOTION || name == "reduced_motion";
}

bool setOption(State& state, std::string_view name, std::string_view value) {
	if (name == LEFT_WIDTH || name == RIGHT_WIDTH) {
		// strtof, not from_chars: floating-point from_chars needs macOS 26 (the package targets older)
		std::string text(value);
		char* end = nullptr;
		float width = std::strtof(text.c_str(), &end);
		if (text.empty() || end != text.c_str() + text.size() || !std::isfinite(width)) {
			return false;
		}
		Side side = name == LEFT_WIDTH ? Side::Left : Side::Right;
		state.width(side) = clampWidth(side, width);
		return true;
	}
	bool on = false;
	if (!parseSwitch(value, on)) {
		return false;
	}
	if (name == LEFT_OPEN) {
		state.leftOpen = on;
	} else if (name == RIGHT_OPEN) {
		state.rightOpen = on;
	} else if (name == REDUCED_MOTION || name == "reduced_motion") {
		state.reducedMotion = on;
	} else {
		return false;
	}
	return true;
}

} // namespace panel_layout
