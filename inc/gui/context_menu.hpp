#pragma once

#include <cstdint>
#include <span>
#include <string>
#include <string_view>

// The right-click menus of the graph and grid tabs: what each lists, in which order, when an item is
// enabled, and when a press is a click that opens one. No ImGui here, so gui_logic_test checks it
// (context_popup.cpp draws it); the web app has the same table and rules in
// web/src/app/shared/context-menu.ts (context-menu.spec.ts mirrors the tests and compares the hash).
namespace context_menu {

// What the menu belongs to: a node, an edge or empty space of the graph, or a cell of the grid
enum class Target { None, Node, Edge, Empty, Cell };

enum class Kind {
	Action,
	Number,  // a field: the edge's weight
	Weights, // a row of the weights 1 to 9
};

struct Item {
	std::string_view id;
	std::string_view label;
	std::string_view onLabel; // the label while it is on (the cell is a wall); empty = the same
	std::string_view key;     // the shortcut that does the same, as shown; empty = none
	Kind kind;
	int group; // a thin line separates groups
};
std::span<const Item> items(Target target);
// "Node", "Edge" or "Cell" before the name in the menu's first line; empty = no such line
std::string_view heading(Target target);

// What the rules look at; each menu uses its own part
struct State {
	bool isStart = false;
	bool isGoal = false;
	bool canUndo = false;
	bool canRedo = false;
	// The graph
	bool directed = false;
	bool inside = false; // the point is where nodes may be
	bool full = false;   // no more nodes fit
	int nodes = 0;
	// The grid
	bool wall = false;
	bool agent = false; // D* Lite's agent stands on the cell
	int weight = 0;     // the cell's, 0 for a wall
	bool anyWalls = false;
	bool anyWeights = false;
};
bool enabled(std::string_view id, const State& state);
std::string_view label(const Item& item, const State& state);
// The item with this shortcut ("Delete", "Ctrl+Z", "L"), nullptr for none
const Item* byKey(Target target, std::string_view key);

// How far the mouse may move (unscaled pixels) between press and release of a click
inline constexpr float SLOP = 4.f;

// A press of the right button: a click when it comes up without having moved
class Press {
public:
	void down(float x, float y);
	// Whether the pointer at this point has left the place of the press
	bool far(float x, float y, float slop = SLOP) const;
	// The button came up: true when it was a click. Either way the press is over.
	bool up();
	void cancel() { active_ = false; }
	bool active() const { return active_; }

private:
	bool active_ = false;
	float x_ = 0.f;
	float y_ = 0.f;
};

// The table with every rule as text, and a hash of it (FNV-1a): the two apps' tests expect the same
std::string listing();
std::uint32_t listingHash();

} // namespace context_menu
