#include "core/race.hpp"

#include <algorithm>

long long SortRace::work(const SortState& state) {
	return state.comparisons + state.swaps + state.writes + state.auxWrites;
}

bool SortRace::isWork(const Event& event) {
	switch (event.type) {
	case EventType::Compare:
	case EventType::Swap:
	case EventType::Set:
	case EventType::AuxSet:
	case EventType::CountSet:
		return true;
	default:
		return false;
	}
}

void SortRace::start(const std::vector<const SortAlgorithm*>& algorithms, const std::vector<int>& input,
                     std::size_t limit) {
	lanes_.clear();
	tick_ = 0;
	for (const SortAlgorithm* algorithm : algorithms) {
		auto lane = std::make_unique<Lane>();
		lane->algorithm = algorithm;
		lane->tracer = std::make_unique<SortTracer>(input);
		lane->player.load(SortState::initial(input), algorithm->run(*lane->tracer), limit);
		lanes_.push_back(std::move(lane));
	}
	seek(0); // markers before the first operation (e.g. the first range) are shown at tick 0
}

void SortRace::count(Lane& lane) {
	const auto& history = lane.player.history();
	for (; lane.scanned < history.size(); lane.scanned++) {
		lane.recordedWork += isWork(history[lane.scanned]) ? 1 : 0;
	}
}

// The position for a tick is canonical, so seeking there from either side shows the same state:
// after the operation that brings the count to `tick` and the markers that follow it, before the
// next operation.
void SortRace::seekLane(Lane& lane, long long tick) {
	Player<SortState>& p = lane.player;
	// Back over operations past the tick, and over trailing markers (they are applied again below)
	while (p.cursor() > 0 && (work(p.state()) > tick || !isWork(*p.current()))) {
		p.stepBack();
	}
	// Forward: operations up to the tick, then the markers after it
	while (const Event* next = p.peek()) {
		if (isWork(*next) && work(p.state()) >= tick) {
			break;
		}
		p.stepForward();
	}
}

void SortRace::seek(long long tick) {
	tick_ = std::max(0LL, tick);
	for (auto& lane : lanes_) {
		seekLane(*lane, tick_);
		count(*lane);
	}
}

void SortRace::prefetch(std::size_t budget) {
	for (auto& lane : lanes_) {
		lane->player.prefetch(budget);
		count(*lane);
	}
}

long long SortRace::total(std::size_t lane) const {
	const Lane& l = *lanes_[lane];
	return l.player.finished() ? l.recordedWork : -1;
}

bool SortRace::lengthKnown() const {
	return std::ranges::all_of(lanes_, [](const auto& lane) { return lane->player.finished(); });
}

long long SortRace::length() const {
	long long longest = 0;
	for (const auto& lane : lanes_) {
		longest = std::max(longest, lane->recordedWork);
	}
	return longest;
}

bool SortRace::finished(std::size_t lane) const {
	long long t = total(lane);
	return t >= 0 && tick_ >= t;
}

int SortRace::place(std::size_t lane) const {
	if (!finished(lane)) {
		return 0;
	}
	long long mine = total(lane);
	int faster = 0;
	for (std::size_t other = 0; other < lanes_.size(); other++) {
		long long t = total(other);
		faster += other != lane && t >= 0 && t < mine ? 1 : 0;
	}
	return faster + 1;
}
