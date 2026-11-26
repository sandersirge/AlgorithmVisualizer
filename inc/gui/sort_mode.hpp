#pragma once

#include "core/player.hpp"
#include "core/random.hpp"
#include "core/sort_state.hpp"
#include "core/sorts.hpp"
#include "gui/caption.hpp"
#include "gui/mode.hpp"

#include <array>
#include <memory>
#include <string>
#include <vector>

// The sorting tab: bars, the helper arrays, counters and pseudocode
class SortMode : public Mode {
public:
	SortMode();

	const char* name() const override { return "Sorting"; }
	void controls() override;
	void info() override;
	void playback() override;
	void update(double seconds) override;
	void draw(sf::RenderTarget& target, sf::FloatRect area) override;
	bool keyPressed(const sf::Event::KeyPressed& key) override;
	void seek(std::size_t step) override { player_.seek(step); }
	bool selectAlgorithm(std::string_view id) override;
	void saveSettings(Settings& settings) const override;
	void loadSettings(const Settings& settings) override;

private:
	const SortAlgorithm& algorithm() const { return sortAlgorithms()[static_cast<size_t>(algorithmIndex_)]; }
	// New input from size, distribution and seed (or the typed numbers), then a new run
	void regenerate();
	// A new run of the selected algorithm on the current input
	void restartRun();
	// Reads the numbers typed into customText_; false if there are none
	bool applyCustomInput();
	std::string describe(const Event& event) const;
	Caption captionFor(const Event* event) const;
	// Moves the drawn bars towards the state: swapped bars slide, written bars grow or shrink
	void animate(double seconds);

	int algorithmIndex_ = 0;
	int size_ = 30;
	int distributionIndex_ = 0;
	int seed_ = 1;
	bool customInput_ = false;      // the input is the user's numbers, not generated
	std::vector<int> customValues_; // the numbers last typed in
	std::array<char, 512> customText_{};
	std::string customMessage_;
	std::vector<int> input_;
	std::unique_ptr<SortTracer> tracer_;
	Player<SortState> player_;
	std::size_t scannedEvents_ = 0; // history entries checked for countsUsed_
	int countsUsed_ = 0;            // counts entries the current run writes

	// View options
	bool showValues_ = true;
	bool smoothMotion_ = true;

	// Where each bar is drawn: its slot position (fractional while sliding) and height
	std::vector<float> shownSlot_;
	std::vector<float> shownValue_;
	std::vector<float> shownAux_;
	std::size_t shownCursor_ = 0;
};
