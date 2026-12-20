#pragma once

#include "core/race.hpp"
#include "core/settings.hpp"
#include "gui/caption.hpp"
#include "gui/race_playback.hpp"

#include <SFML/Graphics/Rect.hpp>
#include <SFML/Graphics/RenderTarget.hpp>
#include <SFML/Window/Event.hpp>

#include <vector>

// The sorting tab's race: 2 to 4 sorting algorithms on the same input, in lanes above each other,
// on one clock that counts operations (see SortRace). Whoever does the least work finishes first.
class RaceView {
public:
	RaceView();

	// Left panel: which algorithms race. Returns true when the choice changed (start a new race).
	bool controls();
	// Playback bar: restart, step, play, end, speed and the operation slider
	void bar();
	// Info panel: how the race is timed and the standings
	void info();
	void update(double seconds);
	void draw(sf::RenderTarget& target, sf::FloatRect area);
	// Space, arrows (Shift: 10 operations), Home, End, + and -. Returns true when used.
	bool keyPressed(const sf::Event::KeyPressed& key);

	// A new race of the chosen algorithms on this input, at operation 0
	void start(const std::vector<int>& input);
	void seek(long long tick);
	// The largest input every chosen algorithm accepts (bogo sort: 7)
	int maxSize() const;
	std::vector<const SortAlgorithm*> racers() const;

	void saveSettings(Settings& settings) const;
	void loadSettings(const Settings& settings);

	// For the status bar
	status_bar::Info status() const { return race_playback::status(race_, clock_); }
	static constexpr int MAX_RACERS = 4;

private:
	Caption caption() const;

	std::vector<bool> chosen_; // by index in sortAlgorithms()
	SortRace race_;
	race_playback::Clock clock_;
};
