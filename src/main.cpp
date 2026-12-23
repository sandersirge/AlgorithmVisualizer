// Algorithm Visualizer: sorting and pathfinding/graph algorithms, played step by step.
//
// algoviz                                         opens the app
// algoviz --screenshot out.png [--mode M] [--algorithm ID] [--preset P] [--hide left|right|both] [--step N]
//         [--scale F]
//                                                 saves a picture of tab M (0 = sorting) at step N
// algoviz --record out.gif [same options] [--to N] [--frames F] [--delay D] [--motion K]
//                                                 saves an animated GIF of the run
// algoviz --step-log out.txt [same options]       saves every step of the run in words
// algoviz --scenario FILE_OR_CODE [same options]  opens (or pictures) a saved scenario
// algoviz --version | --help | --no-settings
#include "core/scenario.hpp"
#include "core/settings.hpp"
#include "core/version.hpp"
#include "gui/app.hpp"

#include <algorithm>
#include <cstdlib>
#include <iostream>
#include <optional>
#include <string>
#include <string_view>

#if defined(_WIN32)
#ifndef NOMINMAX
#define NOMINMAX
#endif
#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#include <windows.h>

#include <cstdio>
#endif

namespace {

// The Windows build is a GUI program without a console of its own: show --help, --version and
// option errors in the console it was started from (output redirected to a file works as it is)
void useParentConsole() {
#if defined(_WIN32)
	HANDLE output = GetStdHandle(STD_OUTPUT_HANDLE);
	if ((output == nullptr || output == INVALID_HANDLE_VALUE) && AttachConsole(ATTACH_PARENT_PROCESS)) {
		(void)std::freopen("CONOUT$", "w", stdout);
		(void)std::freopen("CONOUT$", "w", stderr);
		std::ios::sync_with_stdio();
	}
#endif
}

constexpr std::string_view USAGE = R"(Usage: algoviz [options]

  --no-settings           start from the defaults and do not save settings on exit
  --version               print the version and exit
  --help                  print this text and exit
  --scenario S            open a scenario: a saved .json file, a code or a web app link; its tab
                          opens at its step (also for screenshots; --step N overrides the step)

Screenshots (the window opens, renders a few frames, saves the picture and closes):
  --screenshot FILE       save a PNG of the window to FILE
  --mode M                tab: 0 sorting, 1 grid, 2 graph, 3 data structures
  --algorithm ID          algorithm id, e.g. merge, astar, floyd_warshall, avl, hash_probing
  --view V                sorting tab: animation, race, or benchmark (measures, then shows the chart);
                          grid tab: animation or race
  --option NAME=VALUE     a tab setting, e.g. query=A,J (graph tab: the distance matrix entry A to J);
                          graph tab: zoom=F, layout=on, import=FILE (an edge list);
                          data structures tab: ops="insert 5 3 8, delete 3", size=N, seed=N;
                          any tab: code=python (the Python view next to the pseudocode)
                          graph, grid tab: tool=edge, tool=weight, ...; any tab: help=on (the shortcuts)
  --option breakpoint=5,9 breakpoints on these pseudocode lines, marked on the step slider
  --option hover_step=N   the step slider's tooltip, as with the mouse over step N
  --preset P              grid maze or graph preset by index
  --hide left|right|both  collapse side panels
  --option layout.left_open=off, layout.right_width=500, reduced_motion=on: panel widths and state
  --option section.<tab>.<id>=open|closed  fold a side-panel card (tabs sort, grid, graph, structures;
                          ids are the card titles in snake_case, e.g. section.grid.maze)
  --option status_bar=off hide the status bar at the bottom
  --option menu=B         the open right-click menu: graph tab a node, menu=B-C an edge, menu=empty;
                          grid tab a cell, menu=X,Y
  --option tour=on|N      the first-run tour, from its start or at step N
  --option focus=on       focus mode: the drawing fills the window, without panels and toolbar
  --option search=TEXT    the open search palette with this text (empty: the recent algorithms and the tab's)
  --step N                jump to playback step N
  --scale F               interface scale, e.g. 1.5 (default 1)

Recordings (the same options choose the tab and the run):
  --record FILE           save an animated GIF of the window to FILE, from step --step to step --to
  --to N                  last step of the recording (default: the end of the run)
  --frames F              number of frames, spread evenly over the steps (default 60)
  --delay D               hundredths of a second per frame (default 10)
  --motion K              draw each step's animation in K frames (default 1: steps at rest);
                          e.g. --to 40 --frames 41 --motion 6 for smooth single steps
  --step-log FILE         save every step of the run in words to FILE
)";

} // namespace

int main(int argc, char* argv[]) {
	bool takeScreenshot = false;
	App::Screenshot options;
	bool keepSettings = true;
	std::string scenario;
	for (int i = 1; i < argc; i++) {
		std::string_view option = argv[i];
		if (option == "--version") {
			useParentConsole();
			std::cout << "Algorithm Visualizer " << version::NUMBER << '\n';
			return 0;
		}
		if (option == "--help" || option == "-h") {
			useParentConsole();
			std::cout << USAGE;
			return 0;
		}
		if (option == "--no-settings") {
			keepSettings = false;
			continue;
		}
		if (i + 1 >= argc) {
			useParentConsole();
			std::cerr << "algoviz: unknown option or missing value: " << option << "\n\n" << USAGE;
			return 2;
		}
		std::string value = argv[++i];
		if (option == "--screenshot" || option == "--record" || option == "--step-log") {
			takeScreenshot = true;
			options.file = std::filesystem::path(value);
			options.output = option == "--record"     ? App::Screenshot::Output::Gif
			                 : option == "--step-log" ? App::Screenshot::Output::StepLog
			                                          : App::Screenshot::Output::Picture;
		} else if (option == "--to") {
			options.lastStep = static_cast<std::size_t>(std::atoll(value.c_str()));
		} else if (option == "--frames") {
			options.frames = std::clamp(std::atoi(value.c_str()), 1, 2000);
		} else if (option == "--motion") {
			options.motion = std::clamp(std::atoi(value.c_str()), 1, 30);
		} else if (option == "--delay") {
			options.delay = std::clamp(std::atoi(value.c_str()), 2, 1000);
		} else if (option == "--mode") {
			options.mode = std::atoi(value.c_str());
		} else if (option == "--algorithm") {
			options.algorithm = value;
		} else if (option == "--view") {
			options.view = value;
		} else if (option == "--option") {
			std::size_t equals = value.find('=');
			options.options.emplace_back(value.substr(0, equals), equals == std::string::npos
			                                                          ? std::string{}
			                                                          : value.substr(equals + 1));
		} else if (option == "--preset") {
			options.preset = std::atoi(value.c_str());
		} else if (option == "--hide") {
			options.hideLeft = value == "left" || value == "both";
			options.hideRight = value == "right" || value == "both";
		} else if (option == "--scale") {
			options.scale = std::strtof(value.c_str(), nullptr);
			if (!(options.scale > 0.f)) {
				useParentConsole();
				std::cerr << "algoviz: --scale needs a number such as 1.5\n";
				return 2;
			}
		} else if (option == "--scenario") {
			// Checked here, where errors can be printed
			if (ScenarioRead read = loadScenario(value); !read.scenario) {
				useParentConsole();
				std::cerr << "algoviz: --scenario: " << read.error << '\n';
				return 2;
			}
			scenario = value;
		} else if (option == "--step") {
			options.step = static_cast<std::size_t>(std::atoll(value.c_str()));
		} else {
			useParentConsole();
			std::cerr << "algoviz: unknown option: " << option << "\n\n" << USAGE;
			return 2;
		}
	}
	std::optional<App::Screenshot> screenshot;
	std::filesystem::path settingsFile;
	if (takeScreenshot) {
		screenshot = options; // always from the defaults, never from saved settings
	} else if (keepSettings) {
		settingsFile = defaultSettingsFile();
	}
	App app;
	return app.run(screenshot, settingsFile, scenario);
}
