#pragma once

#include "core/player.hpp"
#include "core/timeline.hpp"
#include "gui/scale.hpp"
#include "gui/theme.hpp"
#include "gui/ui.hpp"

#include <SFML/Window/Event.hpp>
#include <imgui.h>

#include <algorithm>
#include <cmath>
#include <cstdint>
#include <format>
#include <optional>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

// The playback bar and keyboard shortcuts, shared by every mode
namespace playback {

// How many not yet needed steps are recorded per frame, so the step slider knows the total soon
inline constexpr std::size_t PREFETCH_PER_FRAME = 20'000;
// Set by the status bar's speed: the next bar drawn gives its speed slider the keyboard focus (as text
// input, so a speed can be typed)
inline bool focusSpeed = false;

// What the step slider keeps between frames: its marks, made again only when the run, the breakpoints or
// the slider's width change, and the press that snapped to a breakpoint mark
struct Timeline {
	timeline::Index index;
	timeline::Marks marks;
	std::size_t revision = 0; // of the index, and the total and width the marks were made for
	std::size_t total = 0;
	double width = -1.0;
	std::optional<std::size_t> snapped; // the mark a click went to, until it turns into a drag
	float pressX = 0.f;
	std::optional<std::size_t> shownStep; // show this step's tooltip without a mouse (for screenshots)
};

// The tooltip above the slider: it takes no input and lies clear of the slider, so it is never in the way
inline void stepTooltip(const timeline::HoverText& text, float x, float bottom) {
	using scale::px;
	const float wrap = px(360.f);
	ImGui::PushFont(ui::fonts().body);
	const ImVec2 padding{px(theme::tokens::SPACE_2), px(theme::tokens::SPACE_1)};
	ImGui::PushStyleVar(ImGuiStyleVar_WindowPadding, padding);
	float width = std::max(ImGui::CalcTextSize(text.title.c_str(), nullptr, false, wrap).x,
	                       ImGui::CalcTextSize(text.detail.c_str(), nullptr, false, wrap).x) +
	              2.f * padding.x;
	float room = ImGui::GetIO().DisplaySize.x - width;
	ImGui::SetNextWindowPos({std::clamp(x - width / 2.f, 0.f, std::max(0.f, room)), bottom}, ImGuiCond_Always,
	                        {0.f, 1.f});
	if (ImGui::BeginTooltip()) {
		ImGui::PushTextWrapPos(ImGui::GetCursorPosX() + wrap);
		ImGui::TextUnformatted(text.title.c_str());
		if (!text.detail.empty()) {
			ImGui::PushStyleColor(ImGuiCol_Text, ui::MUTED);
			ImGui::TextUnformatted(text.detail.c_str());
			ImGui::PopStyleColor();
		}
		ImGui::PopTextWrapPos();
		ImGui::EndTooltip();
	}
	ImGui::PopStyleVar();
	ImGui::PopFont();
}

// The step slider over everything recorded so far, with a tick along the bottom edge where each unit
// starts and a triangle at the top edge where a step hits a breakpoint
template <typename State>
void stepSlider(Player<State>& player, Timeline& line, std::string_view unit,
                const std::vector<std::string_view>& code) {
	using scale::px;
	std::uint64_t step = player.cursor();
	const std::uint64_t first = 0;
	const std::uint64_t last = player.recorded();
	std::string format = std::format("step %llu / {}{}", last, player.finished() ? "" : "+");
	if (player.limitReached()) {
		format += " (step limit)";
	}
	if (player.atBreakpoint()) {
		format += std::format("   breakpoint, line {}", player.current()->line + 1);
	}

	// Where ImGui draws the grab (SliderBehaviorT): from its centre at step 0 to its centre at the last
	const ImVec2 min = ImGui::GetCursorScreenPos();
	const ImVec2 max{min.x + ImGui::GetContentRegionAvail().x, min.y + ImGui::GetFrameHeight()};
	const float inner = max.x - min.x - 4.f;
	const float grab =
	    std::min(std::max(inner / (static_cast<float>(last) + 1.f), ImGui::GetStyle().GrabMinSize),
	             std::max(inner, 0.f));
	const float left = min.x + 2.f + grab / 2.f;
	const double width = inner - grab;
	auto pixel = [&](std::size_t s) { return left + static_cast<float>(timeline::position(s, last, width)); };

	line.index.update(player.runs(), player.history(), player.breakpoints());
	if (line.revision != line.index.revision() || line.total != last || line.width != width) {
		line.revision = line.index.revision();
		line.total = last;
		line.width = width;
		line.marks = timeline::layout(line.index.starts(), line.index.breaks(), last, width,
		                              px(static_cast<float>(timeline::TICK_SPACING)),
		                              px(static_cast<float>(timeline::BREAK_SPACING)));
	}

	ImGuiIO& io = ImGui::GetIO();
	const ImVec2 mouse = io.MousePos;
	auto snapAt = [&](float x) {
		return timeline::snap(x - left, line.marks.breakpoints, last, width,
		                      px(static_cast<float>(timeline::SNAP_DISTANCE)));
	};
	// A press near a breakpoint mark goes to the mark, until the mouse has moved far enough to be a drag
	if (ImGui::IsMouseClicked(ImGuiMouseButton_Left) && !io.KeyCtrl && ImGui::IsWindowHovered() &&
	    ImGui::IsMouseHoveringRect(min, max)) {
		line.snapped = snapAt(mouse.x);
		line.pressX = mouse.x;
	} else if (!ImGui::IsMouseDown(ImGuiMouseButton_Left) ||
	           std::abs(mouse.x - line.pressX) > px(static_cast<float>(timeline::DRAG_DISTANCE))) {
		line.snapped.reset();
	}
	if (line.snapped) {
		io.MousePos.x = pixel(*line.snapped); // the slider sees the mouse exactly on the mark
	}
	ImGui::SetNextItemWidth(-1.f);
	bool edited = ImGui::SliderScalar("##step", ImGuiDataType_U64, &step, &first, &last, format.c_str());
	io.MousePos = mouse;
	if (edited) {
		player.pause();
		player.seek(line.snapped.value_or(step));
	}
	const bool dragging = ImGui::IsItemActive() && !line.snapped;
	const bool hovered = ImGui::IsItemHovered() || ImGui::IsItemActive();

	ImDrawList* draw = ImGui::GetWindowDrawList();
	const float grabX = pixel(step);
	for (std::uint32_t s : line.marks.ticks) {
		float x = std::floor(pixel(s));
		// Not on the grab: the current step stays plain to see
		if (std::abs(x - grabX) > grab / 2.f + 1.f) {
			draw->AddRectFilled({x, max.y - px(7.f)},
			                    {x + std::max(1.f, std::floor(px(1.f))), max.y - px(2.f)},
			                    ImGui::GetColorU32(ui::MUTED));
		}
	}
	for (std::uint32_t s : line.marks.breakpoints) {
		// Filled in the breakpoint colour; the edge in the text colour is what stands out in every theme
		float x = pixel(s);
		const ImVec2 a{x - px(4.5f), min.y - px(1.f)};
		const ImVec2 b{x + px(4.5f), min.y - px(1.f)};
		const ImVec2 c{x, min.y + px(7.f)};
		draw->AddTriangleFilled(a, b, c, ImGui::GetColorU32(ui::DANGER));
		draw->AddTriangle(a, b, c, ImGui::GetColorU32(ImGuiCol_Text), px(1.f));
	}

	// The tooltip shows the step a click would go to
	std::optional<std::size_t> shown = line.shownStep;
	if (!shown && hovered && ImGui::IsMousePosValid() && last > 0 && !ImGui::GetIO().WantTextInput) {
		std::optional<std::size_t> mark = dragging       ? std::nullopt
		                                  : line.snapped ? line.snapped
		                                                 : snapAt(mouse.x);
		shown = mark.value_or(timeline::stepAt(mouse.x - left, last, width));
	}
	if (shown && *shown <= player.recorded()) {
		int codeLine = *shown > 0 ? player.history()[*shown - 1].line : -1;
		std::string_view text = codeLine >= 0 && static_cast<std::size_t>(codeLine) < code.size()
		                            ? code[static_cast<std::size_t>(codeLine)]
		                            : std::string_view{};
		stepTooltip(timeline::hoverText(*shown, line.index.starts(), unit, codeLine, text,
		                                line.index.isBreak(*shown)),
		            line.shownStep ? pixel(*shown) : mouse.x, min.y - px(6.f));
	}
}

// unit: what one coarse step is ("pass", "merge", ...); empty disables the coarse step buttons
template <typename State>
void bar(Player<State>& player, Timeline& line, std::string_view unit,
         const std::vector<std::string_view>& code) {
	using scale::px;
	// Six buttons plus Play (2 wide) in one row: narrower than 48 px when the bar is too narrow for
	// them (large interface scale on a small screen), so they never run off the edge
	float spacing = ImGui::GetStyle().ItemSpacing.x;
	float buttonWidth = std::min(px(48.f), (ImGui::GetContentRegionAvail().x - 6.f * spacing) / 8.f);
	const ImVec2 button{buttonWidth, 0.f};
	const ImVec2 playButton{buttonWidth * 2.f, 0.f};
	if (ui::mediaButton("start", ui::MediaIcon::Start, button)) {
		player.restart();
	}
	ImGui::SetItemTooltip("Restart (Home)");
	ImGui::SameLine();
	ImGui::BeginDisabled(unit.empty());
	if (ui::mediaButton("unit_back", ui::MediaIcon::UnitBack, button)) {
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
	if (ui::mediaButton("back", ui::MediaIcon::Back, button)) {
		player.pause();
		player.stepBack();
	}
	ImGui::SetItemTooltip("Step back (Left)");
	ImGui::SameLine();
	if (ui::mediaButton("play", player.playing() ? ui::MediaIcon::Pause : ui::MediaIcon::Play, playButton,
	                    player.playing() ? "Pause" : "Play", ui::ButtonKind::Primary)) {
		player.togglePlay();
	}
	ImGui::SetItemTooltip("Play / pause (Space); stops at breakpoints");
	ImGui::SameLine();
	if (ui::mediaButton("forward", ui::MediaIcon::Forward, button)) {
		player.pause();
		player.stepForward();
	}
	ImGui::SetItemTooltip("Step forward (Right)");
	ImGui::SameLine();
	ImGui::BeginDisabled(unit.empty());
	if (ui::mediaButton("unit_forward", ui::MediaIcon::UnitForward, button)) {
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
	if (ui::mediaButton("end", ui::MediaIcon::End, button)) {
		player.toEnd();
	}
	ImGui::SetItemTooltip("Jump to the end (End)");

	ImGui::SameLine(0.f, px(24.f));
	float speed = static_cast<float>(player.speed());
	// Next to the buttons when there is room (at most 260 px); otherwise (large interface scale, narrow
	// window) at the start of the second row, before the step slider, so it never ends up off-screen
	float room = ImGui::GetContentRegionAvail().x - ImGui::CalcTextSize("Speed").x -
	             ImGui::GetStyle().ItemInnerSpacing.x;
	bool besideButtons = room >= px(120.f);
	if (!besideButtons) {
		ImGui::NewLine();
	}
	ImGui::SetNextItemWidth(besideButtons ? std::min(px(260.f), room) : px(170.f));
	if (std::exchange(focusSpeed, false)) {
		ImGui::SetKeyboardFocusHere();
	}
	if (ImGui::SliderFloat(
	        besideButtons ? "Speed" : "##speed", &speed, static_cast<float>(Player<State>::MIN_SPEED),
	        static_cast<float>(Player<State>::MAX_SPEED), "%.1f steps/s", ImGuiSliderFlags_Logarithmic)) {
		player.setSpeed(speed);
	}
	ImGui::SetItemTooltip("Speed. Faster / slower: + and -");
	if (!besideButtons) {
		ImGui::SameLine();
	}

	stepSlider(player, line, unit, code);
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
