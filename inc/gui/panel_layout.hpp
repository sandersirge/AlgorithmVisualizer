#pragma once

#include <string_view>

class Settings;

// The side panels' widths and open state and how they move: the width limits, the drawing area's share
// of the window, dragging a panel's inner edge (snapping it shut), and the ease-out when a panel opens or
// closes. No window or ImGui here, so gui_logic_test checks it; the web app has the same numbers in
// web/src/app/shared/panel-layout.ts.
namespace panel_layout {

enum class Side { Left, Right };

// Widths in unscaled pixels (the app multiplies them by the interface scale)
struct Limits {
	float min, max, initial;
};
inline constexpr Limits LEFT{240.f, 520.f, 330.f};
inline constexpr Limits RIGHT{300.f, 640.f, 420.f};
inline constexpr float COLLAPSED = 62.f;    // a collapsed panel leaves a strip of buttons
inline constexpr float SNAP = 80.f;         // dragged this far below its minimum, a panel snaps shut
inline constexpr float MIDDLE_SHARE = 0.4f; // the drawing area keeps at least this share of the window
inline constexpr float DURATION = 0.18f;    // seconds an open or close takes
inline constexpr float HANDLE = 6.f;        // the drag zone on a panel's inner edge

const Limits& limits(Side side);
float clampWidth(Side side, float width);
// The widest the panel may be next to the other panel (`other` wide) in a window `window` wide: the
// drawing area keeps its share. Never below the panel's minimum (fit() then shrinks both).
float room(Side side, float other, float window);

// Where dragging the inner edge leaves a panel. wanted: the width the mouse asks for; before: the open
// width when the drag started (kept when the panel snaps shut, so it reopens as it was).
struct Drag {
	bool open = true;
	float width = 0.f;
};
Drag drag(Side side, float wanted, float before, float other, float window);

// The factor (at most 1) both shown widths are multiplied by so the drawing area keeps its share
float fit(float left, float right, float window);

// The ease-out curve of the motion: 0 at t = 0, 1 at t >= 1, rising all the way
float easeOut(float t);

// A width that eases to its target over DURATION: it reaches the target exactly and never passes it
class Tween {
public:
	explicit Tween(float value = 0.f) : from_(value), to_(value), value_(value) {}
	// To the value at once (drags, the start, reduced motion)
	void jump(float value);
	// Starts easing from where it is now towards target (nothing changes when it is heading there)
	void retarget(float target);
	// Advances by dt seconds; true while still moving
	bool step(float dt);
	float value() const { return value_; }
	float target() const { return to_; }
	bool moving() const { return value_ != to_; }

private:
	float from_, to_, value_;
	float t_ = 1.f;
};

// The kept part: open widths, which panels are open, and whether motion is reduced
struct State {
	float leftWidth = LEFT.initial;
	float rightWidth = RIGHT.initial;
	bool leftOpen = true;
	bool rightOpen = true;
	bool reducedMotion = false; // app.reduced_motion: panels open and close at once

	float& width(Side side) { return side == Side::Left ? leftWidth : rightWidth; }
	float width(Side side) const { return side == Side::Left ? leftWidth : rightWidth; }
	bool& open(Side side) { return side == Side::Left ? leftOpen : rightOpen; }
	bool open(Side side) const { return side == Side::Left ? leftOpen : rightOpen; }
	// The width the panel takes when at rest: its open width, or the strip
	float shown(Side side) const { return open(side) ? width(side) : COLLAPSED; }
	bool operator==(const State&) const = default;
};

// Focus mode: the drawing, its caption and the playback bar fill the window. Both panels are gone (not
// even their strips), but the state above stays as it is, so leaving shows them as they were; focus mode
// itself is not kept between runs.
float shown(const State& state, Side side, bool focus);
// The [ and ] keys: hide or show the panel. In focus mode they leave it with that panel open (the other
// as it was), since asking for a panel is asking for the panels back.
void panelKey(State& state, bool& focus, Side side);
// Whether Escape leaves focus mode: open dialogs and menus and a half-made edit have their turn first
inline bool escapeLeaves(bool focus, bool popupOpen, bool editing) {
	return focus && !popupOpen && !editing;
}

// Settings layout.left_width, layout.right_width, layout.left_open, layout.right_open and
// app.reduced_motion (missing or bad values: the defaults; app.left_panel / app.right_panel of older
// versions are read when layout.*_open is missing)
State load(const Settings& settings);
void save(const State& state, Settings& settings);
// --option layout.left_open=off, layout.right_width=500, reduced_motion=on (the settings keys work as
// names too). setOption returns false for a bad value.
bool isOption(std::string_view name);
bool setOption(State& state, std::string_view name, std::string_view value);

} // namespace panel_layout
