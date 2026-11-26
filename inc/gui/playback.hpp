#pragma once

#include "core/player.hpp"
#include "gui/scale.hpp"

#include <SFML/Window/Event.hpp>
#include <imgui.h>

#include <algorithm>
#include <cstdint>
#include <format>
#include <string>
#include <string_view>

// The playback bar and keyboard shortcuts, shared by every mode
namespace playback {

// How many not yet needed steps are recorded per frame, so the step slider knows the total soon
inline constexpr std::size_t PREFETCH_PER_FRAME = 20'000;

// unit: what one coarse step is ("pass", "merge", ...); empty disables the coarse step buttons
template <typename State>
void bar(Player<State>& player, std::string_view unit = {}) {
	using scale::px;
	const ImVec2 button{px(48.f), 0.f};
	if (ImGui::Button("|<", button)) {
		player.restart();
	}
	ImGui::SetItemTooltip("Restart (Home)");
	ImGui::SameLine();
	ImGui::BeginDisabled(unit.empty());
	if (ImGui::Button("<<", button)) {
		player.pause();
		player.stepUnitBack();
	}
	ImGui::EndDisabled();
	if (unit.empty()) {
		ImGui::SetItemTooltip("No larger steps for this algorithm");
	} else {
		ImGui::SetItemTooltip("Back to the start of this %.*s (Shift+Left)", static_cast<int>(unit.size()),
		                      unit.data());
	}
	ImGui::SameLine();
	if (ImGui::Button("<", button)) {
		player.pause();
		player.stepBack();
	}
	ImGui::SetItemTooltip("Step back (Left)");
	ImGui::SameLine();
	if (ImGui::Button(player.playing() ? "Pause" : "Play", ImVec2{px(72.f), 0.f})) {
		player.togglePlay();
	}
	ImGui::SetItemTooltip("Play / pause (Space); stops at breakpoints");
	ImGui::SameLine();
	if (ImGui::Button(">", button)) {
		player.pause();
		player.stepForward();
	}
	ImGui::SetItemTooltip("Step forward (Right)");
	ImGui::SameLine();
	ImGui::BeginDisabled(unit.empty());
	if (ImGui::Button(">>", button)) {
		player.pause();
		player.stepUnitForward();
	}
	ImGui::EndDisabled();
	if (unit.empty()) {
		ImGui::SetItemTooltip("No larger steps for this algorithm");
	} else {
		ImGui::SetItemTooltip("Run to the start of the next %.*s (Shift+Right)",
		                      static_cast<int>(unit.size()), unit.data());
	}
	ImGui::SameLine();
	if (ImGui::Button(">|", button)) {
		player.toEnd();
	}
	ImGui::SetItemTooltip("Jump to the end (End)");

	ImGui::SameLine(0.f, px(24.f));
	float speed = static_cast<float>(player.speed());
	// At most 260 px, less when the bar is narrow (large interface scale, small window)
	float room = ImGui::GetContentRegionAvail().x - ImGui::CalcTextSize("Speed").x -
	             ImGui::GetStyle().ItemInnerSpacing.x;
	ImGui::SetNextItemWidth(std::max(px(60.f), std::min(px(260.f), room)));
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
	if (player.atBreakpoint()) {
		format += std::format("   breakpoint, line {}", player.current()->line + 1);
	}
	ImGui::SetNextItemWidth(-1.f);
	std::uint64_t first = 0;
	if (ImGui::SliderScalar("##step", ImGuiDataType_U64, &step, &first, &last, format.c_str())) {
		player.pause();
		player.seek(step);
	}
}

// Space, arrows (with Shift: coarse steps, when the algorithm has them), Home, End, + and -.
// Returns true when the key was used.
template <typename State>
bool shortcut(Player<State>& player, const sf::Event::KeyPressed& key, bool coarse = false) {
	using Key = sf::Keyboard::Key;
	switch (key.code) {
	case Key::Space:
		player.togglePlay();
		return true;
	case Key::Right:
		player.pause();
		if (key.shift && coarse) {
			player.stepUnitForward();
		} else {
			player.stepForward();
		}
		return true;
	case Key::Left:
		player.pause();
		if (key.shift && coarse) {
			player.stepUnitBack();
		} else {
			player.stepBack();
		}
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
