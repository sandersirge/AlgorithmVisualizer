// Algorithm Visualizer: sorting and pathfinding/graph algorithms, played step by step.
//
// algoviz                                         opens the app
// algoviz --screenshot out.png [--mode M] [--algorithm ID] [--preset P] [--hide left|right|both] [--step N]
//         [--scale F]
//                                                 saves a picture of tab M (0 = sorting) at step N
// algoviz --version | --help | --no-settings
#include "core/settings.hpp"
#include "core/version.hpp"
#include "gui/app.hpp"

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

Screenshots (the window opens, renders a few frames, saves the picture and closes):
  --screenshot FILE       save a PNG of the window to FILE
  --mode M                tab: 0 sorting, 1 grid, 2 graph
  --algorithm ID          algorithm id, e.g. merge, astar, floyd_warshall
  --view V                sorting tab: animation, race, or benchmark (measures, then shows the chart);
                          grid tab: animation or race
  --option NAME=VALUE     a tab setting, e.g. query=A,J (graph tab: the distance matrix entry A to J)
  --preset P              grid maze or graph preset by index
  --hide left|right|both  collapse side panels
  --step N                jump to playback step N
  --scale F               interface scale, e.g. 1.5 (default 1)
)";

} // namespace

int main(int argc, char* argv[]) {
	bool takeScreenshot = false;
	App::Screenshot options;
	bool keepSettings = true;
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
		if (option == "--screenshot") {
			takeScreenshot = true;
			options.file = std::filesystem::path(value);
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
	return app.run(screenshot, settingsFile);
}
