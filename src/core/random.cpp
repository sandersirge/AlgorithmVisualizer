#include "core/random.hpp"

#include <algorithm>
#include <numeric>

std::string_view distributionName(Distribution distribution) {
	switch (distribution) {
	case Distribution::Random:
		return "Random";
	case Distribution::NearlySorted:
		return "Nearly sorted";
	case Distribution::Reversed:
		return "Reversed";
	case Distribution::FewUnique:
		return "Few unique";
	case Distribution::Sorted:
		return "Sorted";
	}
	return "?";
}

std::vector<int> makeData(int size, Distribution distribution, std::uint64_t seed) {
	Rng rng(seed);
	std::vector<int> data(static_cast<size_t>(std::max(0, size)));
	std::iota(data.begin(), data.end(), 1);
	switch (distribution) {
	case Distribution::Random:
		rng.shuffle(std::span(data));
		break;
	case Distribution::NearlySorted:
		// A few short-distance swaps
		for (int k = 0; k < size / 10 + 1 && size > 1; k++) {
			int i = rng.uniform(0, size - 1);
			int j = std::clamp(i + rng.uniform(-3, 3), 0, size - 1);
			std::swap(data[static_cast<size_t>(i)], data[static_cast<size_t>(j)]);
		}
		break;
	case Distribution::Reversed:
		std::ranges::reverse(data);
		break;
	case Distribution::FewUnique: {
		// Four distinct heights
		for (int& value : data) {
			value = std::max(1, size * rng.uniform(1, 4) / 4);
		}
		break;
	}
	case Distribution::Sorted:
		break;
	}
	return data;
}
