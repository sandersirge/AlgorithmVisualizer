#pragma once

#include <cstdint>
#include <span>
#include <string_view>
#include <utility>
#include <vector>

// A small seeded random generator (SplitMix64). std::uniform_int_distribution gives different
// numbers in libstdc++, libc++ and MSVC, so the app and the tests use this one: the same seed
// gives the same data on every platform.
class Rng {
public:
	explicit Rng(std::uint64_t seed) : state_(seed) {}

	std::uint64_t next() {
		std::uint64_t z = (state_ += 0x9E3779B97F4A7C15ULL);
		z = (z ^ (z >> 30)) * 0xBF58476D1CE4E5B9ULL;
		z = (z ^ (z >> 27)) * 0x94D049BB133111EBULL;
		return z ^ (z >> 31);
	}

	// Uniform integer in [lo, hi]
	int uniform(int lo, int hi) {
		auto span = static_cast<std::uint64_t>(static_cast<long long>(hi) - lo) + 1;
		std::uint64_t limit = UINT64_MAX - UINT64_MAX % span; // reject the uneven tail
		std::uint64_t x;
		do {
			x = next();
		} while (x >= limit);
		return static_cast<int>(lo + static_cast<long long>(x % span));
	}

	// True with the given probability
	bool chance(double probability) { return static_cast<double>(next() >> 11) * 0x1.0p-53 < probability; }

	template <typename T>
	void shuffle(std::span<T> items) {
		for (size_t i = items.size(); i > 1; i--) {
			std::swap(items[i - 1], items[static_cast<size_t>(uniform(0, static_cast<int>(i) - 1))]);
		}
	}

private:
	std::uint64_t state_;
};

// Input data for the sorting view. Values are 1..n so that bar heights fill the view.
enum class Distribution { Random, NearlySorted, Reversed, FewUnique, Sorted };

inline constexpr Distribution ALL_DISTRIBUTIONS[] = {Distribution::Random, Distribution::NearlySorted,
                                                     Distribution::Reversed, Distribution::FewUnique,
                                                     Distribution::Sorted};

std::string_view distributionName(Distribution distribution);
std::vector<int> makeData(int size, Distribution distribution, std::uint64_t seed);
