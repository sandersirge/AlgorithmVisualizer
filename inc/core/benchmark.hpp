#pragma once

#include "core/generator.hpp"
#include "core/random.hpp"
#include "core/sort_tracer.hpp"
#include "core/sorts.hpp"

#include <cstddef>
#include <memory>
#include <string>
#include <vector>

// The work one sorting run did, counted from its events like SortState counts them
struct SortCounts {
	long long comparisons = 0;
	long long swaps = 0;
	long long writes = 0;       // into the array (Set events)
	long long helperWrites = 0; // into aux and counts
	long long steps = 0;        // all events

	void add(const Event& event);
	bool operator==(const SortCounts&) const = default;
};

// What the benchmark chart plots
enum class BenchmarkMetric { Comparisons, Moves, Steps };
inline constexpr BenchmarkMetric ALL_METRICS[] = {BenchmarkMetric::Comparisons, BenchmarkMetric::Moves,
                                                  BenchmarkMetric::Steps};
std::string_view metricName(BenchmarkMetric metric);
// Comparisons; swaps + writes + helper writes; or every step
long long metricValue(const SortCounts& counts, BenchmarkMetric metric);

// Input sizes from 8 up to at most maxSize, about sqrt(2) apart (8, 11, 16, 23, 32, 45, 64, ...)
std::vector<int> benchmarkSizes(int maxSize);

// "950", "4.3k", "12k", "1.2M": short numbers for chart axes
std::string shortCount(double value);

// Runs sorting algorithms on random inputs of growing size and counts their work, a little at a
// time (run() does a bounded amount), so a window stays responsive while it measures. Every
// algorithm sees the same input for a size. A run that needs more than `limit` events stops the
// algorithm's series: the larger sizes would take even longer.
class SortBenchmark {
public:
	static constexpr long long DEFAULT_LIMIT = 4'000'000;

	struct Point {
		int size;
		SortCounts counts;
	};
	struct Series {
		const SortAlgorithm* algorithm;
		std::vector<Point> points; // finished runs, by size
		int stoppedAt = 0;         // the size whose run hit the limit, 0 = none
	};

	SortBenchmark() = default;
	SortBenchmark(const std::vector<const SortAlgorithm*>& algorithms, std::vector<int> sizes,
	              Distribution distribution, std::uint64_t seed, long long limit = DEFAULT_LIMIT);
	SortBenchmark(SortBenchmark&&) noexcept;
	SortBenchmark& operator=(SortBenchmark&&) noexcept;
	~SortBenchmark();

	// Processes up to `events` events. Returns false when everything is measured.
	bool run(long long events);
	bool finished() const { return next_ >= jobs_.size(); }
	// 0..1, by the number of runs done (slow sorts make it uneven)
	double progress() const;
	const std::vector<Series>& series() const { return series_; }
	const std::vector<int>& sizes() const { return sizes_; }
	Distribution distribution() const { return distribution_; }
	// The run being measured now ("Merge sort, n = 512"), empty when finished
	std::string current() const;

private:
	struct Job {
		std::size_t series;
		int size;
	};
	bool startNext();

	std::vector<Series> series_;
	std::vector<int> sizes_;
	Distribution distribution_ = Distribution::Random;
	std::uint64_t seed_ = 1;
	long long limit_ = DEFAULT_LIMIT;
	std::vector<Job> jobs_; // every (algorithm, size), smallest sizes first
	std::size_t next_ = 0;  // the job being measured

	// The run in progress. The generator reads the tracer, so it is declared after it (and destroyed
	// before it).
	std::unique_ptr<SortTracer> tracer_;
	Generator<Event> generator_;
	SortCounts counts_;
};
