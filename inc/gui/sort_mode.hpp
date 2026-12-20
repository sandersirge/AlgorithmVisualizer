#pragma once

#include "core/player.hpp"
#include "core/random.hpp"
#include "core/sort_state.hpp"
#include "core/sorts.hpp"
#include "gui/benchmark_view.hpp"
#include "gui/caption.hpp"
#include "gui/player_mode.hpp"
#include "gui/race_view.hpp"
#include "gui/sound.hpp"

#include <array>
#include <memory>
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
	std::string_view view() const override;
	void switchView(std::string_view view) override;
	// sound=on|off besides PlayerMode's options
	bool setOption(std::string_view name, std::string_view value) override;
	void seek(std::size_t step) override;
	// The race or the benchmark when shown, else the run
	status_bar::Info status() const override {
		return view_ == View::Race        ? race_.status()
		       : view_ == View::Benchmark ? benchmark_.status()
		                                  : PlayerMode::status();
	}
	void saveSettings(Settings& settings) const override;
	void loadSettings(const Settings& settings) override;
	// The animation's input (the step: in the animation view only)
	std::optional<Scenario> scenario() const override;
	// The values become typed numbers; the animation view opens
	std::string loadScenario(const Scenario& scenario, std::vector<std::string>& notes) override;

private:
	const SortAlgorithm& algorithm() const { return sortAlgorithms()[static_cast<size_t>(algorithmIndex_)]; }
	// New input from size, distribution and seed (or the typed numbers), then a new run
	void regenerate();
	// A new run of the selected algorithm on the current input
	void restartRun();
	// Reads the numbers typed into customText_; false if there are none
	bool applyCustomInput();
	// The Input card's content (maxSize: the size slider's end)
	void inputSection(int maxSize);
	std::string_view algorithmId() const override { return algorithm().id; }
	std::string_view algorithmName() const override { return algorithm().name; }
	std::string inputSummary() const override { return status_bar::valuesInput(input_.size()); }
	const std::vector<std::string_view>& pseudocode() const override { return algorithm().pseudocode; }
	std::string_view stepUnit() const override { return algorithm().stepUnit; }
	const std::vector<CallSignature>& callSignatures() const override { return algorithm().calls; }
	std::string describe(const Event& event) const override;
	Caption captionFor(const Event* event) const override;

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

	// Sound: a tone per compare and write while playing or stepping forward, a sweep at the end
	void soundCheckbox();
	void playSound(double seconds, bool playing);
	bool sound_ = false;
	int volume_ = sound::DEFAULT_VOLUME; // percent
	ToneSynth synth_;
	sound::Throttle throttle_;
	double soundClock_ = 0.0;     // seconds the tab has been updated, for the throttle and the sweep
	std::size_t soundCursor_ = 0; // the step and jump count heard last
	std::size_t soundJumps_ = 0;
	int inputLo_ = 0; // the value range of the input (the pitch range)
	int inputHi_ = 1;
	std::vector<double> sweep_; // the finish sweep still to play (fractions), from sweepStart_
	std::size_t sweepNext_ = 0;
	double sweepStart_ = 0.0;
};
