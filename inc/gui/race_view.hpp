#pragma once

#include "core/race.hpp"
#include "core/settings.hpp"
#include "gui/caption.hpp"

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

	static constexpr int MAX_RACERS = 4;

private:
	Caption caption() const;
	void step(long long ticks);

	std::vector<bool> chosen_; // by index in sortAlgorithms()
	SortRace race_;
	bool playing_ = false;
	double speed_ = 12.0; // operations per second
	double accumulator_ = 0;
};
