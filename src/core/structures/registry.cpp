#include "common.hpp"

#include <algorithm>
#include <iterator>
#include <ranges>

namespace {

std::vector<DataStructure> makeRegistry() {
	std::vector<DataStructure> all;
	for (auto family : {structures::heapStructures, structures::searchTreeStructures,
	                    structures::hashStructures, structures::disjointSetStructures}) {
		std::ranges::move(family(), std::back_inserter(all));
	}
	return all;
}

} // namespace

std::span<const DataStructure> dataStructures() {
	static const std::vector<DataStructure> ALL = makeRegistry();
	return ALL;
}

const DataStructure* findDataStructure(std::string_view id) {
	auto all = dataStructures();
	auto it = std::ranges::find(all, id, &DataStructure::id);
	return it == all.end() ? nullptr : &*it;
}
