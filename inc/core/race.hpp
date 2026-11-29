#pragma once

#include "core/graph_state.hpp"
#include "core/graph_tracer.hpp"
#include "core/grid.hpp"
#include "core/paths.hpp"
#include "core/player.hpp"
#include "core/sort_state.hpp"
#include "core/sorts.hpp"

#include <algorithm>
#include <cstddef>
#include <memory>
#include <string_view>
#include <vector>

// Several algorithms on the same input, run side by side on one clock that counts operations: one
// tick moves every racer one operation further, so the racer that does the least work finishes
// first. What counts as an operation is up to the kind of race (isWork); everything else (markers,
// messages) costs no time and is shown together with the operation before it.
//
// Each racer keeps its own recorded run (a Player), so the race can be seeked to any tick, also
// backwards.
template <typename State>
class Race {
public:
	using IsWork = bool (*)(const Event&);

	struct Lane {
		std::string_view name;      // the algorithm's name (from a registry: lives as long as the program)
		std::shared_ptr<void> data; // what the run reads (tracer, grid, ...): declared first, destroyed last
		Player<State> player;
		std::vector<long long> workAfter{0}; // operations after the first i recorded events
	};

	explicit Race(IsWork isWork) : isWork_(isWork) {}

	void clear() {
		lanes_.clear();
		tick_ = 0;
	}

	std::size_t laneCount() const { return lanes_.size(); }
	const Lane& lane(std::size_t i) const { return *lanes_[i]; }

	long long tick() const { return tick_; }
	// Operations the racer has done at its current position
	long long work(std::size_t i) const { return lanes_[i]->workAfter[lanes_[i]->player.cursor()]; }

	// Every racer to `tick` operations, or to its end when it needs fewer
	void seek(long long tick) {
		tick_ = std::max(0LL, tick);
		for (auto& lane : lanes_) {
			seekLane(*lane, tick_);
		}
	}

	// Records up to `budget` more events per racer, so the totals become known
	void prefetch(std::size_t budget) {
		for (auto& lane : lanes_) {
			lane->player.prefetch(budget);
			count(*lane);
		}
	}

	// The operations a racer needs in total, or -1 while its run is not fully recorded
	long long total(std::size_t i) const {
		const Lane& lane = *lanes_[i];
		return lane.player.finished() ? lane.workAfter.back() : -1;
	}
	// The tick where the last racer finishes once all totals are known, else the most recorded so far
	long long length() const {
		long long longest = 0;
		for (const auto& lane : lanes_) {
			longest = std::max(longest, lane->workAfter.back());
		}
		return longest;
	}
	bool lengthKnown() const {
		return std::ranges::all_of(lanes_, [](const auto& lane) { return lane->player.finished(); });
	}
	// True when the racer has finished at the current tick
	bool finished(std::size_t i) const {
		long long t = total(i);
		return t >= 0 && tick_ >= t;
	}
	// 1 for the racer that finished first, 2 for the next, ... (equal totals share a place);
	// 0 while the racer is still running
	int place(std::size_t i) const {
		if (!finished(i)) {
			return 0;
		}
		long long mine = total(i);
		int faster = 0;
		for (std::size_t other = 0; other < lanes_.size(); other++) {
			long long t = total(other);
			faster += other != i && t >= 0 && t < mine ? 1 : 0;
		}
		return faster + 1;
	}
	// True when the racer was stopped by the step limit (its total is not a real finish)
	bool limitReached(std::size_t i) const { return lanes_[i]->player.limitReached(); }

protected:
	// Adds a racer; `data` keeps alive what `run` reads
	void addLane(std::string_view name, std::shared_ptr<void> data, State initial, Generator<Event> run,
	             std::size_t limit) {
		auto lane = std::make_unique<Lane>();
		lane->name = name;
		lane->data = std::move(data);
		lane->player.load(std::move(initial), std::move(run), limit);
		lanes_.push_back(std::move(lane));
	}

private:
	// Extends workAfter over newly recorded events
	void count(Lane& lane) const {
		const auto& history = lane.player.history();
		while (lane.workAfter.size() <= history.size()) {
			std::size_t i = lane.workAfter.size() - 1;
			lane.workAfter.push_back(lane.workAfter.back() + (isWork_(history[i]) ? 1 : 0));
		}
	}

	// The position for a tick is canonical, so seeking there from either side shows the same state:
	// after the operation that brings the count to `tick` and the markers that follow it, before the
	// next operation.
	void seekLane(Lane& lane, long long tick) const {
		Player<State>& p = lane.player;
		count(lane);
		auto done = [&] { return lane.workAfter[p.cursor()]; };
		// Back over operations past the tick, and over trailing markers (they are applied again below)
		while (p.cursor() > 0 && (done() > tick || !isWork_(*p.current()))) {
			p.stepBack();
		}
		// Forward: operations up to the tick, then the markers after it
		while (const Event* next = p.peek()) {
			count(lane); // peek may have recorded a new event
			if (isWork_(*next) && done() >= tick) {
				break;
			}
			p.stepForward();
		}
		count(lane);
	}

	IsWork isWork_;
	std::vector<std::unique_ptr<Lane>> lanes_;
	long long tick_ = 0;
};

// Sorting algorithms on the same array. An operation is a comparison, a swap or a write (also to
// the helper arrays); pivot, range, "in final place" and messages are free.
class SortRace : public Race<SortState> {
public:
	SortRace() : Race(&isWork) {}

	static bool isWork(const Event& event);
	// Operations in a state (the same count as Race::work for a lane in that state)
	static long long work(const SortState& state);

	// A new race on this input (each algorithm gets a copy); the clock goes back to 0
	void start(const std::vector<const SortAlgorithm*>& algorithms, const std::vector<int>& input,
	           std::size_t limit = Player<SortState>::DEFAULT_LIMIT);
};

// Path searches on the same grid. An operation touches a cell: reaching it (discovering it or
// finding a cheaper way to it), visiting it, scanning it (jump point search) or forgetting it (a
// new IDA* round). Marking the found path is free.
class PathRace : public Race<GraphState> {
public:
	PathRace() : Race(&isWork) {}

	static bool isWork(const Event& event);

	// A new race on a copy of this grid; the clock goes back to 0
	void start(const std::vector<const PathAlgorithm*>& algorithms, const Grid& grid,
	           std::size_t limit = Player<GraphState>::DEFAULT_LIMIT);

	const PathAlgorithm& algorithm(std::size_t lane) const { return *algorithms_[lane]; }
	// The path the racer found (empty while searching, or when there is none)
	const std::vector<int>& path(std::size_t lane) const;
	const Grid& grid() const { return *grid_; }
	// The cost of the racer's path on the grid (sum of its moves), 0 without a path
	long long pathCost(std::size_t lane) const;

private:
	struct LaneData;
	std::shared_ptr<const Grid> grid_ = std::make_shared<const Grid>(2, 2);
	std::vector<const PathAlgorithm*> algorithms_;
	std::vector<std::shared_ptr<LaneData>> data_;
};
