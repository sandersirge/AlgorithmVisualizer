// The tabs' logic that needs no window: every step of every algorithm gets a caption in words, the
// path query option is read correctly, and seeking lands where it should. (The drawing itself is
// checked by gui_smoke.py, which takes screenshots.)
#include "check.hpp"
#include "core/graph_algorithms.hpp"
#include "core/paths.hpp"
#include "core/sorts.hpp"
#include "gui/graph_mode.hpp"
#include "gui/grid_mode.hpp"
#include "gui/sort_mode.hpp"

#include <algorithm>
#include <format>
#include <string>
#include <string_view>

using test::check;

namespace {

// Long runs (bogo sort, IDA*) are checked up to here
constexpr std::size_t MAX_STEPS = 20'000;

std::string text(const Caption& caption) {
	std::string all;
	for (const CaptionPart& part : caption) {
		all += part.text;
	}
	return all;
}

// Steps through a run one event at a time: each step has a caption, and the step count follows
void checkCaptions(Mode& mode, std::string_view tab, std::string_view id) {
	std::string name = std::format("{} {}", tab, id);
	check(mode.selectAlgorithm(id), name + ": selectable");
	mode.seek(0);
	check(mode.step() == 0 && !text(mode.currentCaption()).empty(), name + ": caption before the first step");
	bool captions = true;
	bool steps = true;
	std::size_t step = 1;
	for (; step <= MAX_STEPS; step++) {
		mode.seek(step);
		if (mode.step() < step) {
			break; // the end of the run
		}
		steps = steps && mode.step() == step;
		if (text(mode.currentCaption()).empty()) {
			captions = false;
			check(false, std::format("{}: no caption at step {}", name, step));
			break;
		}
	}
	check(captions, name + ": every step has a caption");
	check(steps, name + ": seek goes to the step asked for");
	check(step > 1, name + ": the run has steps");
	// Back to the start and forward again gives the same caption
	std::size_t middle = step / 2;
	mode.seek(middle);
	std::string before = text(mode.currentCaption());
	mode.seek(0);
	mode.seek(middle);
	check(text(mode.currentCaption()) == before, name + ": same caption after seeking back and forth");
}

void testSortCaptions() {
	SortMode mode;
	for (const SortAlgorithm& algorithm : sortAlgorithms()) {
		checkCaptions(mode, "sort", algorithm.id);
	}
	check(!mode.selectAlgorithm("no-such-sort"), "sort: unknown id refused");
}

void testGridCaptions() {
	GridMode mode;
	for (const PathAlgorithm& algorithm : pathAlgorithms()) {
		checkCaptions(mode, "grid", algorithm.id);
	}
}

void testGraphCaptions() {
	GraphMode mode;
	for (const PathAlgorithm& algorithm : pathAlgorithms()) {
		if (!algorithm.gridOnly) {
			checkCaptions(mode, "graph", algorithm.id);
		}
	}
	check(!mode.selectAlgorithm("jps"), "graph: grid-only searches are not offered");
	for (const GraphAlgorithm& algorithm : graphAlgorithms()) {
		checkCaptions(mode, "graph", algorithm.id);
	}
}

void testOptions() {
	// Through the Mode interface, as the app uses them
	GraphMode graphMode;
	Mode& graph = graphMode;
	check(graph.selectAlgorithm("floyd_warshall"), "graph: Floyd-Warshall");
	check(graph.setOption("query", "A,C"), "query=A,C accepted");
	check(!graph.setOption("query", "A-C"), "query needs a comma");
	check(!graph.setOption("query", "A,"), "query needs two nodes");
	check(!graph.setOption("colour", "A,C"), "unknown options refused");
	check(graph.setOption("quiz", "on") && graph.setOption("quiz", "off"), "graph: quiz on and off");
	check(!graph.setOption("quiz", "maybe"), "quiz takes on or off");

	SortMode sortMode;
	Mode& sort = sortMode;
	check(sort.selectView("race") && sort.selectView("benchmark") && sort.selectView("animation"),
	      "sort: all three views");
	check(!sort.selectView("chart"), "sort: unknown view refused");
	GridMode gridMode;
	Mode& grid = gridMode;
	check(grid.selectView("race") && grid.selectView("animation"), "grid: both views");
}

// Quiz mode holds playback before each step that has a question; the step log covers the run
void testQuizAndStepLog() {
	SortMode sortMode;
	Mode& sort = sortMode;
	check(sort.selectAlgorithm("insertion") && sort.setOption("quiz", "on"), "sort: quiz on");
	sort.seek(12);
	std::size_t held = sort.step();
	sort.update(1.0); // not playing: nothing moves
	check(sort.step() == held, "quiz: the step stays where it was");

	check(sort.setOption("quiz", "off"), "sort: quiz off");
	sort.seek(7);
	std::string log = sort.stepLog(40);
	check(sort.step() == 7, "step log: back at the step shown");
	check(log.starts_with("Insertion sort\n"), "step log: the algorithm's name first");
	check(std::ranges::count(log, '\n') == 1 + 41 + 1,
	      "step log: a line per step, steps 0 to 40, and the end");
	check(log.contains("(stopped after 40 steps"), "step log: says where it stopped");
	check(log.contains("Compare a["), "step log: captions in words");

	GridMode gridMode;
	Mode& grid = gridMode;
	check(grid.selectAlgorithm("bfs"), "grid: BFS");
	std::string whole = grid.stepLog(1'000'000);
	check(whole.contains("(the run ends after"), "step log: a whole run");
	check(grid.exportName() == "bfs", "export name: the algorithm id");
}

} // namespace

int main() {
	testSortCaptions();
	testGridCaptions();
	testGraphCaptions();
	testOptions();
	testQuizAndStepLog();
	return test::report("gui_logic_test");
}
