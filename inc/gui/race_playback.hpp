#pragma once

#include "core/player.hpp"
#include "gui/playback.hpp"
#include "gui/scale.hpp"
#include "gui/status_bar.hpp"

#include <SFML/Window/Event.hpp>
#include <imgui.h>

#include <algorithm>
#include <cstdint>
#include <format>
#include <string>
#include <utility>

// Playback of a race (SortRace, PathRace): the same bar and keys as a single run, but in operations
// on the race clock. Shared by the sorting and the grid race views.
namespace race_playback {

inline constexpr double MIN_SPEED = 0.5;
inline constexpr double MAX_SPEED = 20'000.0;

struct Clock {
	bool playing = false;
	double speed = 12.0; // operations per second
	double accumulator = 0;
};

template <typename Race>
bool atEnd(const Race& race) {
	return race.lengthKnown() && race.tick() >= race.length();
}

// The race for the status bar: running, paused or finished, the operation and the speed
template <typename Race>
status_bar::Info status(const Race& race, const Clock& clock) {
	using status_bar::State;
	status_bar::Info info;
	info.state = clock.playing      ? State::RaceRunning
	             : race.tick() <= 0 ? State::Ready
	             : atEnd(race)      ? State::RaceFinished
	                                : State::RacePaused;
	info.algorithm = std::format("{} racers", race.laneCount());
	info.step = static_cast<std::uint64_t>(std::max(0LL, race.tick()));
	info.total = static_cast<std::uint64_t>(std::max(0LL, race.length()));
	info.totalKnown = race.lengthKnown();
	info.speed = clock.speed;
	info.operations = true;
	return info;
}

// Moves the clock by `ticks` operations (negative: back) and pauses
template <typename Race>
void step(Race& race, Clock& clock, long long ticks) {
	clock.playing = false;
	clock.accumulator = 0;
	race.seek(std::clamp(race.tick() + ticks, 0LL, race.length()));
}

// To the finish (records every racer to its end first)
template <typename Race>
void toEnd(Race& race, Clock& clock) {
	clock.playing = false;
	race.prefetch(Player<int>::DEFAULT_LIMIT);
	race.seek(race.length());
}

template <typename Race>
void togglePlay(Race& race, Clock& clock) {
	if (!clock.playing && atEnd(race)) {
		race.seek(0);
	}
	clock.playing = !clock.playing;
	clock.accumulator = 0;
}

// Records ahead and advances the clock while playing; pauses when everybody is through
template <typename Race>
void update(Race& race, Clock& clock, double seconds) {
	race.prefetch(playback::PREFETCH_PER_FRAME);
	if (!clock.playing) {
		return;
	}
	clock.accumulator += seconds * clock.speed;
	clock.accumulator = std::min(clock.accumulator, std::max(1.0, clock.speed)); // at most a second's worth
	auto ticks = static_cast<long long>(clock.accumulator);
	clock.accumulator -= static_cast<double>(ticks);
	if (ticks > 0) {
		race.seek(std::min(race.tick() + ticks, race.length()));
	}
	if (atEnd(race)) {
		clock.playing = false;
	}
}

// Restart, back, play, forward, finish, speed and the operation slider
template <typename Race>
void bar(Race& race, Clock& clock) {
	using scale::px;
	float spacing = ImGui::GetStyle().ItemSpacing.x;
	float buttonWidth = std::min(px(48.f), (ImGui::GetContentRegionAvail().x - 4.f * spacing) / 6.f);
	const ImVec2 button{buttonWidth, 0.f};
	if (ui::mediaButton("start", ui::MediaIcon::Start, button)) {
		step(race, clock, -race.tick());
	}
	ImGui::SetItemTooltip("Back to the start (Home)");
	ImGui::SameLine();
	if (ui::mediaButton("back", ui::MediaIcon::Back, button)) {
		step(race, clock, -1);
	}
	ImGui::SetItemTooltip("One operation back (Left; Shift: 10)");
	ImGui::SameLine();
	if (ui::mediaButton("play", clock.playing ? ui::MediaIcon::Pause : ui::MediaIcon::Play,
	                    ImVec2{buttonWidth * 2.f, 0.f}, clock.playing ? "Pause" : "Play",
	                    ui::ButtonKind::Primary)) {
		togglePlay(race, clock);
	}
	ImGui::SetItemTooltip("Play / pause (Space)");
	ImGui::SameLine();
	if (ui::mediaButton("forward", ui::MediaIcon::Forward, button)) {
		step(race, clock, 1);
	}
	ImGui::SetItemTooltip("One operation forward (Right; Shift: 10)");
	ImGui::SameLine();
	if (ui::mediaButton("end", ui::MediaIcon::End, button)) {
		toEnd(race, clock);
	}
	ImGui::SetItemTooltip("Jump to the finish (End)");

	// Speed next to the buttons, or at the start of the second row when there is no room
	ImGui::SameLine(0.f, px(24.f));
	float room = ImGui::GetContentRegionAvail().x - ImGui::CalcTextSize("Speed").x -
	             ImGui::GetStyle().ItemInnerSpacing.x;
	bool besideButtons = room >= px(120.f);
	if (!besideButtons) {
		ImGui::NewLine();
	}
	auto speed = static_cast<float>(clock.speed);
	ImGui::SetNextItemWidth(besideButtons ? std::min(px(260.f), room) : px(170.f));
	if (std::exchange(playback::focusSpeed, false)) {
		ImGui::SetKeyboardFocusHere();
	}
	if (ImGui::SliderFloat(besideButtons ? "Speed" : "##speed", &speed, static_cast<float>(MIN_SPEED),
	                       static_cast<float>(MAX_SPEED), "%.1f ops/s", ImGuiSliderFlags_Logarithmic)) {
		clock.speed = speed;
	}
	ImGui::SetItemTooltip("Operations per second, for every racer. Faster / slower: + and -");
	if (!besideButtons) {
		ImGui::SameLine();
	}

	auto tick = static_cast<std::uint64_t>(race.tick());
	auto last = static_cast<std::uint64_t>(race.length());
	std::string format = std::format("operation %llu / {}{}", last, race.lengthKnown() ? "" : "+");
	ImGui::SetNextItemWidth(-1.f);
	std::uint64_t first = 0;
	if (ImGui::SliderScalar("##tick", ImGuiDataType_U64, &tick, &first, &last, format.c_str())) {
		clock.playing = false;
		race.seek(static_cast<long long>(tick));
	}
}

// Space, arrows (Shift: 10 operations), Home, End, + and -. Returns true when the key was used.
template <typename Race>
bool key(Race& race, Clock& clock, const sf::Event::KeyPressed& key) {
	using Key = sf::Keyboard::Key;
	switch (key.code) {
	case Key::Space:
		togglePlay(race, clock);
		return true;
	case Key::Right:
		step(race, clock, key.shift ? 10 : 1);
		return true;
	case Key::Left:
		step(race, clock, key.shift ? -10 : -1);
		return true;
	case Key::Home:
		step(race, clock, -race.tick());
		return true;
	case Key::End:
		toEnd(race, clock);
		return true;
	case Key::Add:
	case Key::Equal:
		clock.speed = std::min(clock.speed * 1.5, MAX_SPEED);
		return true;
	case Key::Subtract:
	case Key::Hyphen:
		clock.speed = std::max(clock.speed / 1.5, MIN_SPEED);
		return true;
	default:
		return false;
	}
}

inline std::string ordinal(int place) {
	switch (place) {
	case 1:
		return "1st";
	case 2:
		return "2nd";
	case 3:
		return "3rd";
	default:
		return std::format("{}th", place);
	}
}

} // namespace race_playback
