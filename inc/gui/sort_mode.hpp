#pragma once

#include "core/player.hpp"
#include "core/random.hpp"
#include "core/sort_state.hpp"
#include "core/sorts.hpp"
#include "gui/benchmark_view.hpp"
#include "gui/caption.hpp"
#include "gui/player_mode.hpp"
#include "gui/race_view.hpp"

#include <array>
#include <memory>
#include <optional>
#include <string>
#include <vector>

// The sorting tab: bars, the helper arrays, counters and pseudocode
class SortMode : public PlayerMode<SortState> {
public:
	SortMode();

	const char* name() const override { return "Sorting"; }
	void controls() override;
	void info() override;
	void playback() override;
	void update(double seconds) override;
	void draw(sf::RenderTarget& target, sf::FloatRect area) override;
	bool keyPressed(const sf::Event::KeyPressed& key) override;
	bool selectAlgorithm(std::string_view id) override;
	bool selectView(std::string_view view) override;
	void seek(std::size_t step) override;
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
	std::string_view algorithmId() const override { return algorithm().id; }
	std::string_view algorithmName() const override { return algorithm().name; }
	const std::vector<std::string_view>& pseudocode() const override { return algorithm().pseudocode; }
	std::string_view stepUnit() const override { return algorithm().stepUnit; }
	const std::vector<CallSignature>& callSignatures() const override { return algorithm().calls; }
	std::string describe(const Event& event) const override;
	Caption captionFor(const Event* event) const override;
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
	std::size_t scannedEvents_ = 0; // history entries checked for countsUsed_
	int countsUsed_ = 0;            // counts entries the current run writes

	// What the drawing area shows: one algorithm step by step, the benchmark chart, or a race
	enum class View { Animation, Benchmark, Race };
	View view_ = View::Animation;
	BenchmarkView benchmark_;
	RaceView race_;
	// The input for the race: like input_, but at most as long as every racer accepts
	std::vector<int> raceInput() const;
	void restartRace();

	// View options
	bool showValues_ = true;
	bool smoothMotion_ = true;

	// Where each bar is drawn: its slot position (fractional while sliding) and height
	std::vector<float> shownSlot_;
	std::vector<float> shownValue_;
	std::vector<float> shownAux_;
	std::size_t shownCursor_ = 0;
	// A value being copied between the array and aux (merge sort and friends): a bar flies from its
	// source to its target over one animation step
	struct Flight {
		bool fromAux; // aux -> array (Set), otherwise array -> aux (AuxSet)
		int from;
		int to;
		int value;
		float progress = 0.f; // 0..1
	};
	std::optional<Flight> flight_;
};
