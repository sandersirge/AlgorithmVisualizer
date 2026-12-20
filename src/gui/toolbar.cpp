#include "gui/toolbar.hpp"

#include <algorithm>
#include <cstddef>
#include <format>
#include <iterator>
#include <limits>
#include <utility>

namespace toolbar {

namespace {

constexpr Item GRAPH[] = {
    {"select", "Select", "V", "Select and move: click a node or edge to change it, drag a node to move it",
     "M-4 -6 L-4 5 L-1.2 2.4 L0.8 6.4 L2.8 5.4 L0.9 1.6 L4.6 1.4 L-4 -6", Kind::Tool, 0, 0, true},
    {"node", "Node", "A", "Add node: click the drawing", "O-1.5 1.5 4.5 M4.5 -7 L4.5 -2 M2 -4.5 L7 -4.5",
     Kind::Tool, 0, 0, true},
    {"edge", "Edge", "E", "Add edge: drag from node to node, or click one and then the other",
     "O-4.5 4.5 2.2 O4.5 -4.5 2.2 M-2.9 2.9 L2.9 -2.9", Kind::Tool, 0, 0, true},
    {"delete", "Delete", "X", "Delete: click a node or edge",
     "M-5.5 -4 L5.5 -4 M-2 -4 L-2 -6 L2 -6 L2 -4 M-4.3 -4 L-3.6 6 L3.6 6 L4.3 -4 M-1.2 -1.2 L-1.2 3.2 M1.2 "
     "-1.2 L1.2 3.2",
     Kind::Tool, 0, 0, true},
    {"start", "Start", "S", "Set the start: click a node", "O0 0 6 M-1.6 -2.8 L2.8 0 L-1.6 2.8 L-1.6 -2.8",
     Kind::Tool, 0, 0, true},
    {"goal", "Goal", "G", "Set the goal: click a node", "M-4 6.5 L-4 -6 L5.5 -2.8 L-4 0.4", Kind::Tool, 0, 0,
     true},
    {"undo", "Undo", "Ctrl+Z", "Undo the last edit",
     "M-2.5 -6 L-6 -2.5 L-2.5 1 M-6 -2.5 L2 -2.5 L4.4 -1.7 L5.7 0.3 L5.7 2.2 L4.4 4.2 L2 5 L-2 5",
     Kind::Action, 1, 4, false},
    {"redo", "Redo", "Ctrl+Y", "Redo the edit",
     "M2.5 -6 L6 -2.5 L2.5 1 M6 -2.5 L-2 -2.5 L-4.4 -1.7 L-5.7 0.3 L-5.7 2.2 L-4.4 4.2 L-2 5 L2 5",
     Kind::Action, 1, 4, false},
    {"layout", "Layout", "L", "Arrange the nodes: edges pull, nodes push apart",
     "O0 -4.5 1.9 O-4.7 4 1.9 O4.7 4 1.9 M-1 -2.8 L-3.7 2.3 M1 -2.8 L3.7 2.3 M-2.8 4 L2.8 4", Kind::Action, 2,
     2, false},
    {"fit", "Fit view", "F", "Zoom and move the view so the graph fills it",
     "M-6 -2.5 L-6 -6 L-2.5 -6 M2.5 -6 L6 -6 L6 -2.5 M6 2.5 L6 6 L2.5 6 M-2.5 6 L-6 6 L-6 2.5 O0 0 1.5",
     Kind::Action, 2, 3, false},
    {"zoom_out", "Zoom out", "", "Zoom out (also the mouse wheel)",
     "O-1 -1 4.8 M2.6 2.6 L6.4 6.4 M-3.2 -1 L1.2 -1", Kind::Action, 3, 1, false},
    {"zoom", "Reset zoom", "", "Back to 100%", "", Kind::Value, 3, 1, false},
    {"zoom_in", "Zoom in", "", "Zoom in (also the mouse wheel)",
     "O-1 -1 4.8 M2.6 2.6 L6.4 6.4 M-3.2 -1 L1.2 -1 M-1 -3.2 L-1 1.2", Kind::Action, 3, 1, false},
    {"help", "Shortcuts", "?", "Keyboard shortcuts",
     "M-2.7 -3.6 L-1.8 -5.2 L0 -6 L1.8 -5.2 L2.7 -3.6 L2 -1.8 L0.3 -0.3 L0 1.6 O0 5 0.4", Kind::Action, 4, 0,
     false},
};

constexpr Item GRID[] = {
    {"wall", "Wall", "W", "Paint walls",
     "M-6 -5 L6 -5 L6 5 L-6 5 L-6 -5 M-6 0 L6 0 M0 -5 L0 0 M-3 0 L-3 5 M3 0 L3 5", Kind::Tool, 0, 0, true},
    {"erase", "Erase", "E", "Erase walls and weights",
     "M-6 2 L1 -5 L6 0 L0 6 L-2 6 L-6 2 M-2.5 -1.5 L2.5 3.5 M0 6 L6 6", Kind::Tool, 0, 0, true},
    {"weight", "Weight", "H", "Paint cells that cost more to enter",
     "O0 -4 2 M-3 -2 L3 -2 L5.5 6 L-5.5 6 L-3 -2", Kind::Tool, 0, 0, true},
    {"brush", "Weight value", "", "The weight to paint (1 to 9)", "", Kind::Value, 0, 0, false},
    {"start", "Start", "S", "Move the start: click a cell", "O0 0 6 M-1.6 -2.8 L2.8 0 L-1.6 2.8 L-1.6 -2.8",
     Kind::Tool, 0, 0, true},
    {"goal", "Goal", "G", "Move the goal: click a cell", "M-4 6.5 L-4 -6 L5.5 -2.8 L-4 0.4", Kind::Tool, 0, 0,
     true},
    {"undo", "Undo", "Ctrl+Z", "Undo the last edit",
     "M-2.5 -6 L-6 -2.5 L-2.5 1 M-6 -2.5 L2 -2.5 L4.4 -1.7 L5.7 0.3 L5.7 2.2 L4.4 4.2 L2 5 L-2 5",
     Kind::Action, 1, 2, false},
    {"redo", "Redo", "Ctrl+Y", "Redo the edit",
     "M2.5 -6 L6 -2.5 L2.5 1 M6 -2.5 L-2 -2.5 L-4.4 -1.7 L-5.7 0.3 L-5.7 2.2 L-4.4 4.2 L-2 5 L2 5",
     Kind::Action, 1, 2, false},
    {"clear_walls", "Clear walls", "", "Remove every wall",
     "M-6 -4 L6 -4 L6 4 L-6 4 L-6 -4 M-6 0 L6 0 M7 -7 L-7 7", Kind::Action, 2, 1, true},
    {"clear_weights", "Clear weights", "", "Set every weight back to 1",
     "O0 -4 2 M-3 -2 L3 -2 L5.5 6 L-5.5 6 L-3 -2 M7 -7 L-7 7", Kind::Action, 2, 1, true},
    {"help", "Shortcuts", "?", "Keyboard shortcuts",
     "M-2.7 -3.6 L-1.8 -5.2 L0 -6 L1.8 -5.2 L2.7 -3.6 L2 -1.8 L0.3 -0.3 L0 1.6 O0 5 0.4", Kind::Action, 3, 0,
     false},
};

constexpr Shortcut SHORTCUTS[] = {
    {"graph", "Edit", "Delete", "delete the node or edge that is selected or under the mouse", App::Both},
    {"graph", "Edit", "Esc", "cancel the edge, back to the Select tool", App::Both},
    {"graph", "Edit", "Shift+F10 Menu", "the menu of what is under the mouse", App::Both},
    {"grid", "Edit", "1–9", "paint this weight", App::Both},
    {"grid", "Edit", "D", "diagonal moves on / off", App::Both},
    {"grid", "Edit", "Esc", "back to the Wall tool", App::Both},
    {"grid", "Edit", "Shift+F10 Menu", "the menu of the cell under the mouse", App::Both},
    {"graph", "Mouse", "Click", "add a node; on a node or edge: change it", App::Both},
    {"graph", "Mouse", "Drag", "move a node", App::Both},
    {"graph", "Mouse", "Right-drag", "add an edge, with any tool", App::Both},
    {"graph", "Mouse", "Right-click", "the menu of a node, an edge or empty space", App::Both},
    {"graph", "Mouse", "Long-press", "the same menu on a touch screen", App::Web},
    {"graph", "Mouse", "Middle-drag", "move the view", App::Both},
    {"graph", "Mouse", "Wheel", "zoom at the mouse", App::Both},
    {"graph", "Mouse", "Pinch", "zoom and move the view with two fingers", App::Web},
    {"grid", "Mouse", "Drag", "use the tool; on the start or goal: move it", App::Both},
    {"grid", "Mouse", "Right-drag", "erase, with any tool", App::Both},
    {"grid", "Mouse", "Right-click", "the menu of a cell: start, goal, wall, weight", App::Both},
    {"grid", "Mouse", "Long-press", "the same menu on a touch screen", App::Web},
    {"", "Playback", "Space", "play / pause", App::Both},
    {"", "Playback", "← →", "step back / forward", App::Both},
    {"", "Playback", "Shift+← Shift+→",
     "a whole step (pass, merge, ...) back / forward; in a race 10 operations", App::Both},
    {"", "Playback", "Home End", "restart / jump to the end", App::Both},
    {"", "Playback", "+ -", "faster / slower", App::Both},
    {"", "Quiz", "1–4", "answer the question while the quiz waits", App::Both},
    {"sort", "General", "R", "new random input; in the benchmark: measure again", App::Both},
    {"grid", "General", "R", "new maze", App::Both},
    {"graph", "General", "R", "new graph", App::Both},
    {"structures", "General", "R", "new random operations", App::Both},
    {"", "General", "[ ]", "hide / show the left and right panel (also with Ctrl)", App::Both},
    {"", "General", "Ctrl+K", "search algorithms and actions", App::Both},
    {"", "General", "Z", "focus mode: the drawing fills the window; Z or Esc leaves it", App::Both},
    {"", "General", "?", "this list", App::Both},
    {"", "General", "Tab", "move through the buttons and fields", App::Both},
    {"", "General", "F1", "about, view settings", App::Desktop},
    {"", "General", "Ctrl++ Ctrl+- Ctrl+0", "larger / smaller / automatic interface size", App::Desktop},
    {"", "General", "Ctrl+Q", "exit", App::Desktop},
};

constexpr std::string_view GRAPH_TOOLS[] = {"select", "node", "edge", "delete", "start", "goal"};

std::string_view kindName(Kind kind) {
	return kind == Kind::Tool ? "tool" : kind == Kind::Action ? "action" : "value";
}

std::string_view appName(App app) {
	return app == App::Both ? "both" : app == App::Desktop ? "desktop" : "web";
}

} // namespace

std::span<const Item> graphItems() {
	return GRAPH;
}

std::span<const Item> gridItems() {
	return GRID;
}

const Item* byKey(std::span<const Item> items, char letter) {
	for (const Item& item : items) {
		if (item.key.size() == 1 && item.key[0] == letter) {
			return &item;
		}
	}
	return nullptr;
}

Fit fit(std::span<const Item> items, const std::vector<float>& labelled, const std::vector<float>& compact,
        float available, float gap, float divider, float more) {
	Fit result;
	result.shown.assign(items.size(), true);
	auto width = [&](const std::vector<float>& widths) {
		float total = 0.f;
		int last = -1;
		for (std::size_t i = 0; i < items.size(); i++) {
			if (!result.shown[i] || widths[i] <= 0.f) {
				continue;
			}
			total += widths[i] + (last >= 0 ? gap : 0.f);
			total += last >= 0 && last != items[i].group ? divider : 0.f;
			last = items[i].group;
		}
		return total + (result.overflow ? gap + more : 0.f);
	};
	if (width(labelled) <= available) {
		result.labels = true;
		return result;
	}
	constexpr int NONE = std::numeric_limits<int>::max();
	while (width(compact) > available) {
		// The lowest priority still on the bar goes into the menu, all its items together
		int lowest = NONE;
		for (std::size_t i = 0; i < items.size(); i++) {
			if (result.shown[i] && items[i].keep > 0) {
				lowest = std::min(lowest, items[i].keep);
			}
		}
		if (lowest == NONE) {
			break; // only the tools are left
		}
		for (std::size_t i = 0; i < items.size(); i++) {
			if (items[i].keep == lowest) {
				result.shown[i] = false;
			}
		}
		result.overflow = true;
	}
	return result;
}

std::string_view graphToolId(GraphTool tool) {
	return GRAPH_TOOLS[static_cast<std::size_t>(tool)];
}

bool graphToolFromId(std::string_view id, GraphTool& out) {
	const auto* found = std::ranges::find(GRAPH_TOOLS, id);
	if (found == std::end(GRAPH_TOOLS)) {
		return false;
	}
	out = static_cast<GraphTool>(found - std::begin(GRAPH_TOOLS));
	return true;
}

std::string_view graphHint(GraphTool tool, bool pending) {
	if (pending) {
		return "click the node the edge goes to (Esc: cancel)";
	}
	switch (tool) {
	case GraphTool::Select:
		return "click: add node, drag: move, right-drag: add edge";
	case GraphTool::Node:
		return "click to add a node";
	case GraphTool::Edge:
		return "drag from node to node, or click one and then the other";
	case GraphTool::Delete:
		return "click a node or edge to delete it";
	case GraphTool::Start:
		return "click the node to start from";
	case GraphTool::Goal:
		return "click the node to reach";
	}
	return {};
}

Press pressAction(GraphTool tool, bool onNode, bool onEdge, bool inside) {
	switch (tool) {
	case GraphTool::Select:
		return onNode ? Press::DragNode : onEdge ? Press::EditEdge : inside ? Press::AddNode : Press::None;
	case GraphTool::Node:
		// Also close to an edge, where the Select tool would pick the edge
		return onNode ? Press::DragNode : inside ? Press::AddNode : Press::None;
	case GraphTool::Edge:
		return Press::DraftEdge; // also beside a node: that cancels a waiting one
	case GraphTool::Delete:
		return onNode ? Press::DeleteNode : onEdge ? Press::DeleteEdge : Press::None;
	case GraphTool::Start:
		return onNode ? Press::SetStart : Press::None;
	case GraphTool::Goal:
		return onNode ? Press::SetGoal : Press::None;
	}
	return Press::None;
}

void EdgeDraft::press(int node) {
	tapped_ = from_ >= 0;
	if (from_ < 0) {
		from_ = node;
	}
	pressed_ = from_ >= 0;
}

int EdgeDraft::release(int node) {
	if (!pressed_) {
		return -1;
	}
	pressed_ = false;
	if (node == from_ && !tapped_) {
		return -1; // a tap: wait for the second one
	}
	int to = node == from_ ? -1 : node; // the same node twice, or beside the nodes: cancelled
	if (to < 0) {
		cancel();
	}
	return to;
}

std::string_view gridHint(std::string_view tool) {
	if (tool == "erase") {
		return "drag to erase walls and weights";
	}
	if (tool == "weight") {
		return "drag to paint cells that cost more to enter";
	}
	if (tool == "start") {
		return "click the cell to start from";
	}
	if (tool == "goal") {
		return "click the cell to reach";
	}
	return "drag to paint walls or to move the start and goal";
}

std::vector<Shortcut> shortcuts(std::string_view tab, App app) {
	std::vector<Shortcut> all;
	auto items = tab == "graph" ? graphItems() : tab == "grid" ? gridItems() : std::span<const Item>{};
	all.reserve(items.size() + std::size(SHORTCUTS));
	for (const Item& item : items) {
		// Undo, redo, layout and fit are edits; "?" is in the general group
		if (!item.key.empty() && item.id != "help") {
			all.push_back({tab, item.kind == Kind::Tool ? "Tools" : "Edit", item.key, item.tip, App::Both});
		}
	}
	for (const Shortcut& s : SHORTCUTS) {
		if ((s.tab.empty() || s.tab == tab) && (s.app == App::Both || s.app == app)) {
			all.push_back(s);
		}
	}
	return all;
}

std::vector<std::string> singleKeys(std::string_view keys) {
	constexpr std::string_view DASH = "–";
	std::vector<std::string> all;
	while (!keys.empty()) {
		std::string_view key = keys.substr(0, keys.find(' '));
		keys.remove_prefix(std::min(keys.size(), key.size() + 1));
		if (key.size() == DASH.size() + 2 && key.substr(1, DASH.size()) == DASH) {
			for (char c = key.front(); c <= key.back(); c++) {
				all.emplace_back(1, c);
			}
		} else if (!key.empty()) {
			all.emplace_back(key);
		}
	}
	return all;
}

std::string listing() {
	std::string text;
	for (auto [tab, items] : {std::pair{"graph", graphItems()}, std::pair{"grid", gridItems()}}) {
		for (const Item& i : items) {
			text += std::format("{}|{}|{}|{}|{}|{}|{}|{}|{}|{}\n", tab, i.id, i.label, i.key, i.tip, i.icon,
			                    kindName(i.kind), i.group, i.keep, i.wide ? 1 : 0);
		}
	}
	for (const Shortcut& s : SHORTCUTS) {
		text += std::format("{}|{}|{}|{}|{}\n", s.tab, s.group, s.keys, s.what, appName(s.app));
	}
	return text;
}

std::uint32_t listingHash() {
	std::uint32_t hash = 0x811C9DC5U;
	for (char c : listing()) {
		hash = (hash ^ static_cast<unsigned char>(c)) * 0x01000193U;
	}
	return hash;
}

} // namespace toolbar
