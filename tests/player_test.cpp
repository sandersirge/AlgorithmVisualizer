// The player: lazy pulling, stepping both ways, seeking, speed and the step limit.
#include "check.hpp"
#include "core/player.hpp"
#include "core/random.hpp"
#include "core/sort_state.hpp"
#include "core/sorts.hpp"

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

} // namespace

int main() {
	testLazyPulling();
	testSteppingAndSeeking();
	testFreshPlayerSeek();
	testSpeed();
	testLimit();
	return test::report("player_test");
}
