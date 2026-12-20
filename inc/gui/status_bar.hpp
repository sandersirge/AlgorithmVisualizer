#pragma once

#include <array>
#include <cstddef>
#include <cstdint>
#include <string>
#include <string_view>

// The status bar along the bottom of the window: what the tab does now (playing, paused, a race, a
// benchmark, a GIF recording, ...), the step, the speed, the input, the look and the last message. The
// text and the narrow-window rules are here, without ImGui, so gui_logic_test checks them; the web app
// has the same functions in web/src/app/shared/status-bar.ts (status-bar.spec.ts mirrors the tests).
namespace status_bar {

// Height in pixels at interface scale 1 and text size 100% (the web app's footer is as tall)
inline constexpr float HEIGHT = 26.f;
// A message shows this long (seconds), fading out over the last FADE seconds
inline constexpr double NOTICE_SECONDS = 6.0;
inline constexpr double NOTICE_FADE = 1.0;

enum class State {
	Ready, // at step 0: nothing has run yet
	Playing,
	Paused,
	Finished,
	Editing,   // the grid or graph is being edited (or the run waits for an edit)
	Recording, // a GIF recording runs (frames counts them)
	Quiz,      // playback waits for a quiz answer
	RaceRunning,
	RacePaused,
	RaceFinished,
	Benchmark, // measuring (progress 0..1)
};

// What the tab reports, plus what the app adds (the tab name, a recording)
struct Info {
	State state = State::Paused;
	std::string tab;
	std::string algorithm; // the selected algorithm, structure or "3 racers"
	std::uint64_t step = 0;
	std::uint64_t total = 0;
	bool totalKnown = true;  // false while the algorithm has more steps to give ("120+")
	bool steps = true;       // false: no step counter (the benchmark)
	double speed = 0.0;      // steps (or operations) per second; 0 = none
	bool operations = false; // a race: the counter and speed are in operations
	std::string input;       // "30 values", "Grid 41×37", "12 nodes, 30 edges", "14 operations"
	int frames = 0;          // Recording
	double progress = 0.0;   // Benchmark
};

// "Playing", "Paused", "Race running", ...
std::string_view stateLabel(State state);
// Not playing: Ready at step 0 (nothing has run yet), Paused further on
constexpr State restState(std::uint64_t step) {
	return step > 0 ? State::Paused : State::Ready;
}
// The pill: the label with what it counts ("Recording GIF · 42 frames", "Benchmark 40%")
std::string pillText(const Info& info);
// Whole percent of step in total (0 when total is 0), never above 100
int percent(std::uint64_t step, std::uint64_t total);
// "Step 40 / 120 · 33%", "Step 40 / 120+" while the total is unknown, "Op 40 / 120 · 33%" in a race;
// empty without a step counter
std::string stepText(const Info& info);
// "0.5 steps/s", "20 steps/s", "1200 ops/s"; empty for speed 0
std::string speedText(double speed, bool operations = false);
// Input summaries
std::string valuesInput(std::size_t count);
std::string gridInput(int columns, int rows);
std::string graphInput(std::size_t nodes, std::size_t edges);
std::string operationsInput(std::size_t count);
// "Dark · standard", "Light · colour-blind"
std::string lookText(std::string_view look, std::string_view palette);
// "UI 100% · text 125%"
std::string sizeText(float interfaceScale, int textSize);

// The items in the order they show (left to right)
enum class Item { State, Tab, Algorithm, Step, Speed, Input, Look, Size, Notice, Count };
inline constexpr std::size_t ITEMS = static_cast<std::size_t>(Item::Count);
// Lowest priority first: what a narrow window hides first. The state pill always stays.
inline constexpr std::array<Item, ITEMS - 1> HIDE_ORDER = {
    Item::Size, Item::Look, Item::Tab, Item::Input, Item::Speed, Item::Notice, Item::Algorithm, Item::Step};
// Which items show in a bar `available` wide: widths (0 = the item has nothing to show) plus `gap`
// between shown items. Hides items in HIDE_ORDER until the rest fits.
std::array<bool, ITEMS> fit(const std::array<float, ITEMS>& widths, float available, float gap);

// How opaque a message `age` seconds old is: 1, then fading to 0 over the last NOTICE_FADE seconds
float noticeAlpha(double age);
// Errors show in the danger colour: "Could not ...", "... error ..."
bool noticeIsError(std::string_view text);
// The file path in a message ("Saved the scenario to C:\...\x.json" gives the path), empty for none
std::string noticePath(std::string_view text);

} // namespace status_bar
