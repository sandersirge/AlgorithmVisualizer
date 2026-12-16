#include "common.hpp"

#include <algorithm>
#include <cstddef>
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
	                      paths::informedSearches(), paths::gridSearches(), paths::anyAngleSearches(),
	                      paths::incrementalSearches(), paths::mazeSolvers()}) {
		all.insert(all.end(), family.begin(), family.end());
	}
	return all;
}

// The path searches, each extra after the last entry of its family (or at the end)
std::vector<PathAlgorithm> buildGridRegistry() {
	std::span<const PathAlgorithm> searches = pathAlgorithms();
	std::vector<PathAlgorithm> all(searches.begin(), searches.end());
	for (auto&& extras : {paths::beamSearches(), paths::wallFollowers(), paths::cellGraphAlgorithms()}) {
		for (const PathAlgorithm& extra : extras) {
			std::size_t at = all.size();
			for (std::size_t i = all.size(); i-- > 0;) {
				if (all[i].family == extra.family) {
					at = i + 1;
					break;
				}
			}
			all.insert(all.begin() + static_cast<std::ptrdiff_t>(at), extra);
		}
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

std::span<const PathAlgorithm> gridAlgorithms() {
	static const std::vector<PathAlgorithm> registry = buildGridRegistry();
	return registry;
}

const PathAlgorithm* findGridAlgorithm(std::string_view id) {
	auto all = gridAlgorithms();
	auto it = std::ranges::find(all, id, &PathAlgorithm::id);
	return it == all.end() ? nullptr : &*it;
}
