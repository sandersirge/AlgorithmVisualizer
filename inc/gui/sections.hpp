#pragma once

#include "core/settings.hpp"
#include "gui/panel_layout.hpp"

#include <functional>
#include <map>
#include <string>
#include <string_view>
#include <vector>

// The side panels' sections (cards that fold): which are open, kept in settings as
// section.<tab>.<id> = open | closed, and how a card folds. No ImGui here, so gui_logic_test checks it;
// the web app has the same keys and numbers in web/src/app/shared/sections.ts.
namespace sections {

// Sections start open, except the Complexity cards
inline constexpr bool DEFAULT_OPEN = true;
// Whether a section (by its settings key) is open before it was ever folded or unfolded
bool defaultOpen(std::string_view key);

// A section's id from its title: lower case, runs of other characters as one '_' ("Current step" ->
// "current_step", "Measured: x" -> "measured_x")
std::string slug(std::string_view title);
// Its settings key: "section.sort.current_step"
std::string key(std::string_view tab, std::string_view id);

// The open state of every section by key. Keys not set yet come from the loaded settings, else
// defaultOpen().
class Store {
public:
	bool open(std::string_view key) const;
	void set(std::string_view key, bool open);
	void toggle(std::string_view key) { set(key, !open(key)); }
	// Collapse all / Expand all of a panel
	void setAll(const std::vector<std::string>& keys, bool open);
	bool anyOpen(const std::vector<std::string>& keys) const;
	// Missing or bad values ("closed" and "open" are read, also on/off and true/false): the default
	void load(const Settings& settings);
	// Writes the sections set since loading (the app saves into the loaded file, which keeps the rest)
	void save(Settings& settings) const;

private:
	Settings loaded_;
	std::map<std::string, bool, std::less<>> states_;
};

// --option section.sort.keys=closed (or open): the settings keys as options. setOption returns false for
// a bad name or value.
bool isOption(std::string_view name);
bool setOption(Store& store, std::string_view name, std::string_view value);

// How far a card is unfolded (0 closed .. 1 open): it eases over panel_layout::DURATION (the motion-base
// token, 180 ms) with the panels' ease-out curve, reaches its target exactly and never passes it.
class Fold {
public:
	explicit Fold(bool open = DEFAULT_OPEN) : tween_(open ? 1.f : 0.f) {}
	// Advances dt seconds towards open or closed (at once with reduced motion); returns the progress
	float step(bool open, float dt, bool reduced);
	float progress() const { return tween_.value(); }
	bool moving() const { return tween_.moving(); }

private:
	panel_layout::Tween tween_;
};

} // namespace sections
