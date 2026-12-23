// The tabs' logic that needs no window: every step of every algorithm gets a caption in words, the
// path query option is read correctly, and seeking lands where it should. (The drawing itself is
// checked by gui_smoke.py, which takes screenshots.)
#include "check.hpp"
#include "core/graph_algorithms.hpp"
#include "core/mazes.hpp"
#include "core/paths.hpp"
#include "core/scenario.hpp"
#include "core/settings.hpp"
#include "core/sorts.hpp"
#include "core/structures.hpp"
#include "core/timeline.hpp"
#include "gui/context_menu.hpp"
#include "gui/graph_mode.hpp"
#include "gui/grid_mode.hpp"
#include "gui/panel_layout.hpp"
#include "gui/playback.hpp"
#include "gui/search.hpp"
#include "gui/sections.hpp"
#include "gui/sort_mode.hpp"
#include "gui/sound.hpp"
#include "gui/status_bar.hpp"
#include "gui/structures_mode.hpp"
#include "gui/theme.hpp"
#include "gui/toolbar.hpp"
#include "gui/tour.hpp"
#include "gui/ui.hpp"

#include <algorithm>
#include <cmath>
#include <format>
#include <iterator>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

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

// Save and load scenarios: each tab gives its input as a scenario, and loading the saved JSON or code
// into a fresh tab gives the same scenario again (one undo step where the tab has undo)
void testScenarios() {
	SortMode sort;
	GridMode grid;
	GraphMode graph;
	StructuresMode structures;
	Mode* modes[] = {&sort, &grid, &graph, &structures};
	const char* algorithms[] = {"heap", "dijkstra", "kruskal", "binary_heap"};
	for (std::size_t i = 0; i < std::size(modes); i++) {
		Mode& mode = *modes[i];
		check(mode.selectAlgorithm(algorithms[i]), std::format("scenario {}: algorithm", algorithms[i]));
		mode.seek(5);
		std::optional<Scenario> saved = mode.scenario();
		if (!check(saved.has_value(), std::format("scenario {}: the tab has one", algorithms[i]))) {
			continue;
		}
		check(saved->tab() == ALL_SCENARIO_TABS[i] && saved->algorithm == algorithms[i] && saved->step == 5,
		      std::format("scenario {}: tab, algorithm and step", algorithms[i]));
		for (const std::string& text : {scenarioJson(*saved), scenarioCode(*saved)}) {
			ScenarioRead read = readScenario(text);
			std::vector<std::string> notes;
			check(read.scenario && mode.loadScenario(*read.scenario, notes).empty() && notes.empty(),
			      std::format("scenario {}: loads", algorithms[i]));
			check(mode.scenario() == saved,
			      std::format("scenario {}: the same after loading", algorithms[i]));
		}
	}

	// Another tab's scenario is refused; an unknown algorithm keeps the tab's with a note
	std::vector<std::string> notes;
	check(!sort.loadScenario(*graph.scenario(), notes).empty(),
	      "scenario: a graph scenario is not for sorting");
	Scenario values{"no_such_sort", 3, SortInput{{5, 1, 4, 2, 3}, false}};
	check(sort.loadScenario(values, notes).empty() && notes.size() == 1 && notes[0].contains("no_such_sort"),
	      "scenario: an unknown algorithm is noted");
	check(sort.scenario()->algorithm == "heap" && sort.scenario()->step == 3 &&
	          std::get<SortInput>(sort.scenario()->input).values == std::vector<int>{5, 1, 4, 2, 3},
	      "scenario: the sorting tab runs the loaded numbers");

	// Loading a grid or graph is one undo step
	auto undo = [](Mode& mode) {
		sf::Event::KeyPressed key{};
		key.code = sf::Keyboard::Key::Z;
		key.control = true;
		mode.keyPressed(key);
	};
	Grid before = std::get<GridInput>(grid.scenario()->input).grid;
	Grid small(9, 7);
	generateMaze(small, MazeKind::RandomWalls, 3);
	check(grid.loadScenario(Scenario{"bfs", 0, GridInput{small, Heuristic::Default, 20}}, notes).empty(),
	      "scenario: a grid loads");
	check(std::get<GridInput>(grid.scenario()->input).grid == small, "scenario: the grid is the loaded one");
	undo(grid);
	check(std::get<GridInput>(grid.scenario()->input).grid == before,
	      "scenario: undo gives the old grid back");
	Graph oldGraph = std::get<GraphInput>(graph.scenario()->input).graph;
	Graph tiny = makeGraph(GraphPreset::Random, 5, false, 8);
	notes.clear();
	check(graph.loadScenario(Scenario{"dijkstra", 0, GraphInput{tiny}}, notes).empty() && notes.empty(),
	      "scenario: a graph loads");
	check(std::get<GraphInput>(graph.scenario()->input).graph == tiny,
	      "scenario: the graph is the loaded one");
	undo(graph);
	check(std::get<GraphInput>(graph.scenario()->input).graph == oldGraph,
	      "scenario: undo gives the old graph back");
	// An algorithm for directed graphs switches Directed on, with a note
	check(graph.loadScenario(Scenario{"topological", 0, GraphInput{tiny}}, notes).empty() &&
	          notes.size() == 1 && std::get<GraphInput>(graph.scenario()->input).graph.directed(),
	      "scenario: a directed algorithm makes the graph directed");
}

} // namespace

// The theme tables (gui/theme.hpp): text contrast (WCAG AA, 4.5:1) in every look and palette, the
// colour-blind palette's marks apart under simulated dichromacy, patterns per mark, and the settings
// (the same checks as web/src/app/shared/theme.spec.ts)
void testTheme() {
	using theme::Colors;
	using theme::Look;
	using theme::Palette;
	using Role = sf::Color Colors::*;
	const std::pair<Role, Role> textPairs[] = {
	    {&Colors::text, &Colors::canvas},
	    {&Colors::muted, &Colors::canvas},
	    {&Colors::text, &Colors::background},
	    {&Colors::edgeText, &Colors::canvas},
	    {&Colors::text, &Colors::captionBg},
	    {&Colors::uiText, &Colors::panel},
	    {&Colors::uiMuted, &Colors::panel},
	    {&Colors::paragraph, &Colors::panel},
	    {&Colors::accent, &Colors::panel},
	    {&Colors::warning, &Colors::panel},
	    {&Colors::success, &Colors::panel},
	    {&Colors::codeText, &Colors::panel},
	    {&Colors::lineNumber, &Colors::panel},
	    {&Colors::uiText, &Colors::panel2},
	    {&Colors::uiMuted, &Colors::panel2},
	    {&Colors::uiText, &Colors::frame},
	    {&Colors::uiText, &Colors::frameHover},
	    {&Colors::uiText, &Colors::button},
	    {&Colors::uiMuted, &Colors::button},
	    {&Colors::uiText, &Colors::header},
	    {&Colors::uiText, &Colors::popup},
	    {&Colors::uiMuted, &Colors::popup},
	    {&Colors::uiText, &Colors::accentDim},
	    {&Colors::uiText, &Colors::tabSelected},
	    {&Colors::uiText, &Colors::danger},
	    {&Colors::codeText, &Colors::panel2},
	    {&Colors::lineNumber, &Colors::panel2},
	    {&Colors::muted, &Colors::lane},
	    {&Colors::text, &Colors::lane},
	    {&Colors::uiText, &Colors::shell},
	    {&Colors::uiMuted, &Colors::shell},
	    // The cards, the second accent, the status bar and the drawing area's vignette edge
	    {&Colors::uiText, &Colors::card},
	    {&Colors::uiMuted, &Colors::card},
	    {&Colors::paragraph, &Colors::card},
	    {&Colors::accent, &Colors::card},
	    {&Colors::codeText, &Colors::card},
	    {&Colors::lineNumber, &Colors::card},
	    {&Colors::warning, &Colors::card},
	    {&Colors::success, &Colors::card},
	    {&Colors::accent2, &Colors::panel},
	    {&Colors::accent2, &Colors::card},
	    {&Colors::accent2, &Colors::statusBar},
	    {&Colors::uiText, &Colors::statusBar},
	    {&Colors::uiMuted, &Colors::statusBar},
	    {&Colors::accent, &Colors::statusBar},
	    {&Colors::warning, &Colors::statusBar},
	    {&Colors::success, &Colors::statusBar},
	    {&Colors::text, &Colors::canvasEdge},
	    {&Colors::muted, &Colors::canvasEdge},
	};
	// Edges and focus rings that must be seen (WCAG non-text contrast, 3:1)
	const std::pair<Role, Role> edgePairs[] = {
	    {&Colors::borderStrong, &Colors::panel},     {&Colors::borderStrong, &Colors::card},
	    {&Colors::borderStrong, &Colors::statusBar}, {&Colors::accent, &Colors::panel},
	    {&Colors::accent, &Colors::frame},
	};
	const Role marks[] = {&Colors::bar,       &Colors::barDimmed, &Colors::compare,  &Colors::swap,
	                      &Colors::write,     &Colors::pivot,     &Colors::sorted,   &Colors::aux,
	                      &Colors::cellOpen,  &Colors::cellHeavy, &Colors::frontier, &Colors::visited,
	                      &Colors::frontierB, &Colors::visitedB,  &Colors::scanned,  &Colors::path,
	                      &Colors::start,     &Colors::goal,      &Colors::node,     &Colors::redNode,
	                      &Colors::blackNode, &Colors::rejected,  &Colors::gold};
	// Marks shown together
	const std::pair<const char*, std::vector<Role>> groups[] = {
	    {"sorting",
	     {&Colors::bar, &Colors::barDimmed, &Colors::compare, &Colors::swap, &Colors::write, &Colors::pivot,
	      &Colors::sorted}},
	    {"grid",
	     {&Colors::cellOpen, &Colors::frontier, &Colors::visited, &Colors::frontierB, &Colors::visitedB,
	      &Colors::path, &Colors::start, &Colors::goal}},
	    {"grid scans",
	     {&Colors::cellOpen, &Colors::frontier, &Colors::visited, &Colors::scanned, &Colors::path,
	      &Colors::start, &Colors::goal}},
	    {"graph edges",
	     {&Colors::edge, &Colors::frontier, &Colors::sorted, &Colors::rejected, &Colors::goal, &Colors::path,
	      &Colors::visited, &Colors::write}},
	    {"structures",
	     {&Colors::node, &Colors::compare, &Colors::sorted, &Colors::frontier, &Colors::pivot, &Colors::write,
	      &Colors::redNode}},
	};
	const theme::Vision visions[] = {theme::Vision::Normal, theme::Vision::Protanopia,
	                                 theme::Vision::Deuteranopia, theme::Vision::Tritanopia};
	// The smallest CIEDE2000 distance between two marks of a group, over the visions
	auto closest = [&](const Colors& t, const std::vector<Role>& group) {
		double least = 1e9;
		for (theme::Vision vision : visions) {
			for (std::size_t i = 0; i < group.size(); i++) {
				for (std::size_t j = i + 1; j < group.size(); j++) {
					least = std::min(least, theme::deltaE2000(theme::simulate(t.*group[i], vision),
					                                          theme::simulate(t.*group[j], vision)));
				}
			}
		}
		return least;
	};

	for (Look look : {Look::Dark, Look::Light}) {
		for (Palette palette : {Palette::Standard, Palette::ColourBlind}) {
			const Colors& t = theme::table(look, palette);
			std::string name = std::format("{} {}", theme::lookId(look), theme::paletteId(palette));
			for (auto [text, background] : textPairs) {
				test::check(theme::contrast(t.*text, t.*background) >= 4.5,
				            std::format("{}: a text pair is below 4.5:1 ({:.2f})", name,
				                        theme::contrast(t.*text, t.*background)));
			}
			for (auto [edge, background] : edgePairs) {
				test::check(theme::contrast(t.*edge, t.*background) >= 3.0,
				            std::format("{}: an edge is below 3:1 ({:.2f})", name,
				                        theme::contrast(t.*edge, t.*background)));
			}
			// The card stands out from the panel, and the stage's vignette edge from the canvas, but
			// only just (a surface, not a frame)
			test::check(t.card != t.panel && theme::contrast(t.card, t.panel) < 1.25,
			            name + ": the card surface is a slight step from the panel");
			test::check(t.canvasEdge != t.canvas && theme::contrast(t.canvasEdge, t.canvas) < 1.25,
			            name + ": the vignette is soft");
			for (Role mark : marks) {
				test::check(theme::contrast(theme::readable(t.*mark, t.panel), t.panel) >= 4.5,
				            name + ": a mark colour as text on the panel");
				test::check(theme::contrast(theme::textOn(t.*mark), t.*mark) >= 4.5,
				            name + ": a label on a mark");
			}
			for (const auto& [group, roles] : groups) {
				double least = closest(t, roles);
				if (palette == Palette::ColourBlind) {
					test::check(least >= 10.0, std::format("{} {}: marks only {:.1f} apart under simulated "
					                                       "colour blindness",
					                                       name, group, least));
					// The reason for the palette: the standard one does worse
					test::check(least > closest(theme::table(look, Palette::Standard), roles),
					            name + " " + group + ": not better than the standard palette");
				}
			}
		}
	}
	// CIEDE2000 against an independent implementation (checked with Sharma's reference pairs)
	test::check(std::abs(theme::deltaE2000(sf::Color::Red, sf::Color::Green) - 86.6082) < 0.01,
	            "deltaE2000(red, green)");
	test::check(std::abs(theme::deltaE2000({240, 200, 70}, {245, 150, 60}) - 19.9711) < 0.01,
	            "deltaE2000(compare, write)");
	test::check(theme::deltaE2000({51, 102, 153}, {51, 102, 153}) == 0.0,
	            "deltaE2000 of a colour with itself");
	for (std::uint8_t g : {0, 64, 128, 200, 255}) {
		for (theme::Vision vision : visions) {
			test::check(theme::deltaE2000(theme::simulate({g, g, g}, vision), {g, g, g}) < 2.0,
			            "a grey stays grey under simulated colour blindness");
		}
	}
	test::check(theme::readable({250, 215, 80}, sf::Color::White) != sf::Color{250, 215, 80} &&
	                theme::contrast(theme::readable({250, 215, 80}, sf::Color::White), sf::Color::White) >=
	                    4.5,
	            "readable() darkens yellow on white");

	// Patterns: none while off; on, the marks of each group differ in pattern too
	for (Palette palette : {Palette::Standard, Palette::ColourBlind}) {
		theme::set(Look::Dark, palette);
		theme::setPatterns(false);
		test::check(theme::patternOf(theme::COMPARE) == theme::Pattern::None, "no pattern with patterns off");
		test::check(theme::strokeOf(theme::FRONTIER) == theme::Stroke::Solid,
		            "solid edges with patterns off");
		theme::setPatterns(true);
		for (const auto& [group, roles] : groups) {
			std::vector<theme::Pattern> seen;
			for (Role role : roles) {
				theme::Pattern p = theme::patternOf(theme::colors().*role);
				if (p != theme::Pattern::None) {
					test::check(std::ranges::find(seen, p) == seen.end(),
					            std::string(group) + ": two marks with the same pattern");
					seen.push_back(p);
				}
			}
		}
		test::check(theme::strokeOf(theme::FRONTIER) == theme::Stroke::Dashed, "candidate edges dashed");
		test::check(theme::strokeOf(theme::colors().rejected) == theme::Stroke::Dotted,
		            "rejected edges dotted");
		test::check(theme::strokeOf(theme::SORTED) == theme::Stroke::Solid, "tree edges solid");
	}

	// Settings: a round trip, defaults for missing or bad values, the screenshot options
	theme::set(Look::Light, Palette::ColourBlind);
	theme::setPatterns(true);
	theme::setTextSize(125);
	Settings saved;
	theme::saveSettings(saved);
	test::check(saved.getString("app.theme", "") == "light" &&
	                saved.getString("app.palette", "") == "colour-blind" &&
	                saved.getBool("app.patterns", false) && saved.getInt("app.text_size", 0, 0, 1000) == 125,
	            "theme settings saved");
	theme::loadSettings(Settings{});
	test::check(theme::look() == Look::Dark && theme::palette() == Palette::Standard && !theme::patterns() &&
	                theme::textSize() == 100,
	            "no settings: the defaults");
	test::check(theme::colors().compare == theme::table(Look::Dark, Palette::Standard).compare,
	            "the active table follows the settings");
	theme::loadSettings(saved);
	test::check(theme::look() == Look::Light && theme::palette() == Palette::ColourBlind &&
	                theme::patterns() && theme::textSize() == 125,
	            "theme settings loaded back");
	test::check(theme::COMPARE == theme::table(Look::Light, Palette::ColourBlind).compare,
	            "theme::COMPARE follows the active table");
	Settings bad = Settings::parse("app.theme = purple\napp.palette = x\napp.text_size = abc\n");
	theme::loadSettings(bad);
	test::check(theme::look() == Look::Dark && theme::palette() == Palette::Standard &&
	                theme::textSize() == 100,
	            "bad theme settings: the defaults");
	test::check(theme::setOption("theme", "light") && theme::look() == Look::Light, "--option theme=light");
	test::check(theme::setOption("palette", "colour-blind") && theme::palette() == Palette::ColourBlind,
	            "--option palette=colour-blind");
	test::check(theme::setOption("patterns", "on") && theme::patterns(), "--option patterns=on");
	test::check(theme::setOption("text_size", "150") && theme::textSize() == 150, "--option text_size=150");
	test::check(!theme::setOption("theme", "blue") && !theme::setOption("text_size", "110") &&
	                !theme::setOption("patterns", "yes"),
	            "bad --option values are refused");
	test::check(theme::isOption("palette") && !theme::isOption("speed"), "theme options are told apart");
	theme::loadSettings(Settings{}); // the other tests expect the defaults
}

// The side panels' widths, drag, fit and motion (web/src/app/shared/panel-layout.spec.ts checks the same)
void testPanelLayout() {
	using namespace panel_layout;
	auto approx = [](float a, float b) { return std::abs(a - b) < 1e-3f; };
	check(clampWidth(Side::Left, 100.f) == 240.f && clampWidth(Side::Left, 900.f) == 520.f &&
	          clampWidth(Side::Left, 300.f) == 300.f && clampWidth(Side::Right, 100.f) == 300.f &&
	          clampWidth(Side::Right, 900.f) == 640.f,
	      "panel widths are kept to their limits");
	check(room(Side::Left, 420.f, 1500.f) == 480.f && room(Side::Left, 420.f, 1000.f) == 240.f &&
	          room(Side::Left, 420.f, 3000.f) == 520.f && room(Side::Right, 330.f, 1500.f) == 570.f,
	      "a panel leaves the drawing area 40% of the window");

	Drag wider = drag(Side::Left, 400.f, 330.f, 420.f, 1500.f);
	Drag capped = drag(Side::Left, 600.f, 330.f, 420.f, 1500.f);
	Drag atMinimum = drag(Side::Left, 200.f, 330.f, 420.f, 1500.f);
	Drag shut = drag(Side::Left, 150.f, 330.f, 420.f, 1500.f);
	check(wider.open && wider.width == 400.f && capped.open && capped.width == 480.f && atMinimum.open &&
	          atMinimum.width == 240.f,
	      "dragging the edge resizes within the limits");
	check(!shut.open && shut.width == 330.f, "dragged 80 px below the minimum the panel snaps shut");
	Drag strip = drag(Side::Left, COLLAPSED + 50.f, 330.f, 420.f, 1500.f);
	Drag pulled = drag(Side::Right, 230.f, 420.f, 330.f, 1500.f);
	check(!strip.open && !drag(Side::Right, 210.f, 420.f, 330.f, 1500.f).open && pulled.open &&
	          pulled.width == 300.f,
	      "a collapsed strip pulled far enough opens at the minimum");

	check(fit(330.f, 420.f, 1500.f) == 1.f && approx(fit(330.f, 420.f, 1000.f), 0.8f) &&
	          fit(0.f, 0.f, 0.f) == 1.f,
	      "the panels shrink together in a narrow window");

	check(easeOut(0.f) == 0.f && easeOut(1.f) == 1.f && easeOut(2.f) == 1.f && easeOut(0.5f) == 0.875f,
	      "ease-out curve");
	Tween closing(330.f);
	closing.retarget(COLLAPSED);
	bool monotonic = true;
	float last = closing.value();
	int frames = 0;
	while (closing.step(1.f / 60.f) && frames < 100) {
		monotonic = monotonic && closing.value() < last && closing.value() >= COLLAPSED;
		last = closing.value();
		frames++;
	}
	check(monotonic && closing.value() == COLLAPSED && !closing.moving() && frames + 1 == 11,
	      "closing eases down to the strip in 180 ms, never past it");
	Tween half(330.f);
	half.retarget(COLLAPSED);
	half.step(DURATION / 2.f);
	check(approx(half.value(), 95.5f), "halfway through, ease-out has gone 87.5% of the way");
	half.retarget(330.f);
	bool below = true;
	for (int i = 0; i < 30; i++) {
		half.step(1.f / 144.f);
		below = below && half.value() <= 330.f;
	}
	check(below && half.value() == 330.f, "turned around mid-way, it eases back without overshooting");
	Tween still(240.f);
	still.retarget(400.f);
	check(still.step(0.f) && still.value() == 240.f && !still.step(10.f) && still.value() == 400.f,
	      "no time, no motion; a long frame lands on the target");
	still.jump(500.f);
	check(still.value() == 500.f && !still.moving(), "jump: no motion");

	State defaults = load(Settings{});
	check(defaults == State{} && defaults.leftWidth == 330.f && defaults.rightWidth == 420.f &&
	          defaults.leftOpen && defaults.rightOpen && !defaults.reducedMotion,
	      "no settings: the default layout");
	State custom{400.f, 500.f, false, true, true};
	Settings saved;
	save(custom, saved);
	check(load(Settings::parse(saved.serialize())) == custom && saved.get("layout.left_width") == "400" &&
	          saved.get("layout.left_open") == "false" && saved.get("app.reduced_motion") == "true",
	      "the layout settings round trip");
	State bad = load(Settings::parse("layout.left_width = abc\nlayout.right_width = 9999\n"
	                                 "layout.left_open = maybe\napp.right_panel = false\n"));
	check(bad.leftWidth == 330.f && bad.rightWidth == 640.f && bad.leftOpen && !bad.rightOpen,
	      "bad layout settings: defaults and limits; the old app.right_panel key is read");
	State switches =
	    load(Settings::parse("layout.left_open = off\nlayout.right_open = 0\napp.left_panel = true\n"));
	check(!switches.leftOpen && !switches.rightOpen, "layout switches read on/off and 1/0; the new key wins");

	State options;
	check(setOption(options, "layout.left_open", "off") && !options.leftOpen &&
	          setOption(options, "layout.right_width", "500") && options.rightWidth == 500.f &&
	          setOption(options, "layout.left_width", "100") && options.leftWidth == 240.f &&
	          setOption(options, "reduced_motion", "on") && options.reducedMotion,
	      "--option layout.left_open=off, layout.right_width=500, reduced_motion=on");
	check(!setOption(options, "layout.left_width", "wide") &&
	          !setOption(options, "layout.right_open", "yes") && isOption("layout.right_open") &&
	          !isOption("speed") && !isOption("theme"),
	      "bad layout options are refused, others told apart");
}

// Focus mode: both panels gone, the kept layout untouched, and what [, ] and Escape do in it
void testFocus() {
	using namespace panel_layout;
	const State before{400.f, 500.f, true, false, false};
	State state = before;
	bool focus = true;
	check(shown(state, Side::Left, focus) == 0.f && shown(state, Side::Right, focus) == 0.f,
	      "focus mode: no panels and no strips");
	check(shown(state, Side::Left, false) == 400.f && shown(state, Side::Right, false) == COLLAPSED,
	      "leaving focus mode: the panels as they were");
	Settings saved;
	save(state, saved);
	check(state == before && load(saved) == before && saved.get("layout.left_open") == "true",
	      "focus mode is not in the saved layout");

	panelKey(state, focus, Side::Right);
	check(!focus && state.leftOpen && state.rightOpen, "] in focus mode: leaves it with the panel open");
	focus = true;
	panelKey(state, focus, Side::Left);
	check(!focus && state.leftOpen && state.rightOpen, "[ in focus mode never hides a panel");
	panelKey(state, focus, Side::Left);
	check(!focus && !state.leftOpen && state.rightOpen, "outside focus mode [ hides the panel");

	check(escapeLeaves(true, false, false) && !escapeLeaves(true, true, false) &&
	          !escapeLeaves(true, false, true) && !escapeLeaves(false, false, false),
	      "Escape leaves focus mode after popups and edits had their turn");
}

// The search palette: what is found for a query, the order, the highlighted letters, the recent list and
// the actions. search.spec.ts (web) has the same table.
void testSearch() {
	using namespace search;
	auto ids = [](std::string_view query, std::string_view tab, std::size_t count) {
		std::vector<Entry> all = entries({.tab = tab});
		std::string out;
		for (const Result& r : find(all, query, {}, tab)) {
			if (count-- == 0) {
				break;
			}
			out += (out.empty() ? "" : " ") + all[r.entry].id;
		}
		return out;
	};
	struct Case {
		std::string_view tab, query, first;
	};
	constexpr Case CASES[] = {
	    {"sort", "a*", "grid/astar graph/astar grid/weighted_astar"},
	    {"graph", "a*", "graph/astar grid/astar graph/weighted_astar"},
	    {"sort", "astar", "grid/astar graph/astar"},
	    {"sort", "dstar", "grid/dstar_lite graph/dstar_lite"},
	    {"sort", "D star LITE", "grid/dstar_lite graph/dstar_lite"},
	    {"sort", "theta star", "grid/theta_star"},
	    {"sort", "boruvka", "graph/boruvka grid/grid_boruvka"},
	    {"graph", "Borůvka", "graph/boruvka grid/grid_boruvka"},
	    {"grid", "prim", "grid/grid_prim graph/prim maze/1"},
	    {"sort", "quick 3", "sort/quick3"},
	    {"sort", "3 QUICK", "sort/quick3"},
	    {"grid", "quicksort", "sort/quick sort/quick3 sort/dual_pivot_quick sort/pdq"},
	    {"sort", "sort merge", "sort/merge sort/inplace_merge"},
	    {"sort", "sel", "sort/selection"},
	    {"sort", "bidir dij", "grid/bidijkstra graph/bidijkstra"},
	    {"graph", "dijkstra", "graph/dijkstra grid/dijkstra graph/bidijkstra"},
	    {"sort", "bfs", "grid/bfs graph/bfs grid/bidirectional_bfs"},
	    {"graph", "mst", "graph/prim graph/kruskal graph/boruvka grid/grid_prim"},
	    {"sort", "shortest path", "grid/bfs grid/dfs"},
	    {"graph", "shortest path", "graph/bfs graph/dfs"},
	    {"sort", "max flow", "graph/edmonds_karp graph/dinic"},
	    {"sort", "salesman", "graph/tsp_nearest graph/tsp_2opt"},
	    {"sort", "priority queue", "structures/binary_heap"},
	    {"structures", "heap", "structures/binary_heap sort/heap"},
	    {"sort", "grid a*", "grid/astar grid/weighted_astar"},
	    {"sort", "qsrt", "sort/quick sort/quick3"},
	    {"sort", "eller", "maze/11"},
	    {"sort", "bipartite", "preset/7 graph/bipartite"},
	    {"sort", "race", "action/view_race"},
	    {"sort", "light", "action/theme_light"},
	    {"sort", "fullscreen", "action/focus_on"},
	    {"sort", "tour", "action/tour"},
	    {"sort", "go to", "action/tab_grid action/tab_graph action/tab_structures"},
	    {"sort", "xyzzy", ""},
	};
	for (const Case& c : CASES) {
		std::string got = ids(c.query, c.tab, 1 + static_cast<std::size_t>(std::ranges::count(c.first, ' ')));
		check(got == c.first, std::format("search \"{}\" in {}: {}", c.query, c.tab, got));
	}
	check(listingHash() == 0x81DAF4ACU, std::format("the tables are the web app's: {:x}", listingHash()));

	// Every registered algorithm once per tab, the mazes and the presets
	const std::vector<Entry> all = entries({});
	auto count = [&](Kind kind) {
		return static_cast<std::size_t>(std::ranges::count(all, kind, &Entry::kind));
	};
	std::vector<std::string> names;
	names.reserve(all.size());
	for (const Entry& e : all) {
		names.push_back(e.id);
		// Every algorithm is the first result for its whole name in its tab
		check(e.kind != Kind::Algorithm || ids(e.name, e.tab, 1) == e.id, std::format("found: {}", e.id));
	}
	std::ranges::sort(names);
	check(std::ranges::adjacent_find(names) == names.end(), "entries have different ids");
	auto inGraph =
	    static_cast<std::size_t>(std::ranges::count(pathAlgorithms(), false, &PathAlgorithm::gridOnly));
	check(count(Kind::Algorithm) == sortAlgorithms().size() + gridAlgorithms().size() + inGraph +
	                                    graphAlgorithms().size() + dataStructures().size() &&
	          count(Kind::Maze) == std::size(ALL_MAZES) && count(Kind::Preset) == std::size(ALL_PRESETS),
	      "every registered algorithm is an entry");

	// The matched letters (offsets in bytes)
	auto marks = [&](std::string_view query, std::string_view id) {
		for (const Result& r : find(all, query, {}, "sort")) {
			if (all[r.entry].id == id) {
				return std::pair{r.name, r.detail};
			}
		}
		return std::pair<std::vector<Mark>, std::vector<Mark>>{};
	};
	using Marks = std::vector<Mark>;
	check(marks("quick 3", "sort/quick3").first == Marks{{0, 1}, {6, 5}} &&
	          marks("quicksort", "sort/quick").first == Marks{{0, 5}, {6, 4}} &&
	          marks("dstar", "grid/dstar_lite").first == Marks{{0, 2}} &&
	          marks("flow", "graph/edmonds_karp").first == Marks{{18, 4}} && // an alias too
	          marks("path", "graph/dijkstra").second == Marks{{18, 4}} &&
	          marks("qsrt", "sort/quick").first == Marks{{0, 1}, {6, 1}, {8, 2}} &&
	          marks("bubble exch", "sort/bubble") == std::pair{Marks{{0, 6}}, Marks{{11, 4}}},
	      "the matched letters are marked");
	check(fold("  Bor\u016Fvka\u2013\u017D\u00C1K  D* (Lite)_2") == "boruvka zak d* lite 2" &&
	          fold("\u00D7\u00F7 \u2026").empty(),
	      "case, accents and punctuation are folded");

	// An empty query: the recent algorithms that exist, then the current tab's
	const std::vector<std::string> chosen{"grid/astar", "sort/quick", "grid/gone"};
	std::vector<Result> list = find(all, "  ", chosen, "sort");
	check(list.size() == 1 + sortAlgorithms().size() && all[list[0].entry].id == "grid/astar" &&
	          all[list[1].entry].id == "sort/quick" && all[list[2].entry].id == "sort/bubble" &&
	          list[0].heading == "Recent" && list[1].heading.empty() && list[2].heading == "Sorting" &&
	          list[3].heading.empty(),
	      "an empty query lists the recent algorithms, then the tab's");
	std::vector<std::string> recent;
	for (const char* id : {"a/1", "a/2", "a/3", "a/4", "a/5", "a/6", "a/3"}) {
		remember(recent, id);
	}
	Settings settings;
	saveRecent(recent, settings);
	check(settings.get("search.recent") == "a/3,a/6,a/5,a/4,a/2" && loadRecent(settings) == recent,
	      "five are remembered, newest first");
	settings.set("search.recent", ",x/1,,x/1,x/2,x/3,x/4,x/5,x/6");
	check(loadRecent(settings) == std::vector<std::string>{"x/1", "x/2", "x/3", "x/4", "x/5"},
	      "a bad recent list is cleaned up");

	// The actions that apply
	auto actions = [](const Context& context) {
		std::string out;
		for (const Entry& e : entries(context)) {
			if (e.kind == Kind::Action) {
				out += (out.empty() ? "" : " ") + std::string(e.key_id());
			}
		}
		return out;
	};
	check(actions({}) == "tab_grid tab_graph tab_structures play restart end random view_race view_benchmark "
	                     "theme_light palette_safe motion_off focus_on fold unfold help tour about",
	      std::format("the actions at the start: {}", actions({})));
	std::string graph = actions({.tab = "graph",
	                             .dark = false,
	                             .standardPalette = false,
	                             .reducedMotion = true,
	                             .focus = true,
	                             .canUndo = true,
	                             .canRedo = true,
	                             .app = toolbar::App::Web});
	check(graph == "tab_sort tab_grid tab_structures play restart end random undo redo theme_dark "
	               "palette_standard motion_on focus_off link help tour about",
	      std::format("the actions in focus mode: {}", graph));
	check(actions({.view = "benchmark"}).contains("play view_animation view_race theme") &&
	          actions({.tab = "grid", .view = "race"}).contains("random view_animation theme"),
	      "the actions of the benchmark and race views");

	check(move(0, -1, 5) == 4 && move(4, 1, 5) == 0 && move(1, 8, 5) == 4 && move(3, -8, 5) == 0 &&
	          move(0, 1, 0) == 0,
	      "one line wraps around, a page stops at the ends");
}

// The design tokens (theme::tokens) have the values of the web app's (TOKENS in shared/theme.ts and the
// custom properties of styles.scss, checked by theme.spec.ts against the same list), the ease-out curve
// is the CSS cubic-bezier, and the button colours derived from the theme keep their text readable
void testTokens() {
	const std::pair<std::string_view, float> expected[] = {
	    {"space-1", 4.f},         {"space-2", 8.f},       {"space-3", 12.f},       {"space-4", 16.f},
	    {"space-5", 24.f},        {"radius-chip", 4.f},   {"radius-control", 6.f}, {"radius-card", 8.f},
	    {"border-width", 1.f},    {"focus-ring", 2.f},    {"font-caption", 12.f},  {"font-body", 14.f},
	    {"font-section", 11.f},   {"font-title", 18.f},   {"font-stage", 18.f},    {"font-mono", 13.f},
	    {"control-height", 30.f}, {"check-size", 18.f},   {"motion-fast", 120.f},  {"motion-base", 180.f},
	    {"motion-slow", 240.f},   {"ease-out-x1", 0.33f}, {"ease-out-y1", 1.f},    {"ease-out-x2", 0.68f},
	    {"ease-out-y2", 1.f},
	};
	const auto& table = theme::tokens::TABLE;
	check(std::size(table) == std::size(expected), "tokens: the same number as the web app's");
	for (std::size_t i = 0; i < std::min(std::size(table), std::size(expected)); i++) {
		check(table[i].name == expected[i].first && table[i].value == expected[i].second,
		      std::format("token {} = {} (web: {} = {})", table[i].name, table[i].value, expected[i].first,
		                  expected[i].second));
	}
	using theme::tokens::easeOut;
	check(easeOut(0.f) == 0.f && easeOut(1.f) == 1.f && easeOut(-1.f) == 0.f && easeOut(2.f) == 1.f,
	      "ease-out: 0 at the start, 1 at the end, clamped");
	check(std::abs(easeOut(0.5f) - 0.8722f) < 1e-3f && std::abs(easeOut(0.25f) - 0.5773f) < 1e-3f,
	      std::format("ease-out is cubic-bezier(0.33, 1, 0.68, 1): {} at 0.5", easeOut(0.5f)));
	bool rising = true;
	for (int i = 1; i <= 100; i++) {
		rising =
		    rising && easeOut(static_cast<float>(i) / 100.f) >= easeOut(static_cast<float>(i - 1) / 100.f);
	}
	check(rising, "ease-out never goes back");

	// Text on the button colours (rest and hover) of every look and palette reaches AA
	auto colour = [](ImVec4 c) {
		auto channel = [](float x) {
			return static_cast<std::uint8_t>(std::lround(std::clamp(x, 0.f, 1.f) * 255.f));
		};
		return sf::Color{channel(c.x), channel(c.y), channel(c.z)};
	};
	for (theme::Look look : {theme::Look::Dark, theme::Look::Light}) {
		for (theme::Palette palette : {theme::Palette::Standard, theme::Palette::ColourBlind}) {
			theme::set(look, palette);
			const theme::Colors& t = theme::colors();
			std::string name = std::format("{} {}", theme::lookId(look), theme::paletteId(palette));
			for (bool hovered : {false, true}) {
				sf::Color primary = colour(ui::buttonColour(ui::ButtonKind::Primary, hovered));
				sf::Color danger = colour(ui::buttonColour(ui::ButtonKind::Danger, hovered));
				sf::Color secondary = colour(ui::buttonColour(ui::ButtonKind::Secondary, hovered));
				check(theme::contrast(theme::textOn(t.accent), primary) >= 4.5,
				      std::format("{}: primary button text ({})", name, hovered ? "hovered" : "at rest"));
				check(theme::contrast(t.uiText, danger) >= 4.5,
				      std::format("{}: danger button text ({})", name, hovered ? "hovered" : "at rest"));
				check(theme::contrast(t.uiText, secondary) >= 4.5,
				      std::format("{}: button text ({})", name, hovered ? "hovered" : "at rest"));
			}
		}
	}
	theme::set(theme::Look::Dark, theme::Palette::Standard);
}

// The status bar (gui/status_bar.hpp): state labels, step and percent text, input summaries, which items
// a narrow window hides first, notices fading out, and what the tabs report (the same checks as
// web/src/app/shared/status-bar.spec.ts)
void testStatusBar() {
	using namespace status_bar;
	auto info = [](auto change) {
		Info i;
		change(i);
		return i;
	};
	check(stateLabel(State::Playing) == "Playing" && stateLabel(State::RaceFinished) == "Race finished",
	      "status: state labels");
	check(stateLabel(restState(0)) == "Ready" && stateLabel(restState(1)) == "Paused",
	      "status: ready at step 0, paused further on");
	check(pillText(info([](Info& i) { i.state = State::Recording, i.frames = 42; })) ==
	          "Recording GIF \u00B7 42 frames",
	      "status: recording pill");
	check(pillText(info([](Info& i) { i.state = State::Recording, i.frames = 1; })) ==
	          "Recording GIF \u00B7 1 frame",
	      "status: one frame");
	check(pillText(info([](Info& i) { i.state = State::Benchmark, i.progress = 0.406; })) == "Benchmark 40%",
	      "status: benchmark pill");
	check(pillText(info([](Info& i) { i.state = State::Quiz; })) == "Quiz", "status: quiz pill");

	check(percent(40, 120) == 33 && percent(0, 0) == 0 && percent(130, 120) == 100, "status: percent");
	check(stepText(info([](Info& i) { i.step = 40, i.total = 120; })) == "Step 40 / 120 \u00B7 33%",
	      "status: step text");
	check(stepText(info([](Info& i) { i.step = 40, i.total = 120, i.totalKnown = false; })) ==
	          "Step 40 / 120+",
	      "status: step text with an unknown total");
	check(stepText(info([](Info& i) { i.step = 5, i.total = 10, i.operations = true; })) ==
	          "Op 5 / 10 \u00B7 50%",
	      "status: race operations");
	check(stepText(info([](Info& i) { i.steps = false; })).empty(), "status: no step counter");
	check(speedText(0.5) == "0.5 steps/s" && speedText(20.0) == "20 steps/s" &&
	          speedText(1200.0, true) == "1200 ops/s" && speedText(0.0).empty(),
	      std::format("status: speed text ({})", speedText(0.5)));

	check(valuesInput(30) == "30 values" && valuesInput(1) == "1 value", "status: values input");
	check(gridInput(41, 37) == "Grid 41\u00D737", "status: grid input");
	check(graphInput(12, 1) == "12 nodes, 1 edge", "status: graph input");
	check(operationsInput(14) == "14 operations", "status: operations input");
	check(lookText("dark", "colour-blind") == "Dark \u00B7 colour-blind", "status: look text");
	check(sizeText(1.25f, 100) == "UI 125% \u00B7 text 100%", "status: size text");

	// Nine items of 100 and eight gaps of 10 = 980: 975 drops one (size), 860 two (size, look)
	std::array<float, ITEMS> widths{};
	widths.fill(100.f);
	auto all = fit(widths, 10'000.f, 10.f);
	check(std::ranges::all_of(all, [](bool b) { return b; }), "status: a wide bar shows everything");
	auto one = fit(widths, 975.f, 10.f);
	check(!one[static_cast<std::size_t>(Item::Size)] && one[static_cast<std::size_t>(Item::Look)],
	      "status: the sizes go first");
	auto two = fit(widths, 860.f, 10.f);
	check(!two[static_cast<std::size_t>(Item::Size)] && !two[static_cast<std::size_t>(Item::Look)] &&
	          two[static_cast<std::size_t>(Item::Tab)],
	      "status: then the look");
	auto none = fit(widths, 50.f, 10.f);
	check(std::ranges::count(none, true) == 1 && none[static_cast<std::size_t>(Item::State)],
	      "status: the state pill always stays");
	std::array<float, ITEMS> sparse{};
	sparse[static_cast<std::size_t>(Item::State)] = 100.f;
	sparse[static_cast<std::size_t>(Item::Step)] = 100.f;
	auto shownSparse = fit(sparse, 210.f, 10.f);
	check(shownSparse[static_cast<std::size_t>(Item::Step)] &&
	          !shownSparse[static_cast<std::size_t>(Item::Notice)],
	      "status: empty items take no room");
	const Item order[] = {Item::Size,  Item::Look,   Item::Tab,       Item::Input,
	                      Item::Speed, Item::Notice, Item::Algorithm, Item::Step};
	check(std::ranges::equal(HIDE_ORDER, order), "status: the hide order is the web app's");

	check(noticeAlpha(0.0) == 1.f && noticeAlpha(4.9) == 1.f && std::abs(noticeAlpha(5.5) - 0.5f) < 1e-5f &&
	          noticeAlpha(NOTICE_SECONDS) == 0.f && noticeAlpha(60.0) == 0.f,
	      "status: notices fade out after six seconds");
	check(noticeIsError("Could not write C:\\x.gif") && !noticeIsError("Saved the scenario"),
	      "status: errors are told apart");
	check(noticePath("Saved the scenario to C:\\Users\\me\\algoviz-grid.json") ==
	          "C:\\Users\\me\\algoviz-grid.json",
	      "status: the path of a saved file");
	check(noticePath(
	          "Saved 3 frames (1 KB) to /home/me/a.gif (the drawing area changed size, so it stopped)") ==
	          "/home/me/a.gif",
	      "status: the path without the remark");
	check(noticePath("Copied the code (40 characters)").empty() &&
	          noticePath("Saved the step log (12 steps).").empty(),
	      "status: no path");

	// What the tabs report
	SortMode sort;
	check(sort.status().state == State::Ready, "status: ready before anything has run");
	sort.seek(40);
	Info s = sort.status();
	check(s.state == State::Paused && s.step == 40 && s.input == "30 values" && !s.algorithm.empty() &&
	          s.speed > 0.0,
	      std::format("status: the sorting tab ({} {} {})", stateLabel(s.state), s.step, s.input));
	sort.seek(1'000'000);
	check(sort.status().state == State::Finished && sort.status().totalKnown, "status: a finished run");
	GridMode grid;
	check(grid.status().input == "Grid 41\u00D737",
	      std::format("status: the grid tab ({})", grid.status().input));
	GraphMode graph;
	check(graph.status().input.find("nodes") != std::string::npos, "status: the graph tab");
	StructuresMode structures;
	check(structures.status().input.find("operations") != std::string::npos, "status: the structures tab");
}

// The side panels' folding sections: ids, settings keys, the open state and its motion
// (web/src/app/shared/sections.spec.ts checks the same)
void testSections() {
	using namespace sections;
	check(slug("Current step") == "current_step" && slug("Call stack") == "call_stack" &&
	          slug("Measured: Bubble sort") == "measured_bubble_sort" && slug("  Keys ") == "keys" &&
	          key("sort", "current_step") == "section.sort.current_step",
	      "section ids and settings keys");

	Store store;
	check(store.open("section.sort.keys") && store.open("section.graph.colours"), "sections start open");
	store.toggle("section.sort.keys");
	check(!store.open("section.sort.keys") && store.open("section.grid.keys"),
	      "toggling one section leaves the others (also another tab's) alone");
	std::vector<std::string> panel{"section.sort.algorithm", "section.sort.input", "section.sort.keys"};
	check(store.anyOpen(panel), "some are open");
	store.setAll(panel, false);
	check(!store.anyOpen(panel), "collapse all");
	store.setAll(panel, true);
	check(store.anyOpen(panel) && store.open("section.sort.keys"), "expand all");

	// Complexity is folded until it is opened; a saved state wins
	constexpr std::string_view COMPLEXITY = "section.graph.complexity";
	Store fresh;
	check(!fresh.open(COMPLEXITY), "Complexity starts folded");
	fresh.toggle(COMPLEXITY);
	Settings opened;
	fresh.save(opened);
	Store reopened;
	reopened.load(Settings::parse(opened.serialize()));
	check(fresh.open(COMPLEXITY) && reopened.open(COMPLEXITY), "an opened Complexity card stays open");
	Store closed;
	closed.load(Settings::parse("section.graph.complexity = closed\n"));
	check(!closed.open(COMPLEXITY), "and a closed one closed");

	store.set("section.sort.keys", false);
	store.set("section.grid.maze", true);
	Settings saved;
	store.save(saved);
	check(saved.get("section.sort.keys") == "closed" && saved.get("section.grid.maze") == "open",
	      "saved as open / closed");
	Store loaded;
	loaded.load(Settings::parse(saved.serialize()));
	check(!loaded.open("section.sort.keys") && loaded.open("section.grid.maze") &&
	          loaded.open("section.sort.input"),
	      "the section settings round trip");
	Store bad;
	bad.load(Settings::parse("section.sort.keys = maybe\nsection.sort.view = off\n"));
	check(bad.open("section.sort.keys") && !bad.open("section.sort.view"),
	      "bad values: open; off reads as closed");

	Store options;
	check(setOption(options, "section.sort.keys", "closed") && !options.open("section.sort.keys") &&
	          setOption(options, "section.sort.keys", "open") && options.open("section.sort.keys"),
	      "--option section.sort.keys=closed");
	check(!setOption(options, "section.sort.keys", "shut") && !setOption(options, "section.sort", "closed") &&
	          !setOption(options, "section..keys", "closed") && isOption("section.grid.maze") &&
	          !isOption("layout.left_open"),
	      "bad section options are refused");

	Fold fold(false);
	check(fold.progress() == 0.f && fold.step(false, 1.f / 60.f, false) == 0.f,
	      "a closed section stays closed");
	bool rising = true;
	float last = 0.f;
	int frames = 0;
	while (frames < 100) {
		float p = fold.step(true, 1.f / 60.f, false);
		frames++;
		rising = rising && p > last && p <= 1.f;
		last = p;
		if (!fold.moving()) {
			break;
		}
	}
	check(rising && fold.progress() == 1.f && frames == 11, "opening eases to 1 in 180 ms, never past it");
	Fold half(true);
	half.step(false, panel_layout::DURATION / 2.f, false);
	check(std::abs(half.progress() - 0.125f) < 1e-4f, "halfway through closing, ease-out has gone 87.5%");
	bool above = true;
	for (int i = 0; i < 30; i++) {
		above = above && half.step(true, 1.f / 144.f, false) <= 1.f;
	}
	check(above && half.progress() == 1.f, "turned around, it opens again without overshooting");
	Fold reduced(true);
	check(reduced.step(false, 0.f, true) == 0.f && !reduced.moving() && reduced.step(true, 0.f, true) == 1.f,
	      "reduced motion: at once");
}

namespace {

// The toolbar above the drawing and the shortcut list (the web app's toolbar.spec.ts mirrors this)
void testToolbar() {
	using namespace toolbar;
	// What a press does with each tool; the Select tool keeps every mouse gesture
	struct Case {
		GraphTool tool;
		Press node, edge, empty;
	};
	constexpr Case CASES[] = {
	    {GraphTool::Select, Press::DragNode, Press::EditEdge, Press::AddNode},
	    {GraphTool::Node, Press::DragNode, Press::AddNode, Press::AddNode},
	    {GraphTool::Edge, Press::DraftEdge, Press::DraftEdge, Press::DraftEdge},
	    {GraphTool::Delete, Press::DeleteNode, Press::DeleteEdge, Press::None},
	    {GraphTool::Start, Press::SetStart, Press::None, Press::None},
	    {GraphTool::Goal, Press::SetGoal, Press::None, Press::None},
	};
	for (const Case& c : CASES) {
		std::string id(graphToolId(c.tool));
		check(pressAction(c.tool, true, false, true) == c.node &&
		          pressAction(c.tool, false, true, true) == c.edge &&
		          pressAction(c.tool, false, false, true) == c.empty,
		      "tool " + id + ": what a press does");
		GraphTool found = GraphTool::Select;
		check(graphToolFromId(id, found) && found == c.tool, "tool " + id + ": found by its id");
		check(!graphHint(c.tool).empty(), "tool " + id + ": has a hint");
	}
	check(pressAction(GraphTool::Select, false, false, false) == Press::None &&
	          pressAction(GraphTool::Node, false, false, false) == Press::None,
	      "no node is added outside the frame");
	GraphTool unchanged = GraphTool::Edge;
	check(!graphToolFromId("layout", unchanged) && unchanged == GraphTool::Edge, "an action is not a tool");

	// Adding an edge: by dragging, and by two taps
	EdgeDraft draft;
	draft.press(2);
	check(draft.active() && !draft.waiting() && draft.from() == 2, "edge: pressed on a node");
	check(draft.release(5) == 5, "edge: dragged to another node");
	draft.cancel();
	draft.press(2);
	check(draft.release(2) == -1 && draft.waiting() && draft.from() == 2, "edge: a tap waits for the second");
	draft.press(5);
	check(draft.from() == 2 && draft.release(5) == 5, "edge: the second tap gives the other end");
	draft.cancel();
	draft.press(2);
	(void)draft.release(2);
	draft.press(2);
	check(draft.release(2) == -1 && !draft.active(), "edge: the same node again cancels");
	draft.press(2);
	(void)draft.release(2);
	draft.press(-1);
	check(draft.release(-1) == -1 && !draft.active(), "edge: a tap beside the nodes cancels");
	draft.press(2);
	check(draft.release(-1) == -1 && !draft.active(), "edge: dropped beside the nodes");
	draft.press(-1);
	check(draft.release(3) == -1 && !draft.active(), "edge: a drag from empty space is none");

	// A narrower bar: labels go first, then the lowest priority, never a tool or the "?" button
	for (auto items : {graphItems(), gridItems()}) {
		std::vector<float> labelled(items.size(), 70.f);
		std::vector<float> compact(items.size(), 28.f);
		Fit wide = fit(items, labelled, compact, 5000.f, 2.f, 14.f, 28.f);
		check(wide.labels && !wide.overflow, "bar: labels when there is room");
		int lastKeep = 0;
		for (float width = 1200.f; width > 0.f; width -= 5.f) {
			Fit narrow = fit(items, labelled, compact, width, 2.f, 14.f, 28.f);
			float used = narrow.overflow ? 30.f : 0.f;
			int shownKeep = 99;
			int hiddenKeep = 0;
			int group = items.front().group;
			bool always = true;
			bool first = true;
			for (std::size_t i = 0; i < items.size(); i++) {
				if (!narrow.shown[i]) {
					always = always && items[i].keep > 0;
					hiddenKeep = std::max(hiddenKeep, items[i].keep);
					continue;
				}
				used += (narrow.labels ? 70.f : 28.f) + (first ? 0.f : 2.f);
				used += items[i].group != group ? 14.f : 0.f;
				group = items[i].group;
				first = false;
				if (items[i].keep > 0) {
					shownKeep = std::min(shownKeep, items[i].keep);
				}
			}
			bool minimal = shownKeep == 99; // only the tools are left: nothing more can go
			if (!always || hiddenKeep >= shownKeep || (used > width && !minimal) || hiddenKeep < lastKeep ||
			    narrow.overflow != (hiddenKeep > 0)) {
				check(false, std::format("bar: what is shown at {} px", width));
			}
			lastKeep = hiddenKeep;
		}
		check(lastKeep > 0, "bar: the narrowest has a More menu");
	}

	// Every tab's shortcuts: no key twice (the quiz takes 1 to 4 while it waits, before the tab)
	check(listingHash() == 0xC8A10B02U, "the tables are the web app's (toolbar.spec.ts has the same hash)");
	for (std::string_view tab : {"sort", "grid", "graph", "structures"}) {
		for (App app : {App::Desktop, App::Web}) {
			std::vector<std::string> keys;
			std::vector<std::string> mouse;
			for (const Shortcut& s : shortcuts(tab, app)) {
				check(!s.what.empty() && !s.group.empty(), std::format("{} {}: explained", tab, s.keys));
				if (s.group == "Mouse") {
					mouse.emplace_back(s.keys);
				} else if (s.group != "Quiz") {
					std::ranges::copy(singleKeys(s.keys), std::back_inserter(keys));
				}
			}
			check(std::ranges::count(keys, "R") == 1 && std::ranges::count(keys, "?") == 1,
			      std::format("{}: R and ? in every tab", tab));
			for (auto* list : {&keys, &mouse}) {
				std::ranges::sort(*list);
				auto twice = std::ranges::adjacent_find(*list);
				check(twice == list->end(),
				      std::format("{}: key {} twice", tab, twice == list->end() ? "" : *twice));
			}
		}
	}
	check(singleKeys("1–4") == std::vector<std::string>{"1", "2", "3", "4"}, "a range of keys");
	check(singleKeys("Shift+← Shift+→").size() == 2, "two keys");

	for (auto items : {graphItems(), gridItems()}) {
		for (const Item& item : items) {
			check(!item.label.empty() && !item.tip.empty() &&
			          (item.kind == Kind::Value || !item.icon.empty()),
			      std::format("{}: label, tip and icon", item.id));
			check(item.key.size() != 1 || item.id == "help" || byKey(items, item.key[0]) == &item,
			      std::format("{}: found by its key", item.id));
		}
	}
}

// The tools of the graph and grid tabs with real mouse and key events, without a window
void testTools() {
	using Key = sf::Keyboard::Key;
	using Button = sf::Mouse::Button;
	const sf::FloatRect area{{0.f, 0.f}, {1000.f, 700.f}};
	auto press = [](Mode& mode, Key code, bool control = false) {
		sf::Event::KeyPressed key{};
		key.code = code;
		key.control = control;
		return mode.keyPressed(key);
	};
	auto down = [&](Mode& mode, sf::Vector2f at, Button button = Button::Left) {
		mode.mouseEvent(sf::Event::MouseMoved{sf::Vector2i(at)}, at, area);
		mode.mouseEvent(sf::Event::MouseButtonPressed{button, sf::Vector2i(at)}, at, area);
	};
	auto up = [&](Mode& mode, sf::Vector2f at, Button button = Button::Left) {
		mode.mouseEvent(sf::Event::MouseMoved{sf::Vector2i(at)}, at, area);
		mode.mouseEvent(sf::Event::MouseButtonReleased{button, sf::Vector2i(at)}, at, area);
	};
	auto click = [&](Mode& mode, sf::Vector2f at) {
		down(mode, at);
		up(mode, at);
	};

	GraphMode mode;
	std::vector<std::string> notes;
	check(mode.loadScenario(Scenario{"bfs", 0, GraphInput{Graph{}}}, notes).empty(), "tools: an empty graph");
	auto graph = [&] { return std::get<GraphInput>(mode.scenario()->input).graph; };
	const sf::Vector2f a{300.f, 300.f};
	const sf::Vector2f b{600.f, 300.f};
	const sf::Vector2f c{450.f, 500.f};
	check(mode.toolbarLook("select").active && !mode.toolbarLook("edge").active, "tools: Select at first");
	for (sf::Vector2f at : {a, b, c}) {
		click(mode, at);
	}
	check(graph().nodeCount() == 3, "Select: a click on empty space adds a node");
	down(mode, a, Button::Right);
	up(mode, b, Button::Right);
	check(graph().edgeCount() == 1 && graph().findEdge(0, 1) >= 0, "Select: a right-drag adds an edge");

	press(mode, Key::E);
	check(mode.toolbarLook("edge").active, "E: the Add edge tool");
	down(mode, b);
	up(mode, c);
	check(graph().edgeCount() == 2 && graph().findEdge(1, 2) >= 0, "Add edge: a left drag");
	click(mode, c);
	check(graph().edgeCount() == 2 && mode.status().state == status_bar::State::Editing,
	      "Add edge: waits for the second node");
	click(mode, a);
	check(graph().edgeCount() == 3 && graph().findEdge(2, 0) >= 0, "Add edge: two clicks");
	click(mode, {800.f, 150.f});
	check(graph().nodeCount() == 3, "Add edge: a click beside the nodes adds none");
	click(mode, a);
	press(mode, Key::Escape);
	check(mode.toolbarLook("select").active, "Escape: back to Select");
	click(mode, {800.f, 150.f});
	check(graph().nodeCount() == 4 && graph().edgeCount() == 3, "Escape cancelled the waiting edge");

	press(mode, Key::S);
	click(mode, c);
	press(mode, Key::G);
	click(mode, b);
	check(graph().start() == 2 && graph().goal() == 1, "Start and Goal tools");
	// The app records an undo step per frame; loading its own scenario does it here
	auto record = [&] { (void)mode.loadScenario(*mode.scenario(), notes); };
	record();
	press(mode, Key::X);
	click(mode, {450.f, 300.f});
	check(graph().edgeCount() == 2 && graph().nodeCount() == 4, "Delete tool: an edge");
	record();
	click(mode, {800.f, 150.f});
	check(graph().nodeCount() == 3, "Delete tool: a node");
	press(mode, Key::Z, true);
	check(graph().nodeCount() == 4, "undo brings the node back");
	mode.toolbarAction("undo");
	check(graph().edgeCount() == 3, "undo from the toolbar brings the edge back");
	mode.toolbarAction("redo");
	check(graph().edgeCount() == 2, "redo from the toolbar");
	Graph before = graph();
	press(mode, Key::A);
	down(mode, a);
	up(mode, {320.f, 420.f});
	check(graph().nodeCount() == 4 && graph().nodes()[0].y > before.nodes()[0].y, "Add node: drags a node");
	press(mode, Key::V);
	check(mode.toolbarLook("select").active, "V: the Select tool");

	mode.toolbarAction("zoom_in");
	check(mode.toolbarLook("zoom").text == "125%", "zoom in: a step of 25%");
	mode.toolbarAction("zoom");
	check(mode.toolbarLook("zoom").text == "100%", "a click on the number: back to 100%");

	GridMode grid;
	check(
	    grid.loadScenario(Scenario{"bfs", 0, GridInput{Grid(11, 7), Heuristic::Default, 20}}, notes).empty(),
	    "tools: an empty grid");
	auto cells = [&] { return std::get<GridInput>(grid.scenario()->input).grid; };
	auto walls = [&] {
		Grid g = cells();
		int count = 0;
		for (int i = 0; i < g.nodeCount(); i++) {
			count += g.isWall(i) ? 1 : 0;
		}
		return count;
	};
	const sf::Vector2f corner{100.f, 150.f};
	click(grid, corner);
	check(walls() == 1, "Wall: a click");
	press(grid, Key::E);
	click(grid, corner);
	check(walls() == 0, "E: erases");
	press(grid, Key::Num7);
	check(grid.toolbarLook("weight").active && grid.toolbarLook("brush").shown && *grid.brushWeight() == 7,
	      "7: the Weight tool with 7");
	click(grid, corner);
	check(!cells().uniform(), "Weight: paints");
	grid.toolbarAction("clear_weights");
	check(cells().uniform(), "Clear weights");
	press(grid, Key::S);
	int start = cells().start();
	click(grid, corner);
	check(cells().start() != start, "Start: a click moves it");
	press(grid, Key::Z, true);
	check(cells().start() == start, "undo moves the start back");
	bool diagonal = cells().diagonal();
	press(grid, Key::D);
	check(cells().diagonal() != diagonal, "D: diagonal moves");
	press(grid, Key::Escape);
	check(grid.toolbarLook("wall").active, "Escape: back to Wall");

	// The Keys and Edit cards are gone; an old settings file may still name them
	sections::Store store;
	store.load(Settings::parse("section.grid.keys = closed\nsection.graph.edit = closed\n"));
	check(store.open("section.grid.maze") && store.open("section.graph.graph"), "old cards' settings");

	check(SortMode().toolbarItems().empty() && StructuresMode().toolbarItems().empty(),
	      "no edit tools in the sorting and data structures tabs");
}

// The right-click menus: the same checks as web/src/app/shared/context-menu.spec.ts
void testContextMenuTable() {
	using namespace context_menu;
	check(listingHash() == 0x4E8C3B04U,
	      std::format("context menu: the table and rules are the web app's ({:#x})", listingHash()));
	auto labels = [](Target target, const State& state) {
		std::string all;
		for (const Item& item : items(target)) {
			all += std::format("{}{}{}", all.empty() ? "" : ", ", enabled(item.id, state) ? "" : "-",
			                   label(item, state));
		}
		return all;
	};
	State node{.isStart = true, .nodes = 3};
	check(labels(Target::Node, node) == "-Set as start, Set as goal, Add edge from here, Delete node",
	      "context menu: the start node");
	check(labels(Target::Edge, {}) == "Weight, -Reverse direction, Delete edge",
	      "context menu: an undirected edge");
	check(labels(Target::Empty, {.canUndo = true, .inside = true}) ==
	          "Add node here, Undo, -Redo, -Arrange nodes, -Fit view",
	      "context menu: an empty graph");
	check(labels(Target::Cell, {.wall = true, .anyWalls = true}) ==
	          "Set start here, Set goal here, Remove wall, Set weight, Clear walls, -Clear weights, -Undo, "
	          "-Redo",
	      "context menu: a wall");
	check(labels(Target::Cell, {.agent = true, .weight = 1}) ==
	          "Set start here, Set goal here, -Make wall, Set weight, -Clear walls, -Clear weights, -Undo, "
	          "-Redo",
	      "context menu: the agent's cell");
	check(byKey(Target::Edge, "Delete")->id == "delete_edge" && !byKey(Target::Cell, "Delete") &&
	          !byKey(Target::Node, ""),
	      "context menu: found by the shortcut");

	// A press that did not move is a click
	Press press;
	check(!press.up(), "press: nothing is down");
	press.down(10.f, 10.f);
	check(press.active() && !press.far(12.f, 12.f) && press.far(14.f, 10.f), "press: 4 px away is a drag");
	check(press.up() && !press.active() && !press.up(), "press: a click once");
	press.down(10.f, 10.f);
	press.cancel();
	check(!press.up(), "press: a drag is no click");
}

// The menus of the two tabs with real mouse and key events, without a window
void testContextMenus() {
	using context_menu::Target;
	using Button = sf::Mouse::Button;
	const sf::FloatRect area{{0.f, 0.f}, {1000.f, 700.f}};
	auto move = [&](Mode& mode, sf::Vector2f at) {
		mode.mouseEvent(sf::Event::MouseMoved{sf::Vector2i(at)}, at, area);
	};
	auto down = [&](Mode& mode, sf::Vector2f at, Button button = Button::Right) {
		move(mode, at);
		mode.mouseEvent(sf::Event::MouseButtonPressed{button, sf::Vector2i(at)}, at, area);
	};
	auto up = [&](Mode& mode, sf::Vector2f at, Button button = Button::Right) {
		move(mode, at);
		mode.mouseEvent(sf::Event::MouseButtonReleased{button, sf::Vector2i(at)}, at, area);
	};
	const sf::Vector2f a{300.f, 300.f};
	const sf::Vector2f b{600.f, 300.f};
	const sf::Vector2f between{450.f, 300.f};
	const sf::Vector2f empty{450.f, 500.f};
	std::vector<std::string> notes;

	// The graph: each test has its own tab, whose menu was never open
	auto twoNodes = [&](GraphMode& mode) {
		Graph graph;
		graph.setDirected(true);
		(void)mode.loadScenario(Scenario{"bfs", 0, GraphInput{graph}}, notes);
		for (sf::Vector2f at : {a, b}) {
			down(mode, at, Button::Left);
			up(mode, at, Button::Left);
		}
		(void)mode.loadScenario(*mode.scenario(), notes); // records the undo step, as a frame does
	};
	auto graphOf = [](const GraphMode& mode) { return std::get<GraphInput>(mode.scenario()->input).graph; };
	{
		GraphMode mode;
		twoNodes(mode);
		down(mode, a);
		move(mode, between);
		up(mode, b);
		check(graphOf(mode).edgeCount() == 1 && mode.menuTarget() == Target::None,
		      "menu: a right-drag still adds an edge, without a menu");
		down(mode, a);
		move(mode, between);
		up(mode, a);
		check(graphOf(mode).edgeCount() == 1 && mode.menuTarget() == Target::None,
		      "menu: dragged away and back opens none");
		down(mode, between);
		check(mode.menuTarget() == Target::None, "menu: nothing opens while the button is down");
		up(mode, between);
		check(mode.menuTarget() == Target::Edge, "menu: a right click on an edge");
		mode.menuAction("weight", 2000);
		check(graphOf(mode).edges()[0].weight == 999, "menu: the weight, within its limits");
		mode.menuAction("reverse");
		check(graphOf(mode).edgeCount() == 1 && graphOf(mode).edges()[0].from == 1, "menu: reversed");
	}
	{
		GraphMode mode;
		twoNodes(mode);
		Graph before = graphOf(mode);
		down(mode, b);
		up(mode, b + sf::Vector2f{2.f, 1.f});
		check(mode.menuTarget() == Target::Node && graphOf(mode) == before, "menu: a right click on a node");
		mode.menuAction("goal");
		check(graphOf(mode).goal() == 1 && mode.menuState().isGoal, "menu: Set as goal");
		mode.menuAction("edge");
		check(mode.toolbarLook("edge").active && mode.status().state == status_bar::State::Editing,
		      "menu: Add edge from here waits for the other node");
		down(mode, a, Button::Left);
		up(mode, a, Button::Left);
		check(graphOf(mode).edgeCount() == 1 && graphOf(mode).edges()[0].from == 1,
		      "menu: the next click ends the edge");
		mode.menuAction("delete_node");
		check(graphOf(mode).nodeCount() == 1, "menu: Delete node");
	}
	{
		GraphMode mode;
		twoNodes(mode);
		down(mode, empty);
		up(mode, empty);
		check(mode.menuTarget() == Target::Empty && mode.menuState().inside && !mode.menuState().canRedo,
		      "menu: a right click on empty space");
		mode.menuAction("add_node");
		check(graphOf(mode).nodeCount() == 3, "menu: Add node here");
		mode.menuAction("undo");
		check(graphOf(mode).nodeCount() == 2, "menu: Undo");
		mode.menuAction("redo");
		check(graphOf(mode).nodeCount() == 3 && !mode.menuState().canRedo, "menu: Redo");
	}

	// The grid: the press edits nothing until it reaches another cell
	auto cells = [](const GridMode& mode) { return std::get<GridInput>(mode.scenario()->input).grid; };
	auto tab = [&](GridMode& mode, std::string_view id) {
		Grid grid(11, 7);
		grid.setWeight(0, 5);
		grid.setWeight(1, Grid::WALL);
		(void)mode.loadScenario(Scenario{std::string(id), 0, GridInput{grid, Heuristic::Default, 20}}, notes);
		return grid;
	};
	// The corner cell of the 11x7 grid and its right neighbour
	const sf::Vector2f first{60.f, 110.f};
	const sf::Vector2f second{140.f, 110.f};
	{
		GridMode mode;
		Grid before = tab(mode, "bfs");
		down(mode, first);
		move(mode, first + sf::Vector2f{6.f, 0.f});
		check(cells(mode) == before && mode.status().state != status_bar::State::Editing,
		      "menu: a right press erases nothing yet");
		up(mode, first + sf::Vector2f{6.f, 0.f});
		check(cells(mode) == before && mode.menuTarget() == Target::Cell, "menu: a right click on a cell");
		check(mode.menuState().weight == 5 && mode.menuState().anyWalls, "menu: the cell's state");
		mode.menuAction("wall");
		check(cells(mode).isWall(0) && mode.menuState().wall, "menu: Make wall");
		mode.menuAction("wall");
		check(cells(mode).weight(0) == 1, "menu: Remove wall");
		mode.menuAction("cell_weight", 7);
		check(cells(mode).weight(0) == 7, "menu: Set weight");
		mode.menuAction("cell_start");
		check(cells(mode).start() == 0 && mode.menuState().isStart, "menu: Set start here");
		mode.menuAction("wall");
		check(cells(mode).weight(0) == 7, "menu: the start does not become a wall");
		mode.menuAction("clear_walls");
		mode.menuAction("clear_weights");
		check(cells(mode).uniform() && !cells(mode).isWall(1), "menu: Clear walls and weights");
	}
	{
		GridMode mode;
		Grid before = tab(mode, "bfs");
		down(mode, first);
		move(mode, second);
		check(cells(mode).weight(0) == 1 && cells(mode).weight(1) == 1,
		      "menu: a right-drag erases, from the cell it began on");
		up(mode, second);
		check(mode.menuTarget() == Target::None, "menu: and opens none");
		mode.toolbarAction("undo");
		check(cells(mode) == before, "menu: the stroke is one undo step");
		down(mode, first);
		mode.mouseEvent(sf::Event::FocusLost{}, {}, area);
		up(mode, first);
		check(mode.menuTarget() == Target::None, "menu: a lost focus ends the press");
	}
	{
		// D* Lite runs on when its grid is edited
		GridMode mode;
		(void)tab(mode, "dstar_lite");
		mode.seek(40);
		down(mode, first);
		up(mode, first);
		mode.menuAction("wall");
		check(cells(mode).isWall(0), "menu: a wall while D* Lite runs");
	}
	{
		GridMode mode;
		(void)tab(mode, "bfs");
		(void)static_cast<Mode&>(mode).selectView("race");
		down(mode, first);
		up(mode, first);
		check(mode.menuTarget() == Target::None, "menu: none in the race");
	}
}

// The marks on the step slider: the same table as web/src/app/shared/timeline.spec.ts
void testTimeline() {
	using namespace timeline;
	auto range = [](std::uint32_t first, std::uint32_t last, std::uint32_t by) {
		Steps steps;
		for (std::uint32_t s = first; s <= last; s += by) {
			steps.push_back(s);
		}
		return steps;
	};
	Steps under = range(19, 979, 40);
	under.push_back(999);
	struct Case {
		std::string_view name;
		Steps starts, breaks;
		std::size_t total;
		double width;
		Marks expected;
	};
	const std::vector<Case> cases = {
	    {"room for all", {0, 3, 6}, {}, 10, 100, {{0, 3, 6}, {}}},
	    {"breakpoints merge and win over ticks", {0, 3, 6}, {3, 4, 9}, 10, 100, {{0, 6}, {3, 9}}},
	    {"a squeezed end", {0, 50, 80, 95, 97, 99}, {}, 100, 100, {{0, 50, 80, 95}, {}}},
	    {"every 20th of a dense run", range(0, 999, 1), {}, 1000, 300, {range(19, 999, 20), {}}},
	    {"a breakpoint on every step", {}, range(1, 1000, 1), 1000, 300, {{}, range(1, 1000, 40)}},
	    {"breakpoints hide only the ticks under them",
	     range(0, 999, 1),
	     range(1, 1000, 1),
	     1000,
	     300,
	     {under, range(1, 1000, 40)}},
	    {"the ends", {0}, {100}, 100, 50, {{0}, {100}}},
	    {"an empty run", {}, {}, 0, 100, {{}, {}}},
	    {"no width", {0, 5}, {3}, 10, 0, {{}, {}}},
	};
	for (const Case& c : cases) {
		check(layout(c.starts, c.breaks, c.total, c.width) == c.expected, "timeline: " + std::string(c.name));
	}
	check(layout({0, 3, 6}, {3, 4, 9}, 10, 200, 12, 24) == Marks{{0, 6}, {3, 9}},
	      "timeline: at twice the scale");
	check(layout(range(0, 299'999, 1), {}, 2'000'000, 900).ticks.size() < 150, "timeline: a capped run");

	check(tickStride(0, 100, 6) == 1 && tickStride(16, 100, 6) == 1 && tickStride(17, 100, 6) == 2 &&
	          tickStride(40, 100, 6) == 5 && tickStride(100, 100, 6) == 10 && tickStride(5, 0, 6) == 5,
	      "timeline: tick strides 1, 2, 5, 10, ...");

	check(stepAt(-5, 10, 100) == 0 && stepAt(14, 10, 100) == 1 && stepAt(15, 10, 100) == 2 &&
	          stepAt(400, 10, 100) == 10 && stepAt(5, 0, 100) == 0 && stepAt(5, 10, 0) == 0,
	      "timeline: the step under a pixel");
	check(position(5, 10, 100) == 50 && position(0, 0, 100) == 0, "timeline: the pixel of a step");

	const Steps marks{20, 26, 80};
	check(snap(16, marks, 100, 100) == 20U && snap(14.9, marks, 100, 100) == std::nullopt &&
	          snap(15, marks, 100, 100) == 20U && snap(24, marks, 100, 100) == 26U &&
	          snap(23, marks, 100, 100) == 20U && snap(85, marks, 100, 100) == 80U &&
	          snap(90, marks, 100, 100, 10) == 80U && snap(20, {}, 100, 100) == std::nullopt,
	      "timeline: clicks snap to the nearest mark within reach");

	const Steps starts{2, 10, 20};
	check(unitNumber(starts, 0) == 0 && unitNumber(starts, 2) == 1 && unitNumber(starts, 9) == 1 &&
	          unitNumber(starts, 10) == 2 && unitNumber(starts, 500) == 3,
	      "timeline: unit numbers");
	check(hoverText(12, starts, "pass", 4, "    swap a, b", false) ==
	          HoverText{"Step 12 · pass 2", "Line 5: swap a, b"},
	      "timeline: hover text");
	check(hoverText(10, starts, "pass", 4, "swap", true) ==
	          HoverText{"Step 10 · start of pass 2", "Breakpoint, line 5: swap"},
	      "timeline: hover text at a start and a breakpoint");
	check(hoverText(1, starts, "pass", -1, "", false) == HoverText{"Step 1", ""} &&
	          hoverText(12, starts, "", -1, "", false) == HoverText{"Step 12", ""},
	      "timeline: hover text without a unit or a line");
}

// A run for the slider: 100 events, a unit every 10, line 1 at events 29 and 59 (steps 30 and 60)
struct CountState {
	int value = 0;
};
void apply(CountState& state, const Event&) {
	state.value++;
}
void undo(CountState& state, const Event&) {
	state.value--;
}
Generator<Event> countRun() {
	for (int i = 0; i < 100; i++) {
		co_yield Event{.begins = i % 10 == 0, .line = toLine(i == 29 || i == 59 ? 1 : 0)};
	}
}

void testStepSlider() {
	Player<CountState> player;
	player.load({}, countRun());
	{
		// The index follows the recording and starts over with a new run or other breakpoints
		timeline::Index index;
		player.prefetch(35);
		index.update(player.runs(), player.history(), {false, true});
		check(index.starts() == timeline::Steps{0, 10, 20, 30} && index.breaks() == timeline::Steps{30},
		      "timeline: only recorded steps are marked");
		check(player.recorded() == 35, "timeline: marks record nothing");
		player.prefetch(1000);
		index.update(player.runs(), player.history(), {false, true});
		check(index.starts().size() == 10 && index.breaks() == timeline::Steps{30, 60} && index.isBreak(60) &&
		          !index.isBreak(59),
		      "timeline: the rest follows");
		std::size_t revision = index.revision();
		index.update(player.runs(), player.history(), {false, true});
		check(index.revision() == revision, "timeline: nothing new, nothing changed");
		index.update(player.runs(), player.history(), {false, false});
		check(index.breaks().empty() && index.starts().size() == 10, "timeline: a removed breakpoint");
		player.load({}, countRun());
		index.update(player.runs(), player.history(), {false, true});
		check(index.starts().empty() && index.breaks().empty(), "timeline: a new run");
	}

	// The slider itself, with a made-up mouse (ImGui needs no window for that)
	player.prefetch(1000);
	player.setBreakpoints({false, true});
	ImGuiContext* previous = ImGui::GetCurrentContext();
	ImGuiContext* context = ImGui::CreateContext();
	ImGui::SetCurrentContext(context);
	ImGuiIO& io = ImGui::GetIO();
	io.IniFilename = nullptr;
	io.DisplaySize = {600.f, 200.f};
	unsigned char* pixels = nullptr;
	int w = 0;
	int h = 0;
	io.Fonts->GetTexDataAsAlpha8(&pixels, &w, &h);
	playback::Timeline line;
	const std::vector<std::string_view> code{"count", "stop here"};
	float left = 0.f;
	float y = 0.f;
	auto frame = [&](double step, float pixels_, bool down) {
		io.DeltaTime = 1.f / 60.f;
		io.AddMousePosEvent(left + static_cast<float>(step / 100.0 * line.width) + pixels_, y);
		io.AddMouseButtonEvent(0, down);
		// The press may be handled a frame after the move
		for (int i = 0; i < 2; i++) {
			ImGui::NewFrame();
			ImGui::SetNextWindowPos({0.f, 100.f});
			ImGui::SetNextWindowSize({600.f, 100.f});
			ImGui::Begin("Playback", nullptr, ImGuiWindowFlags_NoDecoration | ImGuiWindowFlags_NoMove);
			ImVec2 at = ImGui::GetCursorScreenPos();
			left = at.x + 2.f + ImGui::GetStyle().GrabMinSize / 2.f;
			y = at.y + ImGui::GetFrameHeight() / 2.f;
			playback::stepSlider(player, line, "round", code);
			ImGui::End();
			ImGui::Render();
		}
		return player.cursor();
	};
	(void)frame(0, 0.f, false);
	(void)frame(0, 0.f, false);
	check(line.marks.breakpoints == timeline::Steps{30, 60} && line.marks.ticks.size() == 8,
	      "step slider: marks (two ticks give way)");
	(void)frame(45, 0.f, false);
	check(player.cursor() == 0, "step slider: pointing moves nothing");
	check(frame(45, 0.f, true) == 45 && frame(45, 0.f, false) == 45, "step slider: a click seeks");
	// A step is 5.7 px here: without snapping these would be steps 29 and 61 (ImGui floors the mouse)
	(void)frame(30, -3.6f, false);
	check(frame(30, -3.6f, true) == 30, "step slider: a press near a mark snaps");
	check(frame(30, -3.6f, false) == 30, "step slider: and stays there when released");
	(void)frame(60, 4.6f, false);
	check(frame(60, 4.6f, true) == 60, "step slider: from the other side too");
	check(frame(70, 0.f, true) == 70, "step slider: dragging leaves the mark");
	check(frame(30, 4.6f, true) == 31, "step slider: a drag does not snap");
	check(frame(80, 0.f, true) == 80 && frame(80, 0.f, false) == 80, "step slider: a drag ends where it is");
	player.play();
	(void)frame(30, 3.f, false);
	(void)frame(30, 3.f, true);
	check(player.cursor() == 30 && !player.playing(), "step slider: a click pauses");
	ImGui::DestroyContext(context);
	ImGui::SetCurrentContext(previous);
}

// The tour: its steps on every tab, the keys, when it starts by itself and where its card goes
// (web/src/app/shared/tour.spec.ts checks the same table and hash)
void testTour() {
	using namespace tour;
	check(listingHash() == 0xEFC55A17U,
	      std::format("tour: the texts are the web app's: {:x}", listingHash()));
	auto titles = [](std::string_view tab, bool toolbar) {
		std::string out;
		for (const Step& s : steps(tab, toolbar)) {
			out += std::format("{}{}{}", out.empty() ? "" : " ", s.id, s.tab.empty() ? "" : "/");
			out += s.tab;
		}
		return out;
	};
	check(titles("sort", false) == "choose play explain edit find" &&
	          titles("structures", false) == "choose play explain edit find" &&
	          titles("grid", true) == "choose play explain edit/grid find" &&
	          titles("grid", false) == "choose play explain edit find" &&
	          titles("graph", true) == "choose play explain edit/graph find",
	      "tour: five steps, with the tab's own tools when it has them");
	const std::vector<Step> all = steps("sort", false);
	check(points(all[0], "tabs") && points(all[0], "controls") && !points(all[0], "control") &&
	          points(all[4], "corner") && !points(all[1], "tabs"),
	      "tour: what a step points at");

	check(keyMove("Enter") == Move::Next && keyMove("ArrowRight") == Move::Next &&
	          keyMove("ArrowLeft") == Move::Back && keyMove("Escape") == Move::Skip &&
	          keyMove(" ") == Move::None && keyMove("z") == Move::None && keyMove("") == Move::None,
	      "tour: the keys");
	check(moved(0, Move::Next, 5) == 1 && moved(4, Move::Next, 5) == std::nullopt &&
	          moved(3, Move::Back, 5) == 2 && moved(0, Move::Back, 5) == 0 &&
	          moved(2, Move::Skip, 5) == std::nullopt && moved(2, Move::None, 5) == 2,
	      "tour: on, back and out");

	check(starts({}) && !starts({.saved = true}), "tour: only without settings of an earlier run");
	check(!starts({.done = true}) && !starts({.saved = true, .done = true}) &&
	          starts({.saved = true, .done = false}),
	      "tour: not again once ended, again when the program was closed before its end");
	check(!starts({.keeps = false}) && !starts({.automated = true}) && !starts({.content = true}) &&
	          !starts({.keeps = false, .done = false}) && !starts({.done = false, .automated = true}) &&
	          !starts({.done = false, .content = true}),
	      "tour: never without settings, in automated runs or over opened content");

	check(parseOption("on", 5) == 0 && parseOption("off", 5) == -1 && parseOption("1", 5) == 0 &&
	          parseOption("5", 5) == 4,
	      "tour: the option on, off and a step");
	for (std::string_view bad : {"", "0", "6", "-1", "2x", "yes", "99999999999999999999"}) {
		check(parseOption(bad, 5) == std::nullopt, std::format("tour: the option {} is refused", bad));
	}

	const Rect window{0.f, 0.f, 1000.f, 700.f};
	const Rect card{0.f, 0.f, 300.f, 150.f};
	auto put = [&](std::vector<Rect> targets, Rect in) {
		const Rect r = place(targets, card, in, 10.f);
		check(r.width == card.width && r.height == card.height, "tour: the card keeps its size");
		return std::pair{r.x, r.y};
	};
	using At = std::pair<float, float>;
	check(put({}, window) == At{350.f, 275.f}, "tour: no target: the middle");
	check(put({{200.f, 0.f, 600.f, 40.f}}, window) == At{350.f, 50.f}, "tour: below a bar at the top");
	check(put({{200.f, 600.f, 600.f, 100.f}}, window) == At{350.f, 440.f}, "tour: above a bar at the bottom");
	check(put({{0.f, 40.f, 250.f, 600.f}}, window) == At{260.f, 40.f}, "tour: right of a left panel");
	check(put({{700.f, 0.f, 300.f, 700.f}}, window) == At{390.f, 10.f}, "tour: left of a right panel");
	check(put({{960.f, 0.f, 40.f, 30.f}}, window) == At{690.f, 40.f}, "tour: kept inside the window");
	check(put({{300.f, 100.f, 400.f, 60.f}, {300.f, 300.f, 400.f, 60.f}}, window) == At{350.f, 370.f},
	      "tour: beside the last target");
	check(put({{300.f, 400.f, 400.f, 60.f}, {300.f, 300.f, 400.f, 60.f}}, window) == At{350.f, 140.f},
	      "tour: not over another target");
	const Rect phone{0.f, 0.f, 320.f, 600.f};
	check(put({{5.f, 90.f, 310.f, 505.f}}, phone) == At{10.f, 10.f} &&
	          put({{5.f, 50.f, 310.f, 500.f}}, phone) == At{10.f, 440.f},
	      "tour: no room beside it: at the edge with more room");
	check(put({}, {0.f, 0.f, 200.f, 100.f}) == At{10.f, 10.f}, "tour: a window smaller than the card");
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
	testScenarios();
	testTheme();
	testPanelLayout();
	testFocus();
	testSearch();
	testTokens();
	testStatusBar();
	testSections();
	testToolbar();
	testTools();
	testContextMenuTable();
	testContextMenus();
	testTimeline();
	testStepSlider();
	testTour();
	return test::report("gui_logic_test");
}
