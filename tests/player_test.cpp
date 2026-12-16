// The player: lazy pulling, stepping both ways, seeking, speed and the step limit.
#include "check.hpp"
#include "core/graph.hpp"
#include "core/graph_algorithms.hpp"
#include "core/graph_tracer.hpp"
#include "core/grid.hpp"
#include "core/paths.hpp"
#include "core/player.hpp"
#include "core/random.hpp"
#include "core/sort_state.hpp"
#include "core/sorts.hpp"
#include "core/step_clock.hpp"

#include <algorithm>
#include <cmath>
#include <format>
#include <memory>
#include <vector>

using test::check;

namespace {

// Keeps the tracer alive as long as the player reads from its generator
struct Run {
	std::vector<int> input;
	std::unique_ptr<SortTracer> tracer;
	Player<SortState> player;

	Run(std::string_view id, std::vector<int> data, std::size_t limit = Player<SortState>::DEFAULT_LIMIT)
	    : input(std::move(data)), tracer(std::make_unique<SortTracer>(input)) {
		player.load(SortState::initial(input), findSort(id)->run(*tracer), limit);
	}
};

// States after each step, by replaying the whole run once
std::vector<SortState> allStates(std::string_view id, const std::vector<int>& input) {
	SortTracer tracer(input);
	std::vector<SortState> states{SortState::initial(input)};
	for (const Event& event : findSort(id)->run(tracer)) {
		states.push_back(states.back());
		apply(states.back(), event);
	}
	return states;
}

void testLazyPulling() {
	Run run("bubble", makeData(30, Distribution::Random, 7));
	check(run.player.recorded() == 0, "nothing runs before the first step");
	run.player.stepForward();
	run.player.stepForward();
	run.player.stepForward();
	check(run.player.recorded() == 3 && run.player.cursor() == 3, "three steps pull three events");
	run.player.stepBack();
	check(run.player.recorded() == 3 && run.player.cursor() == 2, "stepping back pulls nothing");
	check(run.player.prefetch(10) == 10 && run.player.cursor() == 2, "prefetch records without moving");
	check(!run.player.finished(), "not finished yet");
}

void testSteppingAndSeeking() {
	for (std::string_view id : {"bubble", "insertion", "merge", "quick"}) {
		std::vector<int> input = makeData(25, Distribution::Random, 11);
		std::vector<SortState> expected = allStates(id, input);
		Run run(id, input);
		Player<SortState>& player = run.player;

		bool same = true;
		while (player.stepForward()) {
			same = same && player.state() == expected[player.cursor()];
		}
		check(same, std::string(id) + ": every step forward matches the replay");
		check(player.finished() && player.atEnd() && player.recorded() == expected.size() - 1,
		      std::string(id) + ": finished at the end");

		same = true;
		while (player.stepBack()) {
			same = same && player.state() == expected[player.cursor()];
		}
		check(same && player.cursor() == 0, std::string(id) + ": every step back matches the replay");

		Rng rng(5);
		same = true;
		for (int k = 0; k < 200; k++) {
			auto target = static_cast<std::size_t>(rng.uniform(0, static_cast<int>(expected.size()) - 1));
			player.seek(target);
			same = same && player.cursor() == target && player.state() == expected[target];
		}
		check(same, std::string(id) + ": seek to random steps");

		player.seek(expected.size() + 100);
		check(player.cursor() == expected.size() - 1,
		      std::string(id) + ": seek past the end stops at the end");
		player.restart();
		check(player.cursor() == 0 && player.state() == expected[0], std::string(id) + ": restart");
	}
}

void testFreshPlayerSeek() {
	std::vector<int> input = makeData(20, Distribution::Reversed, 1);
	std::vector<SortState> expected = allStates("insertion", input);
	Run run("insertion", input);
	run.player.seek(50);
	check(run.player.cursor() == 50 && run.player.state() == expected[50], "seek pulls the events it needs");
	run.player.toEnd();
	check(run.player.atEnd() && run.player.state() == expected.back(), "toEnd shows the final state");
}

void testSpeed() {
	Run run("bubble", makeData(30, Distribution::Random, 3));
	Player<SortState>& player = run.player;
	// Binary fractions so the arithmetic is exact
	player.setSpeed(8);
	player.update(1.0);
	check(player.cursor() == 0, "update does nothing while paused");
	player.play();
	player.update(0.4375);
	check(player.cursor() == 3, "8 steps/s for 0.4375 s = 3.5 steps -> 3");
	player.update(0.0625);
	check(player.cursor() == 4, "the leftover half step is kept");
	player.pause();
	player.update(1.0);
	check(player.cursor() == 4, "paused again");
	player.setSpeed(1e9);
	check(player.speed() == Player<SortState>::MAX_SPEED, "speed is clamped");

	player.toEnd();
	player.play();
	check(player.playing() && player.cursor() == 0, "play at the end starts over");
	player.setSpeed(Player<SortState>::MAX_SPEED);
	for (int frame = 0; frame < 1000 && player.playing(); frame++) {
		player.update(0.1);
	}
	check(!player.playing() && player.atEnd(), "playing stops at the end");
}

void testLimit() {
	Run run("bubble", makeData(50, Distribution::Reversed, 1), 100);
	run.player.toEnd();
	check(run.player.recorded() == 100 && run.player.limitReached(), "the step limit stops long runs");

	Run small("bubble", {2, 1}, 100);
	small.player.toEnd();
	check(small.player.finished() && !small.player.limitReached(), "short runs do not hit the limit");
}

// Where the coarse steps start: 0, every event with Event::begins, and the end
std::vector<std::size_t> unitStarts(const std::vector<Event>& history) {
	std::vector<std::size_t> starts{0};
	for (std::size_t i = 1; i < history.size(); i++) {
		if (history[i].begins) {
			starts.push_back(i);
		}
	}
	starts.push_back(history.size());
	return starts;
}

void testCoarseSteps() {
	for (std::string_view id : {"bubble", "insertion", "merge", "quick", "counting"}) {
		std::vector<int> input = makeData(20, Distribution::Random, 21);
		std::vector<SortState> expected = allStates(id, input);
		Run run(id, input);
		Player<SortState>& player = run.player;
		player.toEnd();
		std::vector<std::size_t> starts = unitStarts(player.history());
		check(starts.size() > 3, std::string(id) + ": the run has several coarse steps");
		player.restart();

		std::vector<std::size_t> forward{player.cursor()};
		while (player.stepUnitForward()) {
			forward.push_back(player.cursor());
		}
		check(forward == starts, std::string(id) + ": forward coarse steps stop at every step start");
		check(player.atEnd() && player.state() == expected.back(), std::string(id) + ": and end at the end");

		std::vector<std::size_t> backward{player.cursor()};
		while (player.stepUnitBack()) {
			backward.push_back(player.cursor());
			if (player.state() != expected[player.cursor()]) {
				backward.push_back(static_cast<std::size_t>(-1)); // makes the check fail
			}
		}
		std::ranges::reverse(backward);
		check(backward == starts, std::string(id) + ": backward coarse steps retrace them");

		// From the middle of a step: back goes to its start, forward to the next start
		player.seek(starts[2] + 1);
		player.stepUnitBack();
		check(player.cursor() == starts[2], std::string(id) + ": back from inside a step goes to its start");
		player.seek(starts[2] + 1);
		player.stepUnitForward();
		check(player.cursor() == starts[3], std::string(id) + ": forward from inside goes to the next start");
	}

	// A fresh player pulls what a coarse step needs
	Run fresh("bubble", makeData(15, Distribution::Random, 2));
	check(fresh.player.stepUnitForward() && fresh.player.cursor() > 1 &&
	          fresh.player.history()[fresh.player.cursor()].begins,
	      "a coarse step on a fresh player stops before the next step start");
}

void testBreakpoints() {
	std::vector<int> input = makeData(25, Distribution::Random, 8);
	Run run("bubble", input);
	Player<SortState>& player = run.player;
	std::vector<bool> lines(7, false);
	lines[4] = true; // "swap a[j], a[j+1]"
	player.setBreakpoints(lines);
	player.setSpeed(Player<SortState>::MAX_SPEED);

	int stops = 0;
	bool allSwaps = true;
	player.play();
	for (int frame = 0; frame < 100'000 && !player.atEnd(); frame++) {
		player.update(1.0);
		if (!player.playing() && !player.atEnd()) {
			stops++;
			allSwaps = allSwaps && player.atBreakpoint() && player.current()->type == EventType::Swap &&
			           player.current()->line == 4;
			player.play();
		}
	}
	SortTracer reference(input);
	int swaps = 0;
	for (const Event& event : findSort("bubble")->run(reference)) {
		swaps += event.type == EventType::Swap;
	}
	check(allSwaps, "playing stops right after each event on the breakpoint line");
	check(stops == swaps, std::format("one stop per swap ({} stops, {} swaps)", stops, swaps));
	check(player.atEnd() && !player.atBreakpoint(), "playing still reaches the end");

	player.restart();
	player.setBreakpoints({});
	player.play();
	player.update(1.0);
	check(player.cursor() > 1000 || player.atEnd(), "without breakpoints playing does not stop");

	player.restart();
	player.setBreakpoints(lines);
	check(player.stepUnitForward() && !player.atBreakpoint(), "coarse steps ignore breakpoints");

	player.restart();
	player.play();
	for (int frame = 0; frame < 1000 && player.playing(); frame++) {
		player.update(1.0);
	}
	check(player.atBreakpoint(), "paused at a breakpoint");
	player.setBreakpoints({});
	check(!player.atBreakpoint(), "removing the breakpoint ends the breakpoint status");
}

// An algorithm has a step unit exactly when its runs mark step starts, and then it has several
template <typename Events>
void checkUnits(std::string_view id, std::string_view unit, Events&& events) {
	int begins = 0;
	int total = 0;
	for (const Event& event : events) {
		begins += event.begins;
		total++;
	}
	if (unit.empty()) {
		check(begins == 0, std::format("{}: no step unit, so no step starts ({} found)", id, begins));
	} else {
		check(begins >= 2 && begins < total,
		      std::format("{}: {} step starts ({}) in {} events", id, unit, begins, total));
	}
}

void testStepUnitsDeclared() {
	for (const SortAlgorithm& algorithm : sortAlgorithms()) {
		SortTracer t(makeData(algorithm.id == "bogo" ? 5 : 20, Distribution::Random, 4));
		checkUnits(algorithm.id, algorithm.stepUnit, algorithm.run(t));
	}
	Grid grid(15, 11);
	generateMaze(grid, MazeKind::RandomWalls, 6);
	for (const PathAlgorithm& algorithm : pathAlgorithms()) {
		GraphTracer t(grid.nodeCount());
		SearchProblem problem{grid, &grid, grid.start(), grid.goal()};
		checkUnits(algorithm.id, algorithm.stepUnit, algorithm.run(t, problem));
	}
	for (const GraphAlgorithm& algorithm : graphAlgorithms()) {
		bool directed = algorithm.kind == GraphKind::Directed;
		Graph g = makeGraph(directed ? GraphPreset::Dag : GraphPreset::Random, 9, directed, 3);
		GraphTracer t(g.nodeCount(), g.edgeCount(), algorithm.usesMatrix);
		checkUnits(algorithm.id, algorithm.stepUnit, algorithm.run(t, g));
	}
}

} // namespace

// Seeking far on a long run goes through keyframes; the states must still equal a plain replay, and
// the number of keyframes stays bounded
void testKeyframes() {
	std::vector<int> input = makeData(400, Distribution::Random, 5);
	Run run("bubble", input);
	run.player.toEnd();
	std::size_t total = run.player.recorded();
	check(total > 50'000, std::format("a long run ({} steps)", total));
	check(run.player.keyframeCount() <= Player<SortState>::MAX_KEYFRAMES, "keyframes stay bounded");
	check(run.player.keyframeSpacing() > Player<SortState>::FIRST_KEYFRAME_SPACING,
	      "the spacing grew for a long run");

	Rng rng(9);
	std::vector<std::size_t> targets{
	    0, 1, total, total - 1, run.player.keyframeSpacing(), run.player.keyframeSpacing() - 1};
	for (int i = 0; i < 40; i++) {
		targets.push_back(static_cast<std::size_t>(rng.uniform(0, static_cast<int>(total))));
	}
	// Reference states by stepping a fresh player forward one event at a time
	std::vector<std::size_t> sorted = targets;
	std::ranges::sort(sorted);
	Run reference("bubble", input);
	std::vector<std::pair<std::size_t, SortState>> expected;
	for (std::size_t step : sorted) {
		while (reference.player.cursor() < step) {
			reference.player.stepForward();
		}
		expected.emplace_back(step, reference.player.state());
	}
	bool same = true;
	for (std::size_t step : targets) {
		run.player.seek(step);
		auto it = std::ranges::find_if(expected, [step](const auto& e) { return e.first == step; });
		same = same && run.player.cursor() == step && run.player.state() == it->second;
		// A step back and forth from there still works
		if (step > 0) {
			run.player.stepBack();
			run.player.stepForward();
			same = same && run.player.state() == it->second;
		}
	}
	check(same, "seeking through keyframes gives the replayed states");
}

// Quiz mode's gate: stepping and playing stop before every swap until the gate is opened once;
// seeking is never held back
void testGate() {
	Run run("bubble", makeData(20, Distribution::Random, 3));
	run.player.setGate([](const Event& e) { return e.type == EventType::Swap; });
	while (run.player.stepForward()) {
	}
	std::size_t at = run.player.cursor();
	check(run.player.waitingAtGate() && run.player.peek()->type == EventType::Swap,
	      "stepping stops before the first swap");
	check(!run.player.stepForward() && run.player.cursor() == at, "and stays there");
	run.player.openGate();
	check(run.player.stepForward() && run.player.cursor() == at + 1 && !run.player.waitingAtGate(),
	      "an opened gate lets one event through");
	run.player.play();
	run.player.update(1000.0);
	check(!run.player.playing() && run.player.waitingAtGate() && run.player.peek()->type == EventType::Swap,
	      "playing stops before the next swap");
	std::size_t before = run.player.cursor();
	run.player.stepUnitForward();
	check(run.player.cursor() == before, "a coarse step stops at the gate too");
	run.player.seek(before + 50);
	check(run.player.cursor() == before + 50, "seeking passes the gate");
	run.player.setGate(nullptr);
	run.player.toEnd();
	check(run.player.atEnd() && !run.player.waitingAtGate(), "without a gate the run ends");
}

// The step clock: single steps animate over a fraction of a second, jumps and fast playback do not
void testStepClock() {
	Run run("bubble", makeData(20, Distribution::Random, 3));
	Player<SortState>& player = run.player;
	StepClock clock;
	auto observe = [&] { clock.observe(player.cursor(), player.jumps(), player.playing(), player.speed()); };
	auto frame = [&](double seconds) {
		clock.tick(seconds);
		observe();
	};
	frame(1.0 / 60);
	check(clock.progress() == 1.0, "a loaded run is at rest");
	std::size_t epoch = clock.epoch();

	player.stepForward();
	frame(1.0 / 60);
	check(clock.progress() == 0.0 && clock.forward() && clock.epoch() == epoch,
	      "a step by hand starts an animation");
	frame(StepClock::MAX_DURATION / 2);
	check(clock.progress() > 0.3 && clock.progress() < 0.9, "half-way after half the time");
	frame(1.0);
	check(clock.progress() == 1.0 && !clock.animating(), "and at rest afterwards");
	check(clock.strength() == 1.0, "steps by hand have full strength");

	player.stepBack();
	frame(1.0 / 60);
	check(clock.animating() && !clock.forward(), "a step back animates backwards");

	player.seek(10);
	observe();
	check(!clock.animating() && clock.epoch() == epoch + 1, "a seek lands at once and starts a new epoch");
	player.seek(11);
	observe();
	check(!clock.animating(), "even a seek of one step (the slider)");

	player.stepForward();
	player.stepForward();
	observe();
	check(!clock.animating(), "two steps in one frame land at once");

	player.setSpeed(10);
	player.play();
	player.update(0.1);
	frame(1.0 / 60);
	check(clock.animating() && std::abs(clock.duration() - 0.1) < 1e-9, "playing: a step lasts 1 / speed");
	player.setSpeed(45);
	player.update(1.5 / 45);
	frame(1.0 / 60);
	check(clock.animating() && clock.strength() > 0.0 && clock.strength() < 1.0,
	      "faster playback animates more faintly");
	player.setSpeed(200);
	player.update(1.5 / 200);
	frame(1.0 / 60);
	check(!clock.animating() && clock.strength() == 0.0, "fast playback does not animate");
	player.pause();

	clock.setEnabled(false);
	player.stepForward();
	frame(1.0 / 60);
	check(!clock.animating() && clock.strength() == 0.0, "smooth motion off: nothing animates");
	clock.setEnabled(true);

	double live = clock.liveTime();
	check(clock.liveliness() == 1.0, "idle effects run after a change");
	frame(StepClock::LIVE_SECONDS + 1.0);
	check(clock.liveliness() == 0.0 && clock.liveTime() < clock.time() && clock.liveTime() > live,
	      "and settle a while later");

	clock.hold(0.4);
	player.seek(3);
	frame(1.0);
	check(clock.progress() == 0.4 && clock.forward() && clock.holding(),
	      "a held clock stays where it was put");
	clock.hold(-1);
	check(!clock.holding() && clock.progress() == 1.0, "and runs again when let go");
}

int main() {
	testLazyPulling();
	testSteppingAndSeeking();
	testFreshPlayerSeek();
	testSpeed();
	testLimit();
	testCoarseSteps();
	testBreakpoints();
	testStepUnitsDeclared();
	testKeyframes();
	testGate();
	testStepClock();
	return test::report("player_test");
}
