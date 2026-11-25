// Algorithm Visualizer: sorting and pathfinding/graph algorithms, played step by step.
//
// algoviz                                         opens the app
// algoviz --screenshot out.png [--mode M] [--algorithm ID] [--preset P] [--hide left|right|both] [--step N]
//                                                 saves a picture of tab M (0 = sorting) at step N
#include "gui/app.hpp"

#include <cstdlib>
#include <optional>
#include <string_view>

int main(int argc, char* argv[]) {
	std::optional<App::Screenshot> screenshot;
	for (int i = 1; i + 1 < argc; i += 2) {
		std::string_view option = argv[i];
		if (option == "--screenshot") {
			screenshot = screenshot.value_or(App::Screenshot{});
			screenshot->file = argv[i + 1];
		} else if (option == "--mode" && screenshot) {
			screenshot->mode = std::atoi(argv[i + 1]);
		} else if (option == "--algorithm" && screenshot) {
			screenshot->algorithm = argv[i + 1];
		} else if (option == "--preset" && screenshot) {
			screenshot->preset = std::atoi(argv[i + 1]);
		} else if (option == "--hide" && screenshot) {
			std::string_view side = argv[i + 1];
			screenshot->hideLeft = side == "left" || side == "both";
			screenshot->hideRight = side == "right" || side == "both";
		} else if (option == "--step" && screenshot) {
			screenshot->step = static_cast<std::size_t>(std::atoll(argv[i + 1]));
		}
	}
	App app;
	return app.run(screenshot);
}
