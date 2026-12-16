#include "common.hpp"

#include <algorithm>
#include <string>
#include <utility>

namespace paths {

std::vector<int> chainTo(const GraphTracer& t, int node) {
	std::vector<int> chain;
	for (int v = node; v != -1; v = t.parentOf(v)) {
		chain.push_back(v);
		if (chain.size() > static_cast<size_t>(t.nodeCount())) {
			break; // a cycle in the parents would be a bug; do not loop forever
		}
	}
	std::ranges::reverse(chain);
	return chain;
}

Generator<Event> markPath(GraphTracer& t, std::vector<int> nodes, int line) {
	t.beginStep();
	t.setPath(nodes);
	co_yield t.message("Path found: " + std::to_string(nodes.size()) + " nodes", line);
	for (int node : nodes) {
		co_yield t.mark(node, NodeMark::Path, line);
	}
}

Generator<Event> noPath(GraphTracer& t, int line) {
	t.beginStep();
	t.setPath({});
	co_yield t.message("No path: the goal cannot be reached", line);
}

} // namespace paths

namespace {

std::vector<PathAlgorithm> buildRegistry() {
	std::vector<PathAlgorithm> all;
	for (auto&& family : {paths::uninformedSearches(), paths::negativeWeightSearches(),
	                      paths::informedSearches(), paths::gridSearches(), paths::incrementalSearches()}) {
		all.insert(all.end(), family.begin(), family.end());
	}
	return all;
}

} // namespace

std::span<const PathAlgorithm> pathAlgorithms() {
	static const std::vector<PathAlgorithm> registry = buildRegistry();
	return registry;
}

const PathAlgorithm* findPath(std::string_view id) {
	auto all = pathAlgorithms();
	auto it = std::ranges::find(all, id, &PathAlgorithm::id);
	return it == all.end() ? nullptr : &*it;
}
