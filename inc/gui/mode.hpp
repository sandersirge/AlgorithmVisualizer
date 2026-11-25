#pragma once

#include <SFML/Graphics/Rect.hpp>
#include <SFML/Graphics/RenderTarget.hpp>
#include <SFML/Window/Event.hpp>

#include <cstddef>

// One tab of the app (sorting, grid pathfinding, graph algorithms). The app owns the window and the
// panel layout; a mode fills the panels with ImGui widgets and draws its drawing area with SFML.
class Mode {
public:
	virtual ~Mode() = default;

	virtual const char* name() const = 0;
	// ImGui contents of the left panel (below the tabs), the right panel and the playback bar
	virtual void controls() = 0;
	virtual void info() = 0;
	virtual void playback() = 0;

	virtual void update(double seconds) = 0;
	// area = the drawing area in window pixels
	virtual void draw(sf::RenderTarget& target, sf::FloatRect area) = 0;

	// Keys and mouse input that ImGui did not take. Returns true when used.
	virtual bool keyPressed(const sf::Event::KeyPressed& key) = 0;
	// Jumps the playback to a step (used by --screenshot)
	virtual void seek(std::size_t /*step*/) {}
	virtual void mouseEvent(const sf::Event& /*event*/, sf::Vector2f /*mouse*/, sf::FloatRect /*area*/) {}
};
