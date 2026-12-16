#include "common.hpp"

#include <algorithm>
#include <numeric>
#include <utility>

namespace graphs {

Components::Components(int nodes)
    : parent_(static_cast<size_t>(nodes)), members_(static_cast<size_t>(nodes)), count_(nodes) {
	std::iota(parent_.begin(), parent_.end(), 0);
	for (int i = 0; i < nodes; i++) {
		members_[static_cast<size_t>(i)] = {i};
	}
}

int Components::find(int node) {
	while (parent_[static_cast<size_t>(node)] != node) {
		node = parent_[static_cast<size_t>(node)];
	}
	return node;
}

int Components::merge(int a, int b, std::vector<int>& moved) {
	moved.clear();
	int ra = find(a);
	int rb = find(b);
	if (ra == rb) {
		return ra;
	}
	// The smaller set joins the larger one
	if (members_[static_cast<size_t>(ra)].size() < members_[static_cast<size_t>(rb)].size()) {
		std::swap(ra, rb);
	}
	moved = std::move(members_[static_cast<size_t>(rb)]);
	members_[static_cast<size_t>(rb)].clear();
	auto& target = members_[static_cast<size_t>(ra)];
	target.insert(target.end(), moved.begin(), moved.end());
	parent_[static_cast<size_t>(rb)] = ra;
	count_--;
	return ra;
}

} // namespace graphs

namespace {

std::vector<GraphAlgorithm> buildRegistry() {
	std::vector<GraphAlgorithm> all;
	for (auto&& family :
	     {graphs::allPairsAlgorithms(), graphs::spanningTreeAlgorithms(), graphs::directedGraphAlgorithms(),
	      graphs::connectivityAlgorithms(), graphs::eulerAlgorithms(), graphs::colouringAlgorithms(),
	      graphs::tspAlgorithms(), graphs::flowAlgorithms()}) {
		all.insert(all.end(), family.begin(), family.end());
	}
	return all;
}

} // namespace

std::span<const GraphAlgorithm> graphAlgorithms() {
	static const std::vector<GraphAlgorithm> registry = buildRegistry();
	return registry;
}

const GraphAlgorithm* findGraphAlgorithm(std::string_view id) {
	auto all = graphAlgorithms();
	auto it = std::ranges::find(all, id, &GraphAlgorithm::id);
	return it == all.end() ? nullptr : &*it;
}
