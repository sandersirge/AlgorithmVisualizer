#pragma once

#include "core/player.hpp"
#include "core/random.hpp"
#include "core/sort_state.hpp"
#include "core/sorts.hpp"
#include "gui/mode.hpp"

#include <memory>
#include <string>
#include <vector>

// The sorting tab: bars, the helper array, counters and pseudocode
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

private:
	const SortAlgorithm& algorithm() const { return sortAlgorithms()[static_cast<size_t>(algorithmIndex_)]; }
	// New input from size, distribution and seed, then a new run
	void regenerate();
	// A new run of the selected algorithm on the current input
	void restartRun();
	std::string describe(const Event& event) const;

	int algorithmIndex_ = 0;
	int size_ = 60;
	int distributionIndex_ = 0;
	int seed_ = 1;
	std::vector<int> input_;
	std::unique_ptr<SortTracer> tracer_;
	Player<SortState> player_;
	std::size_t scannedEvents_ = 0; // history entries checked for countsUsed_
	int countsUsed_ = 0;            // counts entries the current run writes
};
