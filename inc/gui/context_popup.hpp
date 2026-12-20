#pragma once

#include "gui/context_menu.hpp"

#include <SFML/System/Vector2.hpp>
#include <SFML/Window/Event.hpp>

#include <optional>
#include <string>
#include <string_view>

// Draws a context menu (gui/context_menu.hpp) as an ImGui popup. The graph and the grid tab have one
// each; the tab knows which node, edge or cell it belongs to and carries out what is picked.
class ContextPopup {
public:
	struct Pick {
		std::string_view id;
		int value = 0; // the weight
	};

	// Opens on the next draw() with its corner at a point of the window
	void open(context_menu::Target target, sf::Vector2f at, bool byKey = false);
	// Once per frame while the tab is shown. name: the node, edge or cell after the heading; weight: what
	// the Number field shows
	std::optional<Pick> draw(const context_menu::State& state, const std::string& name, long long weight = 0);
	void close() { closing_ = true; }
	// The tab shows something else and does not draw it
	void hide();
	// The menu asked for or shown; None once it is closed
	context_menu::Target target() const { return target_; }
	// Keys do nothing else while it is shown: returns true then
	bool keyPressed(const sf::Event::KeyPressed& key);
	// Where the right button went down beside the open menu, which closed it (the tab did not get that
	// press); once
	std::optional<sf::Vector2f> takePressBeside();

private:
	context_menu::Target target_ = context_menu::Target::None;
	sf::Vector2f at_;
	sf::Vector2f size_; // as on the last frame, to keep it inside the window
	bool opening_ = false;
	bool closing_ = false;
	bool shown_ = false;
	bool byKey_ = false;
	std::optional<sf::Vector2f> beside_;
};

namespace context_menu {
// Shift+F10 or the Menu key
bool opensMenu(const sf::Event::KeyPressed& key);
} // namespace context_menu
