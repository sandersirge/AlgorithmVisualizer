#pragma once

#include "core/player.hpp"
#include "core/settings.hpp"
#include "gui/caption.hpp"
#include "gui/mode.hpp"
#include "gui/playback.hpp"
#include "gui/ui.hpp"

#include <format>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

// What every algorithm tab shares: the player of the current run, the playback bar and its keys, the
// saved speed, breakpoints on pseudocode lines, and the info panel sections that follow a run
// (counters, the current step, the pseudocode).
template <typename State>
class PlayerMode : public Mode {
public:
	void playback() override { playback::bar(player_, stepUnit()); }
	void seek(std::size_t step) override { player_.seek(step); }

protected:
	// settingsPrefix: "sort", "grid", ... for the keys this class saves
	PlayerMode(std::string_view settingsPrefix, double speed) : prefix_(settingsPrefix) {
		player_.setSpeed(speed);
	}

	// The selected algorithm's pseudocode (it must live as long as the program, like the registries')
	// and what one coarse step of it is ("pass", "merge", ...; empty = none)
	virtual const std::vector<std::string_view>& pseudocode() const = 0;
	virtual std::string_view stepUnit() const = 0;
	// What the current step does, in words (the caption above the drawing and in the info panel)
	virtual Caption captionFor(const Event* event) const = 0;

	// Drops the run's generator, keeping the speed. Call it before replacing what the run reads.
	void stopRun() {
		double speed = player_.speed();
		player_.clear();
		player_.setSpeed(speed);
	}
	// Starts a new run at step 0, keeping the speed, and the breakpoints when the algorithm is the same
	void startRun(State initial, Generator<Event> run) {
		double speed = player_.speed();
		player_.load(std::move(initial), std::move(run));
		player_.setSpeed(speed);
		if (&pseudocode() != breakpointsFor_) {
			breakpointsFor_ = &pseudocode();
			breakpoints_.assign(pseudocode().size(), false);
		}
		player_.setBreakpoints(breakpoints_);
	}
	// Plays and records a few steps ahead, so the step slider soon knows the total
	void updatePlayer(double seconds) {
		player_.update(seconds);
		player_.prefetch(playback::PREFETCH_PER_FRAME);
	}
	bool playbackKey(const sf::Event::KeyPressed& key) {
		return playback::shortcut(player_, key, !stepUnit().empty());
	}

	// Info panel: counters (the step count is added), the current step and the pseudocode, whose
	// lines toggle breakpoints when clicked
	void progressSections(std::vector<std::pair<std::string, std::string>> counters) {
		ui::section("Counters");
		counters.emplace_back("step", std::format("{} / {}{}", player_.cursor(), player_.recorded(),
		                                          player_.finished() ? "" : "+"));
		ui::stats(counters);

		ui::section("Current step");
		ui::stepCard(captionFor(player_.current()));

		ui::section("Pseudocode");
		if (ui::pseudocode(pseudocode(), player_.current() ? player_.current()->line : -1, &breakpoints_)) {
			player_.setBreakpoints(breakpoints_);
		}
		int count = static_cast<int>(std::ranges::count(breakpoints_, true));
		if (count == 0) {
			ImGui::TextDisabled("Click a line to pause there while playing.");
		} else {
			ImGui::TextDisabled("%d breakpoint%s: playing pauses there.", count, count == 1 ? "" : "s");
			ImGui::SameLine();
			if (ImGui::SmallButton("Clear")) {
				breakpoints_.assign(breakpoints_.size(), false);
				player_.setBreakpoints(breakpoints_);
			}
		}
	}

	void saveSpeed(Settings& settings) const { settings.setDouble(prefix_ + ".speed", player_.speed()); }
	void loadSpeed(const Settings& settings) {
		player_.setSpeed(settings.getDouble(prefix_ + ".speed", player_.speed(), Player<State>::MIN_SPEED,
		                                    Player<State>::MAX_SPEED));
	}

	Player<State> player_;

private:
	std::string prefix_;
	std::vector<bool> breakpoints_;                                 // by pseudocode line
	const std::vector<std::string_view>* breakpointsFor_ = nullptr; // the pseudocode they belong to
};
