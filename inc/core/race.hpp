#pragma once

#include "core/player.hpp"
#include "core/sort_state.hpp"
#include "core/sorts.hpp"

#include <cstddef>
#include <memory>
#include <vector>

// Several sorting algorithms on the same input, run side by side on one clock. The clock counts
// operations (comparisons, swaps and writes, also to the helper arrays): one tick moves every racer
// one operation further, so the racer that does the least work finishes first. Markers (pivot,
// range, "in final place", messages) cost no time; they are shown together with the operation
// before them.
//
// Each racer keeps its own recorded run (a Player), so the race can be seeked to any tick, also
// backwards.
class SortRace {
public:
	struct Lane {
		const SortAlgorithm* algorithm = nullptr;
		std::unique_ptr<SortTracer> tracer; // read by the player's generator: declared first, destroyed last
		Player<SortState> player;
		long long recordedWork = 0; // operations in the recorded part of the run
		std::size_t scanned = 0;    // history entries counted into recordedWork
	};

	// Operations so far in a state, and whether an event is one
	static long long work(const SortState& state);
	static bool isWork(const Event& event);

	// A new race on this input (each algorithm gets a copy); the clock goes back to 0
	void start(const std::vector<const SortAlgorithm*>& algorithms, const std::vector<int>& input,
	           std::size_t limit = Player<SortState>::DEFAULT_LIMIT);
	void clear() {
		lanes_.clear();
		tick_ = 0;
	}

	std::size_t laneCount() const { return lanes_.size(); }
	const Lane& lane(std::size_t i) const { return *lanes_[i]; }

	long long tick() const { return tick_; }
	// Every racer to `tick` operations, or to its end when it needs fewer
	void seek(long long tick);

	// Records up to `budget` more events per racer, so the totals become known
	void prefetch(std::size_t budget);
	// The operations a racer needs in total, or -1 while its run is not fully recorded
	long long total(std::size_t lane) const;
	// The tick where the last racer finishes once all totals are known, else the most recorded so far
	long long length() const;
	bool lengthKnown() const;
	// True when the racer has finished at the current tick
	bool finished(std::size_t lane) const;
	// 1 for the racer that finished first, 2 for the next, ... (equal totals share a place);
	// 0 while the racer is still running
	int place(std::size_t lane) const;
	// True when the racer was stopped by the step limit (its total is not a real finish)
	bool limitReached(std::size_t lane) const { return lanes_[lane]->player.limitReached(); }

private:
	void count(Lane& lane);
	static void seekLane(Lane& lane, long long tick);

	std::vector<std::unique_ptr<Lane>> lanes_;
	long long tick_ = 0;
};
