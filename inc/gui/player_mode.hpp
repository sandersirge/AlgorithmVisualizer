#pragma once

#include "core/call_stack.hpp"
#include "core/player.hpp"
#include "core/settings.hpp"
#include "gui/caption.hpp"
#include "gui/mode.hpp"
#include "gui/playback.hpp"
#include "gui/theme.hpp"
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
	std::size_t step() const override { return player_.cursor(); }
	Caption currentCaption() const override { return captionFor(player_.current()); }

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
	// The selected algorithm's recursive functions (empty = no call stack section) and how a node
	// argument of a call is written
	virtual const std::vector<CallSignature>& callSignatures() const {
		static const std::vector<CallSignature> NONE;
		return NONE;
	}
	virtual std::string nodeName(int node) const { return std::to_string(node); }

	// The caption of a Call or Return event (the state is the one after the event)
	Caption callCaption(const Event& event) const {
		const std::vector<CallSignature>& signatures = callSignatures();
		Frame frame = frameOf(event);
		if (frame.kind < 0 || static_cast<size_t>(frame.kind) >= signatures.size()) {
			return {};
		}
		std::string call = formatCall(signatures[static_cast<size_t>(frame.kind)], frame,
		                              [this](int node) { return nodeName(node); });
		auto depth = player_.state().frames.size();
		const sf::Color MUTED{150, 158, 180};
		if (event.type == EventType::Call) {
			return {{"Call "}, {call, theme::COMPARE}, {std::format("   depth {}", depth), MUTED}};
		}
		return {{"Return from "},
		        {call, theme::SORTED},
		        {depth == 0 ? std::string("   back at the top") : std::format("   back to depth {}", depth),
		         MUTED}};
	}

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

		hoveredFrame_ = -1;
		const std::vector<CallSignature>& signatures = callSignatures();
		if (!signatures.empty()) {
			const std::vector<Frame>& frames = player_.state().frames;
			ui::section("Call stack");
			std::vector<std::string> rows;
			rows.reserve(frames.size());
			for (const Frame& frame : frames) {
				rows.push_back(formatCall(signatures[static_cast<size_t>(frame.kind)], frame,
				                          [this](int node) { return nodeName(node); }));
			}
			hoveredFrame_ = ui::callStack(rows);
		}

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
	// The call stack row under the mouse (index into the state's frames), -1 = none; the drawing can
	// highlight what that call works on
	int hoveredFrame_ = -1;

private:
	std::string prefix_;
	std::vector<bool> breakpoints_;                                 // by pseudocode line
	const std::vector<std::string_view>* breakpointsFor_ = nullptr; // the pseudocode they belong to
};
