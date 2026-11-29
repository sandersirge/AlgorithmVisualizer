// The sorting race: one operation per racer per tick, seeking to any tick from either side gives the
// same states, totals and finishing places match full runs.
#include "check.hpp"
#include "core/race.hpp"
#include "core/random.hpp"
#include "core/sorts.hpp"

#include <format>
#include <string>
#include <vector>

using test::check;

namespace {

std::vector<const SortAlgorithm*> racers(std::initializer_list<std::string_view> ids) {
	std::vector<const SortAlgorithm*> result;
	for (std::string_view id : ids) {
		result.push_back(findSort(id));
	}
	return result;
}

// Operations of a full run, counted the slow way
long long fullWork(const SortAlgorithm& algorithm, const std::vector<int>& input) {
	SortTracer tracer(input);
	long long work = 0;
	for (const Event& event : algorithm.run(tracer)) {
		work += SortRace::isWork(event) ? 1 : 0;
	}
	return work;
}

void testTicks() {
	std::vector<int> input = makeData(24, Distribution::Random, 5);
	auto algorithms = racers({"bubble", "insertion", "merge", "quick"});
	SortRace race;
	race.start(algorithms, input);
	race.prefetch(10'000'000);
	check(race.lengthKnown(), "short runs are fully recorded by prefetch");

	long long longest = 0;
	for (std::size_t i = 0; i < race.laneCount(); i++) {
		long long expected = fullWork(*algorithms[i], input);
		check(race.total(i) == expected, std::format("{}: total {} = operations of a full run {}",
		                                             algorithms[i]->id, race.total(i), expected));
		longest = std::max(longest, expected);
	}
	check(race.length() == longest, "the race is as long as its slowest racer");

	// Every tick: each racer has done min(tick, total) operations
	bool exact = true;
	for (long long tick = 0; tick <= longest + 3; tick++) {
		race.seek(tick);
		for (std::size_t i = 0; i < race.laneCount(); i++) {
			exact = exact && SortRace::work(race.lane(i).player.state()) == std::min(tick, race.total(i));
		}
	}
	check(exact, "at every tick each racer has done min(tick, total) operations");

	// At the end every racer has sorted the input
	race.seek(longest);
	for (std::size_t i = 0; i < race.laneCount(); i++) {
		const auto& values = race.lane(i).player.state().values;
		check(std::ranges::is_sorted(values) && race.finished(i),
		      std::string(algorithms[i]->id) + ": sorted and finished at the end of the race");
	}
}

void testSeekBothWays() {
	std::vector<int> input = makeData(20, Distribution::Reversed, 2);
	SortRace forward;
	SortRace jumping;
	auto algorithms = racers({"selection", "heap", "counting"});
	forward.start(algorithms, input);
	jumping.start(algorithms, input);
	forward.prefetch(10'000'000);
	jumping.prefetch(10'000'000);

	// The state at a tick does not depend on where the race came from
	Rng rng(9);
	bool same = true;
	for (int k = 0; k < 300; k++) {
		long long tick = rng.uniform(0, static_cast<int>(forward.length()) + 2);
		forward.seek(0);
		for (long long t = 0; t <= tick; t++) {
			forward.seek(t); // one tick at a time from the start
		}
		jumping.seek(tick); // straight there from wherever it was
		for (std::size_t i = 0; i < forward.laneCount(); i++) {
			same = same && forward.lane(i).player.state() == jumping.lane(i).player.state() &&
			       forward.lane(i).player.cursor() == jumping.lane(i).player.cursor();
		}
	}
	check(same, "seeking to a tick from either side gives the same states");
}

void testPlaces() {
	// Sorted input: insertion sort needs n-1 comparisons, selection sort n(n-1)/2
	std::vector<int> input = makeData(30, Distribution::Sorted, 1);
	auto algorithms = racers({"selection", "insertion", "bubble"});
	SortRace race;
	race.start(algorithms, input);
	race.prefetch(10'000'000);
	check(race.place(0) == 0 && race.place(1) == 0, "nobody has a place at the start");
	race.seek(race.length());
	// insertion: 29 comparisons; bubble: 29 comparisons (stops after one pass); selection: 435
	check(race.total(1) == 29 && race.total(2) == 29,
	      "insertion and bubble sort need 29 operations on sorted input");
	check(race.place(1) == 1 && race.place(2) == 1, "equal totals share first place");
	check(race.place(0) == 3, "selection sort comes third");
	race.seek(29);
	check(race.finished(1) && race.finished(2) && !race.finished(0), "at tick 29 only the fast two are done");
}

void testLimit() {
	// Bogo sort on 7 values may need many shuffles; a tiny limit stops it
	std::vector<int> input = makeData(7, Distribution::Reversed, 1);
	SortRace race;
	race.start(racers({"bogo", "insertion"}), input, 50);
	race.prefetch(1000);
	check(race.limitReached(0), "the step limit stops a long racer");
	check(race.lengthKnown(), "a racer stopped by the limit still has a known total");
}

} // namespace

int main() {
	testTicks();
	testSeekBothWays();
	testPlaces();
	testLimit();
	return test::report("race_test");
}
