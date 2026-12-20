#include "gui/status_bar.hpp"

#include <algorithm>
#include <cctype>
#include <cmath>
#include <format>

namespace status_bar {

std::string_view stateLabel(State state) {
	switch (state) {
	case State::Ready:
		return "Ready";
	case State::Playing:
		return "Playing";
	case State::Paused:
		return "Paused";
	case State::Finished:
		return "Finished";
	case State::Editing:
		return "Editing";
	case State::Recording:
		return "Recording GIF";
	case State::Quiz:
		return "Quiz";
	case State::RaceRunning:
		return "Race running";
	case State::RacePaused:
		return "Race paused";
	case State::RaceFinished:
		return "Race finished";
	case State::Benchmark:
		return "Benchmark";
	}
	return "";
}

std::string pillText(const Info& info) {
	std::string label(stateLabel(info.state));
	if (info.state == State::Recording) {
		return std::format("{} · {} frame{}", label, info.frames, info.frames == 1 ? "" : "s");
	}
	if (info.state == State::Benchmark) {
		return std::format("{} {}%", label, static_cast<int>(std::clamp(info.progress, 0.0, 1.0) * 100.0));
	}
	return label;
}

int percent(std::uint64_t step, std::uint64_t total) {
	if (total == 0) {
		return 0;
	}
	return static_cast<int>(std::min<std::uint64_t>(step, total) * 100 / total);
}

std::string stepText(const Info& info) {
	if (!info.steps) {
		return {};
	}
	const char* unit = info.operations ? "Op" : "Step";
	if (!info.totalKnown) {
		return std::format("{} {} / {}+", unit, info.step, info.total);
	}
	return std::format("{} {} / {} · {}%", unit, info.step, info.total, percent(info.step, info.total));
}

std::string speedText(double speed, bool operations) {
	if (!(speed > 0.0)) {
		return {};
	}
	const char* unit = operations ? "ops/s" : "steps/s";
	// One decimal below 10 (0.5, 2.5), whole numbers above
	if (speed < 9.95) {
		return std::format("{:.1f} {}", speed, unit);
	}
	return std::format("{:.0f} {}", speed, unit);
}

std::string valuesInput(std::size_t count) {
	return std::format("{} value{}", count, count == 1 ? "" : "s");
}

std::string gridInput(int columns, int rows) {
	return std::format("Grid {}×{}", columns, rows);
}

std::string graphInput(std::size_t nodes, std::size_t edges) {
	return std::format("{} node{}, {} edge{}", nodes, nodes == 1 ? "" : "s", edges, edges == 1 ? "" : "s");
}

std::string operationsInput(std::size_t count) {
	return std::format("{} operation{}", count, count == 1 ? "" : "s");
}

std::string lookText(std::string_view look, std::string_view palette) {
	std::string name(look);
	if (!name.empty()) {
		name[0] = static_cast<char>(std::toupper(static_cast<unsigned char>(name[0])));
	}
	return std::format("{} · {}", name, palette);
}

std::string sizeText(float interfaceScale, int textSize) {
	return std::format("UI {}% · text {}%", static_cast<int>(std::lround(interfaceScale * 100.f)), textSize);
}

std::array<bool, ITEMS> fit(const std::array<float, ITEMS>& widths, float available, float gap) {
	std::array<bool, ITEMS> shown{};
	for (std::size_t i = 0; i < ITEMS; i++) {
		shown[i] = widths[i] > 0.f;
	}
	shown[static_cast<std::size_t>(Item::State)] = true;
	auto total = [&] {
		float sum = 0.f;
		int count = 0;
		for (std::size_t i = 0; i < ITEMS; i++) {
			if (shown[i]) {
				sum += widths[i];
				count++;
			}
		}
		return sum + gap * static_cast<float>(std::max(0, count - 1));
	};
	for (Item item : HIDE_ORDER) {
		if (total() <= available) {
			break;
		}
		shown[static_cast<std::size_t>(item)] = false;
	}
	return shown;
}

float noticeAlpha(double age) {
	if (age < NOTICE_SECONDS - NOTICE_FADE) {
		return 1.f;
	}
	if (age >= NOTICE_SECONDS) {
		return 0.f;
	}
	return static_cast<float>((NOTICE_SECONDS - age) / NOTICE_FADE);
}

bool noticeIsError(std::string_view text) {
	std::string lower(text);
	std::ranges::transform(lower, lower.begin(),
	                       [](unsigned char c) { return static_cast<char>(std::tolower(c)); });
	return lower.starts_with("could not") || lower.find("error") != std::string::npos;
}

std::string noticePath(std::string_view text) {
	auto to = text.find(" to ");
	if (!text.starts_with("Saved") || to == std::string_view::npos) {
		return {};
	}
	std::string_view path = text.substr(to + 4);
	// A remark after the path: "... .gif (the drawing area changed size, ...)"
	if (auto remark = path.find(" ("); remark != std::string_view::npos && path.ends_with(")")) {
		path = path.substr(0, remark);
	}
	if (path.find('/') == std::string_view::npos && path.find('\\') == std::string_view::npos) {
		return {};
	}
	return std::string(path);
}

} // namespace status_bar
