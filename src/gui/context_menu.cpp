#include "gui/context_menu.hpp"

#include <algorithm>
#include <cmath>
#include <format>
#include <utility>
#include <vector>

namespace context_menu {

namespace {

constexpr Item NODE[] = {
    {"start", "Set as start", "", "", Kind::Action, 0},
    {"goal", "Set as goal", "", "", Kind::Action, 0},
    {"edge", "Add edge from here", "", "", Kind::Action, 1},
    {"delete_node", "Delete node", "", "Delete", Kind::Action, 2},
};

constexpr Item EDGE[] = {
    {"weight", "Weight", "", "", Kind::Number, 0},
    {"reverse", "Reverse direction", "", "", Kind::Action, 1},
    {"delete_edge", "Delete edge", "", "Delete", Kind::Action, 2},
};

constexpr Item EMPTY[] = {
    {"add_node", "Add node here", "", "", Kind::Action, 0},
    {"undo", "Undo", "", "Ctrl+Z", Kind::Action, 1},
    {"redo", "Redo", "", "Ctrl+Y", Kind::Action, 1},
    {"layout", "Arrange nodes", "", "L", Kind::Action, 2},
    {"fit", "Fit view", "", "F", Kind::Action, 2},
};

constexpr Item CELL[] = {
    {"cell_start", "Set start here", "", "", Kind::Action, 0},
    {"cell_goal", "Set goal here", "", "", Kind::Action, 0},
    {"wall", "Make wall", "Remove wall", "", Kind::Action, 1},
    {"cell_weight", "Set weight", "", "", Kind::Weights, 1},
    {"clear_walls", "Clear walls", "", "", Kind::Action, 2},
    {"clear_weights", "Clear weights", "", "", Kind::Action, 2},
    {"undo", "Undo", "", "Ctrl+Z", Kind::Action, 3},
    {"redo", "Redo", "", "Ctrl+Y", Kind::Action, 3},
};

std::string_view kindName(Kind kind) {
	return kind == Kind::Action ? "action" : kind == Kind::Number ? "number" : "weights";
}

} // namespace

std::span<const Item> items(Target target) {
	switch (target) {
	case Target::Node:
		return NODE;
	case Target::Edge:
		return EDGE;
	case Target::Empty:
		return EMPTY;
	case Target::Cell:
		return CELL;
	case Target::None:
		break;
	}
	return {};
}

std::string_view heading(Target target) {
	switch (target) {
	case Target::Node:
		return "Node";
	case Target::Edge:
		return "Edge";
	case Target::Cell:
		return "Cell";
	case Target::Empty:
	case Target::None:
		break;
	}
	return {};
}

bool enabled(std::string_view id, const State& s) {
	if (id == "start") {
		return !s.isStart;
	}
	if (id == "goal") {
		return !s.isGoal;
	}
	if (id == "cell_start" || id == "cell_goal") {
		return !s.isStart && !s.isGoal; // the two never share a cell
	}
	if (id == "edge") {
		return s.nodes > 1;
	}
	if (id == "reverse") {
		return s.directed;
	}
	if (id == "add_node") {
		return s.inside && !s.full;
	}
	if (id == "undo") {
		return s.canUndo;
	}
	if (id == "redo") {
		return s.canRedo;
	}
	if (id == "layout" || id == "fit") {
		return s.nodes > 0;
	}
	if (id == "wall") {
		// The start, the goal and the agent's cell stay open
		return s.wall || (!s.isStart && !s.isGoal && !s.agent);
	}
	if (id == "clear_walls") {
		return s.anyWalls;
	}
	if (id == "clear_weights") {
		return s.anyWeights;
	}
	return true;
}

std::string_view label(const Item& item, const State& state) {
	return item.id == "wall" && state.wall ? item.onLabel : item.label;
}

const Item* byKey(Target target, std::string_view key) {
	for (const Item& item : items(target)) {
		if (!key.empty() && item.key == key) {
			return &item;
		}
	}
	return nullptr;
}

void Press::down(float x, float y) {
	active_ = true;
	x_ = x;
	y_ = y;
}

bool Press::far(float x, float y, float slop) const {
	return std::hypot(x - x_, y - y_) >= slop;
}

bool Press::up() {
	return std::exchange(active_, false);
}

std::string listing() {
	// Each rule in an empty and in a full state, and with every part of them changed alone
	State full{true, true, true, true, true, true, true, 2, true, true, 5, true, true};
	std::vector<State> states;
	states.reserve(28);
	for (const State& base : {State{}, full}) {
		states.push_back(base);
		for (bool State::* flag : {&State::isStart, &State::isGoal, &State::canUndo, &State::canRedo,
		                           &State::directed, &State::inside, &State::full, &State::wall,
		                           &State::agent, &State::anyWalls, &State::anyWeights}) {
			states.push_back(base);
			states.back().*flag = !(base.*flag);
		}
		for (int nodes : {0, 1}) {
			states.push_back(base);
			states.back().nodes = nodes;
		}
	}
	std::string text;
	for (auto [name, target] : {std::pair{"node", Target::Node}, std::pair{"edge", Target::Edge},
	                            std::pair{"empty", Target::Empty}, std::pair{"cell", Target::Cell}}) {
		text += std::format("{}|{}\n", name, heading(target));
		for (const Item& item : items(target)) {
			text += std::format("{}|{}|{}|{}|{}|{}|", item.id, item.label, item.onLabel, item.key,
			                    kindName(item.kind), item.group);
			for (const State& state : states) {
				text += enabled(item.id, state) ? '1' : '0';
			}
			text += '\n';
		}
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

} // namespace context_menu
