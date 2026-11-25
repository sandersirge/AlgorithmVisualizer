#include "common.hpp"

#include <ranges>

namespace sorts {

Generator<Event> finish(SortTracer& t, int line) {
	if (t.pivotIndex() != -1) {
		co_yield t.pivot(-1, line);
	}
	if (t.rangeLo() != -1) {
		co_yield t.range(-1, -1, line);
	}
	for (int i = 0; i < t.size(); i++) {
		if (!t.isSorted(i)) {
			co_yield t.markSorted(i, line);
		}
	}
}

} // namespace sorts

namespace {

std::vector<SortAlgorithm> buildRegistry() {
	std::vector<SortAlgorithm> all;
	for (auto&& family : {sorts::exchangeSorts(), sorts::selectionSorts(), sorts::insertionSorts(),
	                      sorts::divideSorts(), sorts::distributionSorts(), sorts::noveltySorts()}) {
		all.insert(all.end(), family.begin(), family.end());
	}
	return all;
}

} // namespace

std::span<const SortAlgorithm> sortAlgorithms() {
	static const std::vector<SortAlgorithm> registry = buildRegistry();
	return registry;
}

const SortAlgorithm* findSort(std::string_view id) {
	auto all = sortAlgorithms();
	auto it = std::ranges::find(all, id, &SortAlgorithm::id);
	return it == all.end() ? nullptr : &*it;
}
