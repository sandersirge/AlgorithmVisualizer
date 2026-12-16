#include "core/race.hpp"

#include <algorithm>

// ---- Sorting ---------------------------------------------------------------------------------------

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

long long SortRace::work(const SortState& state) {
	return state.comparisons + state.swaps + state.writes + state.auxWrites;
}

void SortRace::start(const std::vector<const SortAlgorithm*>& algorithms, const std::vector<int>& input,
                     std::size_t limit) {
	clear();
	for (const SortAlgorithm* algorithm : algorithms) {
		auto tracer = std::make_shared<SortTracer>(input);
		Generator<Event> run = algorithm->run(*tracer);
		addLane(algorithm->name, tracer, SortState::initial(input), std::move(run), limit);
	}
	seek(0); // markers before the first operation (e.g. the first range) are shown at tick 0
}

// ---- Path searches ---------------------------------------------------------------------------------

// What one path racer reads: the shared grid, its search problem and its tracer
struct PathRace::LaneData {
	std::shared_ptr<const Grid> grid;
	SearchProblem problem;
	GraphTracer tracer;

	explicit LaneData(std::shared_ptr<const Grid> g)
	    : grid(std::move(g)), problem{*grid, grid.get(), grid->start(), grid->goal()},
	      tracer(grid->nodeCount()) {}
};

bool PathRace::isWork(const Event& event) {
	switch (event.type) {
	case EventType::Reach:
		return true;
	case EventType::Mark:
		return static_cast<NodeMark>(event.value) != NodeMark::Path;
	default:
		return false;
	}
}

void PathRace::start(const std::vector<const PathAlgorithm*>& algorithms, const Grid& grid,
                     std::size_t limit) {
	clear(); // the old runs read the old grid: drop them first
	data_.clear();
	algorithms_ = algorithms;
	grid_ = std::make_shared<const Grid>(grid);
	for (const PathAlgorithm* algorithm : algorithms) {
		auto data = std::make_shared<LaneData>(grid_);
		Generator<Event> run = algorithm->run(data->tracer, data->problem);
		data_.push_back(data);
		addLane(algorithm->name, data, GraphState::initial(grid_->nodeCount()), std::move(run), limit);
	}
	seek(0);
}

const std::vector<int>& PathRace::path(std::size_t lane) const {
	return data_[lane]->tracer.path();
}

long long PathRace::pathCost(std::size_t lane) const {
	const std::vector<int>& cells = path(lane);
	if (algorithm(lane).anyAngle) {
		return anyAnglePathCost(*grid_, cells); // Theta*'s segments cost their straight lines
	}
	long long cost = 0;
	std::vector<Arc> arcs;
	for (std::size_t i = 1; i < cells.size(); i++) {
		grid_->neighbors(cells[i - 1], arcs);
		auto it = std::ranges::find(arcs, cells[i], &Arc::to);
		cost += it == arcs.end() ? 0 : it->cost;
	}
	return cost;
}
