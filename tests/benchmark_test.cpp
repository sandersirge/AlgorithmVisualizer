// The sorting benchmark: counts match a replay of the events, sizes, the per-run limit, progress,
// and the short number format of the chart axes.
#include "check.hpp"
#include "core/benchmark.hpp"
#include "core/sort_state.hpp"

#include <format>
#include <string>
#include <vector>

using test::check;

namespace {

void testSizes() {
	check(benchmarkSizes(2048) ==
	          std::vector<int>{8, 11, 16, 23, 32, 45, 64, 91, 128, 181, 256, 362, 512, 724, 1024, 1448, 2048},
	      "sizes from 8, sqrt(2) apart, powers of two exact");
	check(benchmarkSizes(100).back() == 91, "sizes stop at the maximum");
	check(benchmarkSizes(5).empty(), "no sizes below 8");
}

void testShortCount() {
	check(shortCount(0) == "0" && shortCount(950) == "950", "small numbers as they are");
	check(shortCount(4321) == "4.3k" && shortCount(12'345) == "12k", "thousands");
	check(shortCount(1'234'567) == "1.2M" && shortCount(999'999) == "1M" && shortCount(1000) == "1k",
	      "millions, whole numbers without a decimal");
	check(shortCount(9'960) == "10k", "rounding to 10 drops the decimal");
}

void testCountsMatchReplay() {
	std::vector<const SortAlgorithm*> algorithms;
	for (const SortAlgorithm& algorithm : sortAlgorithms()) {
		if (algorithm.id != "bogo") {
			algorithms.push_back(&algorithm);
		}
	}
	std::vector<int> sizes{8, 16, 40};
	SortBenchmark benchmark(algorithms, sizes, Distribution::Random, 7);
	while (benchmark.run(10'000)) {
	}
	check(benchmark.finished() && benchmark.progress() == 1.0 && benchmark.current().empty(), "finishes");
	for (const SortBenchmark::Series& series : benchmark.series()) {
		std::string id(series.algorithm->id);
		check(series.points.size() == sizes.size() && series.stoppedAt == 0, id + ": a point per size");
		for (const SortBenchmark::Point& point : series.points) {
			std::vector<int> input = makeData(point.size, Distribution::Random, 7);
			SortTracer tracer(input);
			SortState state = SortState::initial(input);
			long long steps = 0;
			for (const Event& event : series.algorithm->run(tracer)) {
				apply(state, event);
				steps++;
			}
			const SortCounts& c = point.counts;
			check(c.comparisons == state.comparisons && c.swaps == state.swaps && c.writes == state.writes &&
			          c.helperWrites == state.auxWrites && c.steps == steps,
			      std::format("{} n = {}: counts match the replay", id, point.size));
		}
	}
}

void testLimit() {
	const SortAlgorithm* bubble = findSort("bubble");
	const SortAlgorithm* merge = findSort("merge");
	// Bubble sort needs ~n^2/2 comparisons: at n = 64 about 2000 events, more than the limit
	SortBenchmark benchmark({bubble, merge}, benchmarkSizes(256), Distribution::Reversed, 1, 1500);
	while (benchmark.run(100)) {
	}
	const auto& bubbleSeries = benchmark.series()[0];
	const auto& mergeSeries = benchmark.series()[1];
	check(bubbleSeries.stoppedAt > 0 && bubbleSeries.stoppedAt <= 64, "the slow sort stops at the limit");
	check(!bubbleSeries.points.empty() && bubbleSeries.points.back().size < bubbleSeries.stoppedAt,
	      "its points end below the size that hit the limit");
	bool underLimit = true;
	for (const auto& point : bubbleSeries.points) {
		underLimit = underLimit && point.counts.steps < 1500;
	}
	check(underLimit, "kept points are under the limit");
	check(mergeSeries.stoppedAt == 0 || mergeSeries.stoppedAt > bubbleSeries.stoppedAt,
	      "the fast sort goes on after the slow one stopped");
}

void testIncremental() {
	SortBenchmark benchmark({findSort("insertion")}, {8, 16, 32}, Distribution::Random, 3);
	double last = benchmark.progress();
	bool monotone = true;
	int calls = 0;
	while (benchmark.run(7)) {
		monotone = monotone && benchmark.progress() >= last && !benchmark.current().empty();
		last = benchmark.progress();
		calls++;
	}
	check(monotone && calls > 10, "small slices of work, progress never goes back");
	SortBenchmark empty;
	check(empty.finished() && !empty.run(100) && empty.progress() == 1.0, "an empty benchmark is done");

	// Moving a benchmark in the middle of a run keeps it working
	SortBenchmark moving({findSort("merge"), findSort("quick")}, {32, 64}, Distribution::Random, 5);
	moving.run(50);
	SortBenchmark moved = std::move(moving);
	while (moved.run(1000)) {
	}
	check(moved.series()[0].points.size() == 2 && moved.series()[1].points.size() == 2,
	      "a moved benchmark finishes");
}

void testMetrics() {
	SortCounts c{.comparisons = 5, .swaps = 2, .writes = 3, .helperWrites = 4, .steps = 20};
	check(metricValue(c, BenchmarkMetric::Comparisons) == 5 && metricValue(c, BenchmarkMetric::Moves) == 9 &&
	          metricValue(c, BenchmarkMetric::Steps) == 20,
	      "metric values");
}

} // namespace

int main() {
	testSizes();
	testShortCount();
	testCountsMatchReplay();
	testLimit();
	testIncremental();
	testMetrics();
	return test::report("benchmark_test");
}
