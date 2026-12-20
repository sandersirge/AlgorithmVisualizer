#pragma once

#include <cstdint>
#include <span>
#include <string>
#include <string_view>
#include <vector>

// The toolbar above the drawing area and the shortcut list: the tools and actions of the graph and grid
// tabs, what a click does with the active graph tool, how an edge is made by two taps, which buttons a
// narrow pane moves into the "More" menu, and every shortcut. No ImGui here, so gui_logic_test checks it
// (app_toolbar.cpp draws it); the web app has the same tables and functions in
// web/src/app/shared/toolbar.ts (toolbar.spec.ts mirrors the tests and compares the tables' hash).
namespace toolbar {

enum class Kind {
	Tool,   // one of them is active
	Action, // does something at once
	Value,  // shows a number (the zoom, the weight to paint)
};

struct Item {
	std::string_view id;
	std::string_view label; // on the button when there is room, and in the More menu
	std::string_view key;   // its shortcut, as shown; empty = none
	std::string_view tip;
	std::string_view icon; // lines in a box from -8 to 8: "M x y", "L x y", "O cx cy r" (a circle)
	Kind kind;
	int group; // a thin line separates groups
	int keep;  // 0: always on the bar; else the lowest go into the More menu first, equal ones together
	bool wide; // shows its label when there is room
};
std::span<const Item> graphItems();
std::span<const Item> gridItems();
// The item whose shortcut is this single letter (upper case), nullptr for none
const Item* byKey(std::span<const Item> items, char letter);

inline constexpr std::string_view MORE_ICON = "O-5 0 0.5 O0 0 0.5 O5 0 0.5";

// Which items a bar `available` wide shows. labelled / compact: each item's width with its label and
// without (0 = the item is not there now). gap: between neighbours; divider: added where the group
// changes; more: the More button's width.
struct Fit {
	bool labels = false;
	std::vector<bool> shown;
	bool overflow = false; // some items are in the More menu
};
Fit fit(std::span<const Item> items, const std::vector<float>& labelled, const std::vector<float>& compact,
        float available, float gap, float divider, float more);

// The graph tab's tools ---------------------------------------------------------------------------

enum class GraphTool { Select, Node, Edge, Delete, Start, Goal };
std::string_view graphToolId(GraphTool tool);
bool graphToolFromId(std::string_view id, GraphTool& out);
// What the tool does, for the caption before the first step. pending: one end of an edge is chosen
std::string_view graphHint(GraphTool tool, bool pending = false);

enum class Press { None, DragNode, EditEdge, AddNode, DraftEdge, DeleteNode, DeleteEdge, SetStart, SetGoal };
// What pressing the left button (or a tap) does: over a node, else over an edge, else on empty space.
// inside: the point is where nodes may be
Press pressAction(GraphTool tool, bool onNode, bool onEdge, bool inside);

// An edge made with the Add edge tool: drag from node to node, or tap one node and then the other
class EdgeDraft {
public:
	// The pointer went down on a node (-1 = none)
	void press(int node);
	// It came up on a node (-1 = none). Returns the node to connect from() to, or -1; then the draft is
	// over or waits for the second tap.
	int release(int node);
	void cancel() { *this = {}; }
	int from() const { return from_; }
	bool active() const { return from_ >= 0; }
	// The first node was tapped: waits for the second
	bool waiting() const { return from_ >= 0 && !pressed_; }

private:
	int from_ = -1;
	bool pressed_ = false;
	bool tapped_ = false; // from_ was chosen by an earlier tap
};

// The grid tab's hints ----------------------------------------------------------------------------

std::string_view gridHint(std::string_view tool);

// Shortcuts ---------------------------------------------------------------------------------------

enum class App { Both, Desktop, Web };
struct Shortcut {
	std::string_view tab; // "sort", "grid", "graph", "structures"; empty = every tab
	std::string_view group;
	std::string_view keys; // several separated by spaces
	std::string_view what;
	App app = App::Both; // the app that has it
};
// Every shortcut of a tab in the order of the list, grouped: its tools, its edits, the mouse, playback,
// general
std::vector<Shortcut> shortcuts(std::string_view tab, App app = App::Desktop);
// The single keys of a shortcut: "← →" gives two, "1–4" four
std::vector<std::string> singleKeys(std::string_view keys);

// Both tables as text, and a hash of it (FNV-1a): the two apps' tests expect the same number
std::string listing();
std::uint32_t listingHash();

} // namespace toolbar
