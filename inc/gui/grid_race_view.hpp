#pragma once

#include "core/grid.hpp"
#include "core/race.hpp"
#include "core/settings.hpp"
#include "gui/caption.hpp"
#include "gui/race_playback.hpp"

#include <SFML/Graphics/Rect.hpp>
#include <SFML/Graphics/RenderTarget.hpp>
#include <SFML/Window/Event.hpp>

#include <string>
#include <vector>

// The grid tab's race: 2 to 4 path searches on the same grid, side by side, on one clock that counts
// cell operations (reaching, visiting or scanning a cell; see PathRace). The search that touches the
// fewest cells finishes first, and the standings show whether its path is also the cheapest.
class GridRaceView {
public:
	GridRaceView();

	// Left panel: which searches race. Returns true when the choice changed (start a new race).
	bool controls();
	void bar() { race_playback::bar(race_, clock_); }
	// Info panel: how the race is timed and the standings
	void info();
	void update(double seconds) { race_playback::update(race_, clock_, seconds); }
	void draw(sf::RenderTarget& target, sf::FloatRect area);
	bool keyPressed(const sf::Event::KeyPressed& key) { return race_playback::key(race_, clock_, key); }

	// A new race of the chosen searches on a copy of this grid, at operation 0
	void start(const Grid& grid);
	void seek(long long tick);

	void saveSettings(Settings& settings) const;
	void loadSettings(const Settings& settings);

	// For the status bar
	status_bar::Info status() const { return race_playback::status(race_, clock_); }
	static constexpr int MAX_RACERS = 4;

private:
	std::vector<const PathAlgorithm*> racers() const;
	Caption caption() const;
	// The found path as "steps, cost" ("no path", "searching")
	std::string pathText(std::size_t lane) const;

	std::vector<bool> chosen_; // by index in pathAlgorithms()
	PathRace race_;
	race_playback::Clock clock_;
};
