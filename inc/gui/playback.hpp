#pragma once

#include "core/player.hpp"

#include <SFML/Window/Event.hpp>
#include <imgui.h>

#include <cstdint>
#include <format>
#include <string>

// The playback bar and keyboard shortcuts, shared by every mode
namespace playback {

// How many not yet needed steps are recorded per frame, so the step slider knows the total soon
inline constexpr std::size_t PREFETCH_PER_FRAME = 20'000;

template <typename State>
void bar(Player<State>& player) {
	const ImVec2 button{56.f, 0.f};
	if (ImGui::Button("|<", button)) {
		player.restart();
	}
	ImGui::SetItemTooltip("Restart (Home)");
	ImGui::SameLine();
	if (ImGui::Button("<", button)) {
		player.pause();
		player.stepBack();
	}
	ImGui::SetItemTooltip("Step back (Left)");
	ImGui::SameLine();
	if (ImGui::Button(player.playing() ? "Pause" : "Play", ImVec2{80.f, 0.f})) {
		player.togglePlay();
	}
	ImGui::SetItemTooltip("Play / pause (Space)");
	ImGui::SameLine();
	if (ImGui::Button(">", button)) {
		player.pause();
		player.stepForward();
	}
	ImGui::SetItemTooltip("Step forward (Right)");
	ImGui::SameLine();
	if (ImGui::Button(">|", button)) {
		player.toEnd();
	}
	ImGui::SetItemTooltip("Jump to the end (End)");

	ImGui::SameLine(0.f, 24.f);
	float speed = static_cast<float>(player.speed());
	ImGui::SetNextItemWidth(260.f);
	if (ImGui::SliderFloat("Speed", &speed, static_cast<float>(Player<State>::MIN_SPEED),
	                       static_cast<float>(Player<State>::MAX_SPEED), "%.1f steps/s",
	                       ImGuiSliderFlags_Logarithmic)) {
		player.setSpeed(speed);
	}
	ImGui::SetItemTooltip("Faster / slower: + and -");

	// Step slider over everything recorded so far ("+" while the algorithm has more to give)
	std::uint64_t step = player.cursor();
	std::uint64_t last = player.recorded();
	std::string format = std::format("step %llu / {}{}", last, player.finished() ? "" : "+");
	if (player.limitReached()) {
		format += " (step limit)";
	}
	ImGui::SetNextItemWidth(-1.f);
	std::uint64_t first = 0;
	if (ImGui::SliderScalar("##step", ImGuiDataType_U64, &step, &first, &last, format.c_str())) {
		player.pause();
		player.seek(step);
	}
}

// Space, arrows, Home, End, + and -. Returns true when the key was used.
template <typename State>
bool shortcut(Player<State>& player, const sf::Event::KeyPressed& key) {
	using Key = sf::Keyboard::Key;
	switch (key.code) {
	case Key::Space:
		player.togglePlay();
		return true;
	case Key::Right:
		player.pause();
		player.stepForward();
		return true;
	case Key::Left:
		player.pause();
		player.stepBack();
		return true;
	case Key::Home:
		player.restart();
		return true;
	case Key::End:
		player.toEnd();
		return true;
	case Key::Add:
	case Key::Equal:
		player.setSpeed(player.speed() * 1.5);
		return true;
	case Key::Subtract:
	case Key::Hyphen:
		player.setSpeed(player.speed() / 1.5);
		return true;
	default:
		return false;
	}
}

} // namespace playback
