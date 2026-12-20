#pragma once

#include "core/benchmark.hpp"
#include "core/settings.hpp"
#include "gui/status_bar.hpp"

#include <SFML/Graphics/Rect.hpp>

#include <format>
#include <string_view>
#include <vector>

// The sorting tab's benchmark chart: runs the chosen sorts on growing inputs (8 .. max n) and plots
// their comparisons, moves or steps on log-log axes next to n, n log n and n^2. Measuring happens a
// slice per frame, so the chart grows while the app stays responsive.
class BenchmarkView {
public:
	BenchmarkView();

	// Left panel: which algorithms, what to count, the input order and the largest n
	void controls();
	// Playback bar: progress and Run / Stop
	void bar();
	// Info panel: how to read the chart and the numbers of the highlighted algorithm
	void info(const SortAlgorithm& highlighted);
	// Measures for about `seconds` while running
	void update(double seconds);
	// The chart, drawn in an ImGui window over the drawing area
	void draw(sf::FloatRect area, const SortAlgorithm& highlighted);

	// Starts measuring again with the current choices
	void start();
	// Stops, goes on, or measures again when done (Space, as the web app)
	void toggleRunning();
	// Measures everything at once (for screenshots)
	void runToEnd();

	// For the status bar: measuring (with its progress), done, or not started
	status_bar::Info status() const {
		status_bar::Info info;
		info.state = running_                            ? status_bar::State::Benchmark
		             : benchmark_.finished() && started_ ? status_bar::State::Finished
		             : benchmark_.progress() > 0.0       ? status_bar::State::Paused
		                                                 : status_bar::State::Ready;
		info.steps = false;
		info.progress = benchmark_.progress();
		info.algorithm = std::format("Benchmark of {} sorts", chosen().size());
		info.input = std::format("n = 8 .. {}", maxSize());
		return info;
	}
	void saveSettings(Settings& settings) const;
	void loadSettings(const Settings& settings);

private:
	std::vector<const SortAlgorithm*> chosen() const;
	int maxSize() const;

	std::vector<bool> selected_; // by index in sortAlgorithms()
	BenchmarkMetric metric_ = BenchmarkMetric::Comparisons;
	int orderIndex_ = 0;   // index into ALL_DISTRIBUTIONS
	int maxSizeIndex_ = 2; // index into MAX_SIZES
	SortBenchmark benchmark_;
	bool running_ = false;
	bool started_ = false; // measured at least once (the first visit starts it)
};
