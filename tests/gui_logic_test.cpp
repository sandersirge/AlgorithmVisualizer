// The tabs' logic that needs no window: every step of every algorithm gets a caption in words, the
// path query option is read correctly, and seeking lands where it should. (The drawing itself is
// checked by gui_smoke.py, which takes screenshots.)
#include "check.hpp"
#include "core/graph_algorithms.hpp"
#include "core/paths.hpp"
#include "core/settings.hpp"
#include "core/sorts.hpp"
#include "gui/graph_mode.hpp"
#include "gui/grid_mode.hpp"
#include "gui/sort_mode.hpp"
#include "gui/sound.hpp"
#include "gui/structures_mode.hpp"

#include <algorithm>
#include <cmath>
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
	for (const PathAlgorithm& algorithm : gridAlgorithms()) {
		checkCaptions(mode, "grid", algorithm.id);
	}
	// The extras and the heuristic options say what happens in words
	Mode& grid = mode;
	auto log = [&](std::string_view id) {
		check(grid.selectAlgorithm(id), std::format("grid: {} selectable", id));
		return grid.stepLog(1'000'000);
	};
	std::string text = log("grid_kruskal");
	check(text.contains("joins the tree") && text.contains("Drop edge") && text.contains("Spanning"),
	      "grid kruskal: edges and the result in words");
	check(log("grid_components").contains("belongs to component 1"), "grid components: in words");
	check(log("dead_end_filling").contains("Fill the dead end"), "grid dead-end filling: in words");
	check(log("wall_follower_right").contains("The agent moves to"), "grid wall follower: in words");
	check(log("theta_star").contains("Straight line to"), "grid theta*: shortcuts in words");
	check(grid.setOption("heuristic", "manhattan") && grid.setOption("weight", "3.5") &&
	          !grid.setOption("heuristic", "nope") && !grid.setOption("weight", "6") &&
	          !grid.setOption("weight", "x"),
	      "grid: heuristic and weight options");
	check(log("weighted_astar").contains("f = g + 3.5 h"), "grid weighted A*: the weight in the numbers");
	Settings saved;
	grid.saveSettings(saved);
	check(saved.getString("grid.heuristic", "") == "manhattan" &&
	          saved.getDouble("grid.weight", 0, 0, 9) == 3.5,
	      "grid: heuristic and weight saved");
	GridMode loaded;
	loaded.loadSettings(saved);
	Settings again;
	loaded.saveSettings(again);
	check(again.getString("grid.heuristic", "") == "manhattan" &&
	          again.getDouble("grid.weight", 0, 0, 9) == 3.5,
	      "grid: heuristic and weight loaded");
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

// The generic events (a node joins a group, an edge gets the Tree mark, ...) are worded per algorithm
void testGraphWording() {
	GraphMode graphMode;
	Mode& mode = graphMode;
	// The preset first: selecting an algorithm may switch Directed (as from the command line)
	auto log = [&](std::string_view id, int preset) {
		check(mode.selectPreset(preset) && mode.selectAlgorithm(id), std::format("graph: {} selectable", id));
		return mode.stepLog(1'000'000);
	};
	auto has = [](const std::string& text, std::string_view id,
	              std::initializer_list<std::string_view> words) {
		for (std::string_view word : words) {
			check(text.contains(word), std::format("graph {}: says \"{}\"", id, word));
		}
	};
	auto hasNot = [](const std::string& text, std::string_view id, std::string_view words) {
		check(!text.contains(words), std::format("graph {}: does not say \"{}\"", id, words));
	};
	constexpr int RANDOM = 0;
	constexpr int BIPARTITE = 7;
	constexpr int EULER = 8;
	check(presetName(ALL_PRESETS[EULER]).starts_with("Euler"), "graph: the Euler preset is number 8");

	std::string text = log("kosaraju", RANDOM);
	has(text, "kosaraju", {"belongs to component 1", "backwards"});
	hasNot(text, "kosaraju", "joins the component of");
	text = log("articulation", RANDOM);
	has(text, "articulation", {"Go down edge", "bridge"});
	hasNot(text, "articulation", "joins the tree");
	hasNot(text, "articulation", "Path goes through");
	text = log("hierholzer", EULER);
	has(text, "hierholzer", {"Walk along edge", "goes into the tour", "Euler circuit:"});
	text = log("hierholzer", RANDOM);
	has(text, "hierholzer", {"has an odd degree"});
	text = log("greedy_colouring", RANDOM);
	has(text, "greedy_colouring", {"gets colour 1", "gets colour 2", "Done with edge"});
	hasNot(text, "greedy_colouring", "is released");
	has(log("dsatur", RANDOM), "dsatur", {"gets colour 1"});
	text = log("bipartite", RANDOM);
	has(text, "bipartite", {"goes on side 1", "goes on side 2", "is on the odd cycle", "Not bipartite"});
	hasNot(text, "bipartite", "Path goes through");
	hasNot(log("bipartite", BIPARTITE), "bipartite", "odd cycle");
	has(log("tsp_2opt", RANDOM), "tsp_2opt", {"is on the tour"});
	has(log("tsp_nearest", RANDOM), "tsp_nearest", {"is on the tour"});

	// Directed and undirected algorithms switch the Directed setting (the graph stays)
	Settings settings;
	check(mode.selectPreset(RANDOM) && mode.selectAlgorithm("dinic"), "graph: Dinic");
	mode.saveSettings(settings);
	check(settings.getBool("graph.directed", false), "graph: Dinic switches Directed on");
	text = mode.stepLog(1'000'000);
	has(text, "dinic", {"is on the source side"});
	check(mode.selectAlgorithm("hopcroft_karp"), "graph: Hopcroft-Karp");
	mode.saveSettings(settings);
	check(!settings.getBool("graph.directed", true), "graph: Hopcroft-Karp switches Directed off");
	check(mode.selectAlgorithm("dijkstra"), "graph: Dijkstra");
	mode.saveSettings(settings);
	check(!settings.getBool("graph.directed", true), "graph: a path search leaves Directed as it is");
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
	// Bigger graphs: names past Z, zoom, the layout, an edge list from a file
	check(graph.setOption("query", "AA,b"), "query takes names past Z, in any case");
	check(!graph.setOption("query", "A,1"), "query takes names, not numbers");
	check(graph.setOption("zoom", "2") && !graph.setOption("zoom", "100") && !graph.setOption("zoom", "x"),
	      "zoom: a factor from 0.25 to 12");
	check(graph.setOption("layout", "on") && !graph.setOption("layout", "maybe"), "layout=on");
	check(!graph.setOption("import", "no such file.txt"), "import: a missing file is refused");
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

// The sorting tab's sound: pitch, tone length, which events sound, the throttle and the finish sweep
// (the same cases as web/src/app/sorting/sound.spec.ts)
void testSound() {
	auto near = [](double a, double b) { return std::abs(a - b) < 1e-6; };
	check(near(sound::pitch(0.0), 120.0) && near(sound::pitch(1.0), 1200.0), "sound: pitch range");
	check(std::abs(sound::pitch(0.5) - 379.4733) < 1e-3, "sound: log scale (middle = geometric mean)");
	check(near(sound::pitch(-1.0), 120.0) && near(sound::pitch(2.0), 1200.0), "sound: pitch clamped");
	check(near(sound::toneSeconds(4), 0.1) && near(sound::toneSeconds(20), 0.05) &&
	          near(sound::toneSeconds(1000), 0.03),
	      "sound: tones get shorter at fast playback");
	check(near(sound::envelope(0.0, 0.1), 0.0) && near(sound::envelope(sound::ATTACK, 0.1), 1.0) &&
	          near(sound::envelope(0.1, 0.1), 0.0) && sound::envelope(0.05, 0.1) < 1.0,
	      "sound: envelope fades in and out");

	SortState state = SortState::initial({10, 20, 30});
	Event compare{.type = EventType::Compare, .a = 1, .b = 2};
	Event set{.type = EventType::Set, .a = 0, .value = 30};
	Event count{.type = EventType::CountSet, .a = 3, .value = 1};
	Event marker{.type = EventType::MarkSorted, .a = 2};
	check(near(sound::toneFraction(compare, state, 10, 30).value_or(-1), 0.5), "sound: compare -> its value");
	check(near(sound::toneFraction(set, state, 10, 30).value_or(-1), 1.0),
	      "sound: write -> the value written");
	check(near(sound::toneFraction(count, state, 10, 30).value_or(-1),
	           3.0 / static_cast<double>(state.counts.size() - 1)),
	      "sound: count -> the key");
	check(!sound::toneFraction(marker, state, 10, 30), "sound: markers are silent");
	check(near(sound::toneFraction(compare, state, 5, 5).value_or(-1), 0.5), "sound: equal values -> middle");
	std::vector<Event> applied{compare, set, marker};
	check(near(sound::newestTone(applied, state, 10, 30).value_or(-1), 1.0), "sound: the newest tone wins");
	check(!sound::newestTone(std::span(applied).subspan(2), state, 10, 30), "sound: no tone among markers");

	check(sound::audibleAdvance(5, 6, false, 4, 1.0 / 60), "sound: a step by hand");
	check(!sound::audibleAdvance(5, 9, false, 4, 1.0 / 60), "sound: a jump by hand is silent");
	check(!sound::audibleAdvance(6, 5, true, 4, 1.0 / 60), "sound: stepping back is silent");
	check(!sound::audibleAdvance(5, 5, true, 4, 1.0 / 60), "sound: no step, no tone");
	check(sound::audibleAdvance(0, 12, true, 600, 1.0 / 60), "sound: fast playback");
	check(!sound::audibleAdvance(0, 100, true, 600, 1.0 / 60), "sound: seeking while playing is silent");

	sound::Throttle throttle;
	int admitted = 0;
	for (int frame = 0; frame < 600; frame++) {
		admitted += throttle.admit(frame / 60.0) ? 1 : 0;
	}
	check(admitted >= 420 && admitted <= 460,
	      std::format("sound: about 45 tones/s at 60 frames/s ({})", admitted / 10));

	std::vector<int> sorted(100);
	for (int i = 0; i < 100; i++) {
		sorted[static_cast<size_t>(i)] = i;
	}
	std::vector<double> sweep = sound::sweep(sorted, 0, 99);
	check(sweep.size() == sound::SWEEP_TONES && near(sweep.front(), 0.0) && near(sweep.back(), 1.0) &&
	          std::ranges::is_sorted(sweep),
	      "sound: the finish sweep rises over the sorted values");
	check(sound::sweep(std::vector<int>{1, 2, 3}, 1, 3).size() == 3, "sound: short arrays: one tone each");

	// Opens the audio device (or finds none, as on a headless CI machine): never fails, at most silent
	ToneSynth synth;
	synth.play(440.0, 0.03, 1);
	synth.play(sound::pitch(0.2), 0.03, 1);
	check(true, "sound: the synthesizer plays or stays silent");

	SortMode mode;
	check(mode.setOption("sound", "on") && mode.setOption("sound", "off"), "sort: sound on and off");
	check(!mode.setOption("sound", "loud"), "sort: sound takes on or off");
	check(mode.setOption("quiz", "on"), "sort: the other options still work");
}

// The data structures tab: a caption at every step of every structure, typed operations, the options
void testStructures() {
	StructuresMode structures;
	for (const DataStructure& structure : dataStructures()) {
		checkCaptions(structures, "structures", structure.id);
		check(structures.exportName() == structure.id,
		      std::format("structures {}: export name", structure.id));
	}
	check(!structures.selectAlgorithm("no-such-structure"), "structures: unknown id refused");

	Mode& mode = structures;
	check(mode.selectAlgorithm("avl") && mode.setOption("ops", "insert 1 2 3"),
	      "structures: typed operations");
	check(structures.operations().size() == 3, "structures: three typed inserts");
	std::string log = mode.stepLog(1'000'000);
	check(log.starts_with("AVL tree\n"), "structures step log: the name first");
	check(log.contains("Rotate left at 1"), "structures step log: 1 2 3 rotates left at 1");
	check(log.contains("Operation 3 of 3: insert 3"), "structures step log: the operations by number");
	check(!mode.setOption("ops", "insert x"), "structures: a typing error is refused");
	check(structures.operations().size() == 3, "structures: a refused list keeps the old one");
	// Typed operations carry over to a structure that takes them
	check(mode.selectAlgorithm("red_black") && structures.operations().size() == 3,
	      "structures: typed operations kept for another search tree");
	check(mode.selectAlgorithm("union_find") && structures.operations().size() > 3,
	      "structures: union-find falls back to random operations");
	check(mode.setOption("size", "6") && mode.setOption("seed", "42"), "structures: size and seed");
	check(!mode.setOption("size", "many"), "structures: size takes a number");
	check(mode.setOption("quiz", "on") && mode.setOption("quiz", "off"), "structures: quiz on and off");
	check(mode.selectAlgorithm("hash_probing") && mode.setOption("ops", "insert 1 8 15, delete 8, find 15"),
	      "structures: probing operations");
	std::string probing = mode.stepLog(1'000'000);
	check(probing.contains("slot[2] = tombstone"), "structures: a delete leaves a tombstone");
	check(probing.contains("a tombstone, go on"), "structures: a find probes past the tombstone");
}

} // namespace

int main() {
	testSortCaptions();
	testGridCaptions();
	testGraphCaptions();
	testGraphWording();
	testOptions();
	testQuizAndStepLog();
	testSound();
	testStructures();
	return test::report("gui_logic_test");
}
