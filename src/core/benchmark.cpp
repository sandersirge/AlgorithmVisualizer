#include "core/benchmark.hpp"

#include <cmath>
#include <format>
#include <utility>

void SortCounts::add(const Event& event) {
	steps++;
	switch (event.type) {
	case EventType::Compare:
		comparisons++;
		break;
	case EventType::Swap:
		swaps++;
		break;
	case EventType::Set:
		writes++;
		break;
	case EventType::AuxSet:
	case EventType::CountSet:
		helperWrites++;
		break;
	default:
		break;
	}
}

std::string_view metricName(BenchmarkMetric metric) {
	switch (metric) {
	case BenchmarkMetric::Comparisons:
		return "comparisons";
	case BenchmarkMetric::Moves:
		return "swaps and writes";
	case BenchmarkMetric::Steps:
		return "all steps";
	}
	return "";
}

long long metricValue(const SortCounts& counts, BenchmarkMetric metric) {
	switch (metric) {
	case BenchmarkMetric::Comparisons:
		return counts.comparisons;
	case BenchmarkMetric::Moves:
		return counts.swaps + counts.writes + counts.helperWrites;
	case BenchmarkMetric::Steps:
		return counts.steps;
	}
	return 0;
}

std::vector<int> benchmarkSizes(int maxSize) {
	std::vector<int> sizes;
	for (int k = 0;; k++) {
		// 8 * sqrt(2)^k, rounded; the powers of two come out exact
		int size = static_cast<int>(std::lround(8.0 * std::pow(2.0, k / 2.0)));
		if (size > maxSize) {
			break;
		}
		sizes.push_back(size);
	}
	return sizes;
}

std::string shortCount(double value) {
	double magnitude = std::abs(value);
	if (magnitude < 999.5) {
		return std::format("{:.0f}", value);
	}
	const char* suffixes[] = {"k", "M", "G", "T"};
	int index = -1;
	// 999.5k would print as "1000k": go on to the next unit
	while (magnitude >= 999.5 && index < 3) {
		magnitude /= 1000;
		value /= 1000;
		index++;
	}
	// One decimal below 10 ("4.3k", but "1k" rather than "1.0k"), none above ("12k")
	if (magnitude < 9.95) {
		std::string text = std::format("{:.1f}", value);
		if (text.ends_with(".0")) {
			text.resize(text.size() - 2);
		}
		return text + suffixes[index];
	}
	return std::format("{:.0f}{}", value, suffixes[index]);
}

SortBenchmark::SortBenchmark(const std::vector<const SortAlgorithm*>& algorithms, std::vector<int> sizes,
                             Distribution distribution, std::uint64_t seed, long long limit)
    : sizes_(std::move(sizes)), distribution_(distribution), seed_(seed), limit_(limit) {
	for (const SortAlgorithm* algorithm : algorithms) {
		series_.push_back({algorithm, {}, 0});
	}
	// All algorithms at one size before the next size: the chart fills from left to right
	for (int size : sizes_) {
		for (std::size_t s = 0; s < series_.size(); s++) {
			jobs_.push_back({s, size});
		}
	}
	next_ = 0;
	startNext();
}

SortBenchmark::SortBenchmark(SortBenchmark&&) noexcept = default;
SortBenchmark& SortBenchmark::operator=(SortBenchmark&& other) noexcept {
	if (this != &other) {
		generator_ = {}; // reads the old tracer: drop it first
		series_ = std::move(other.series_);
		sizes_ = std::move(other.sizes_);
		distribution_ = other.distribution_;
		seed_ = other.seed_;
		limit_ = other.limit_;
		jobs_ = std::move(other.jobs_);
		next_ = other.next_;
		tracer_ = std::move(other.tracer_); // the generator keeps pointing at the same tracer object
		generator_ = std::move(other.generator_);
		counts_ = other.counts_;
		other.next_ = other.jobs_.size();
	}
	return *this;
}

SortBenchmark::~SortBenchmark() {
	generator_ = {}; // before the tracer it reads
}

// Starts the next job that is still needed. Returns false when there is none.
bool SortBenchmark::startNext() {
	generator_ = {};
	while (next_ < jobs_.size() && series_[jobs_[next_].series].stoppedAt != 0) {
		next_++; // this algorithm already hit the limit at a smaller size
	}
	if (next_ >= jobs_.size()) {
		tracer_.reset();
		return false;
	}
	const Job& job = jobs_[next_];
	tracer_ = std::make_unique<SortTracer>(makeData(job.size, distribution_, seed_));
	generator_ = series_[job.series].algorithm->run(*tracer_);
	counts_ = {};
	return true;
}

bool SortBenchmark::run(long long events) {
	for (long long done = 0; done < events && !finished();) {
		std::optional<Event> event = generator_.next();
		if (!event) {
			Series& series = series_[jobs_[next_].series];
			series.points.push_back({jobs_[next_].size, counts_});
			next_++;
			startNext();
			continue;
		}
		counts_.add(*event);
		done++;
		if (counts_.steps >= limit_) {
			series_[jobs_[next_].series].stoppedAt = jobs_[next_].size;
			next_++;
			startNext();
		}
	}
	return !finished();
}

double SortBenchmark::progress() const {
	return jobs_.empty() ? 1.0 : static_cast<double>(next_) / static_cast<double>(jobs_.size());
}

std::string SortBenchmark::current() const {
	if (finished()) {
		return {};
	}
	const Job& job = jobs_[next_];
	return std::format("{}, n = {}", series_[job.series].algorithm->name, job.size);
}
