// Sorts that do not compare values: they count keys or digits and place values by the counts.
// The counts array is drawn below the bars; aux holds the values while they are redistributed.
#include "common.hpp"

#include <algorithm>
#include <array>
#include <cmath>
#include <string>
#include <vector>

namespace sorts {
namespace {

// Coroutine parameters are copied into the coroutine frame only when passed by value: `lines` must
// not be a reference, since callers pass a temporary that is gone after the first co_yield.
// Stable distribution of a[lo..hi] by bucket(value), which must be in [0, buckets):
// count, prefix sums, place from the right into aux, copy back. Leaves counts[b] = start of bucket b.
template <typename Bucket>
Generator<Event> distribute(SortTracer& t, int lo, int hi, int buckets, Bucket bucket,
                            std::array<int, 5> lines, bool phases) {
	// With phases, each of count / prefix sums / place / copy back starts a coarse step
	auto phase = [&t, phases] {
		if (phases) {
			t.beginStep();
		}
	};
	phase();
	for (int b = 0; b < buckets; b++) {
		if (t.countAt(b) != 0) {
			co_yield t.setCount(b, 0, lines[0]);
		}
	}
	for (int i = lo; i <= hi; i++) {
		int b = bucket(t.at(i));
		co_yield t.setCount(b, t.countAt(b) + 1, lines[1], i);
	}
	// counts[b] = index just after bucket b
	phase();
	int end = lo;
	for (int b = 0; b < buckets; b++) {
		end += t.countAt(b);
		co_yield t.setCount(b, end, lines[2]);
	}
	phase();
	for (int i = hi; i >= lo; i--) {
		int b = bucket(t.at(i));
		int position = t.countAt(b) - 1;
		co_yield t.setCount(b, position, lines[3], i);
		co_yield t.setAux(position, t.at(i), lines[3], i);
	}
	phase();
	for (int i = lo; i <= hi; i++) {
		co_yield t.set(i, t.auxAt(i), lines[4], i);
	}
}

Generator<Event> countingSort(SortTracer& t) {
	int keys = t.maxKey() + 1;
	YIELD_FROM(distribute(
	    t, 0, t.size() - 1, keys, [&t](int value) { return t.key(value); }, {0, 0, 1, 2, 3}, true));
	YIELD_FROM(finish(t));
}

int digitOf(int key, int exp) {
	return key / exp % 10;
}

// LSD radix sort in any base: one stable counting pass per digit, the least significant first.
// phases: count / prefix sums / place / copy back are coarse steps too (base 256 often has one pass).
Generator<Event> radixLsd(SortTracer& t, int base, bool phases = false) {
	// The counts array has max(16, largest key + 1, n) entries. No digit is larger than the largest
	// key, so base 256 uses only the buckets that fit (the rest would stay empty).
	int buckets = std::min(base, static_cast<int>(t.counts().size()));
	for (long long exp = 1; t.maxKey() / exp > 0; exp *= base) {
		t.beginStep();
		co_yield t.message("sorting by the digit worth " + std::to_string(exp) +
		                       (base == 10 ? "" : " (base " + std::to_string(base) + ")"),
		                   0);
		YIELD_FROM(distribute(
		    t, 0, t.size() - 1, buckets,
		    [&t, exp, base](int value) { return static_cast<int>(t.key(value) / exp % base); },
		    {1, 2, 3, 4, 5}, phases));
	}
}

Generator<Event> radixLsdSort(SortTracer& t) {
	YIELD_FROM(radixLsd(t, 10));
	YIELD_FROM(finish(t));
}

Generator<Event> radixLsdSort2(SortTracer& t) {
	YIELD_FROM(radixLsd(t, 2));
	YIELD_FROM(finish(t));
}

Generator<Event> radixLsdSort16(SortTracer& t) {
	YIELD_FROM(radixLsd(t, 16));
	YIELD_FROM(finish(t));
}

Generator<Event> radixLsdSort256(SortTracer& t) {
	YIELD_FROM(radixLsd(t, 256, true));
	YIELD_FROM(finish(t));
}

Generator<Event> radixMsd(SortTracer& t, int lo, int hi, int exp) {
	if (hi <= lo || exp == 0) {
		co_return;
	}
	t.beginStep();
	co_yield t.call(0, lo, hi, exp, 0);
	co_yield t.range(lo, hi, 0);
	YIELD_FROM(distribute(
	    t, lo, hi, 10, [&t, exp](int value) { return digitOf(t.key(value), exp); }, {2, 2, 3, 4, 4}, false));
	// counts[d] is now the start of digit d's bucket; the recursion overwrites counts, so copy them
	std::vector<int> starts(10);
	for (int d = 0; d < 10; d++) {
		starts[static_cast<size_t>(d)] = t.countAt(d);
	}
	for (int d = 0; d < 10; d++) {
		int start = starts[static_cast<size_t>(d)];
		int end = d == 9 ? hi : starts[static_cast<size_t>(d) + 1] - 1;
		YIELD_FROM(radixMsd(t, start, end, exp / 10));
	}
	co_yield t.ret(5);
}

Generator<Event> radixMsdSort(SortTracer& t) {
	int exp = 1;
	while (t.maxKey() / exp >= 10) {
		exp *= 10;
	}
	YIELD_FROM(radixMsd(t, 0, t.size() - 1, exp));
	YIELD_FROM(finish(t));
}

Generator<Event> bucketSort(SortTracer& t) {
	int n = t.size();
	int buckets = std::max(1, static_cast<int>(std::lround(std::sqrt(static_cast<double>(n)))));
	long long range = static_cast<long long>(t.maxKey()) + 1;
	auto bucketOf = [&t, buckets, range](int value) {
		return static_cast<int>(static_cast<long long>(t.key(value)) * buckets / range);
	};
	co_yield t.message(std::to_string(buckets) + " buckets", 0);
	YIELD_FROM(distribute(t, 0, n - 1, buckets, bucketOf, {1, 1, 2, 3, 4}, true));
	std::vector<int> starts(static_cast<size_t>(buckets));
	for (int b = 0; b < buckets; b++) {
		starts[static_cast<size_t>(b)] = t.countAt(b);
	}
	for (int b = 0; b < buckets; b++) {
		int start = starts[static_cast<size_t>(b)];
		int end = b == buckets - 1 ? n - 1 : starts[static_cast<size_t>(b) + 1] - 1;
		if (end > start) {
			t.beginStep();
			co_yield t.range(start, end, 5);
			YIELD_FROM(insertionRange(t, start, end, 5, 5, 5));
		}
	}
	YIELD_FROM(finish(t));
}

// Bead sort (gravity sort): every value is a row of beads on vertical rods, one bead on each of the
// first `value` rods. The beads fall, so rod r holds as many beads as there are values > r
// (counts[r]); the rows read from the bottom are then the values in order. Only for non-negative
// integers, and it writes back the widths it reads, not the original values (rebuildsValues).
Generator<Event> beadSort(SortTracer& t) {
	int n = t.size();
	for (int i = 0; i < n; i++) {
		t.beginStep();
		for (int rod = 0; rod < t.keyAt(i); rod++) {
			co_yield t.setCount(rod, t.countAt(rod) + 1, 0, i);
		}
	}
	// Take the rows off from the bottom. Rods are never taller than the ones on their left, so a row
	// is the run of rods that still hold beads; counts[maxKey] is 0, which ends the run.
	for (int row = 0; row < n; row++) {
		t.beginStep();
		int width = 0;
		while (t.countAt(width) > 0) {
			co_yield t.setCount(width, t.countAt(width) - 1, 1);
			width++;
		}
		co_yield t.set(n - 1 - row, width, 2);
		co_yield t.markSorted(n - 1 - row, 2);
	}
	YIELD_FROM(finish(t));
}

} // namespace

std::vector<SortAlgorithm> distributionSorts() {
	return {
	    {
	        .id = "counting",
	        .name = "Counting sort",
	        .family = "Distribution",
	        .description =
	            "Counts how often each value occurs (lower strip), turns the counts into positions "
	            "with prefix sums and places every value directly at its position. No comparisons; "
	            "k is the largest value.",
	        .pseudocode = {"for each value v: counts[v]++", "prefix sums: counts[v] = end of v's block",
	                       "for i = n-1 down to 0: aux[--counts[a[i]]] = a[i]", "copy aux back to a"},
	        .complexity = {"O(n + k)", "O(n + k)", "O(n + k)", "O(n + k)"},
	        .stable = true,
	        .inPlace = false,
	        .usesAux = true,
	        .usesCounts = true,
	        .maxSize = 2000,
	        .stepUnit = "phase",
	        .run = countingSort,
	    },
	    {
	        .id = "radix_lsd",
	        .name = "Radix sort (LSD)",
	        .family = "Distribution",
	        .description = "Sorts by the last decimal digit, then the tens, then the hundreds, each pass a "
	                       "stable counting sort on one digit. Because each pass is stable, the order of the "
	                       "earlier digits survives. d = number of digits.",
	        .pseudocode = {"for exp = 1, 10, 100, ... (while max / exp > 0):", "  counts[0..9] = 0",
	                       "  for each a[i]: counts[digit(a[i], exp)]++", "  prefix sums over counts",
	                       "  for i = n-1 down to 0: aux[--counts[digit]] = a[i]", "  copy aux back to a"},
	        .complexity = {"O(d n)", "O(d n)", "O(d n)", "O(n + 10)"},
	        .stable = true,
	        .inPlace = false,
	        .usesAux = true,
	        .usesCounts = true,
	        .maxSize = 2000,
	        .stepUnit = "digit",
	        .run = radixLsdSort,
	    },
	    {
	        .id = "radix_lsd_2",
	        .name = "Radix sort (LSD, base 2)",
	        .family = "Distribution",
	        .description = "LSD radix sort on binary digits: each pass splits the values by one bit, zeros "
	                       "before ones, keeping their order. Ten passes for keys up to 999 (against three "
	                       "in base 10), but only two buckets each.",
	        .pseudocode = {"for exp = 1, 2, 4, ... (while max / exp > 0):", "  counts[0..1] = 0",
	                       "  for each a[i]: counts[bit(a[i], exp)]++", "  prefix sums over counts",
	                       "  for i = n-1 down to 0: aux[--counts[bit]] = a[i]", "  copy aux back to a"},
	        .complexity = {"O(b n)", "O(b n)", "O(b n)", "O(n + 2)"},
	        .stable = true,
	        .inPlace = false,
	        .usesAux = true,
	        .usesCounts = true,
	        .maxSize = 2000,
	        .stepUnit = "bit",
	        .run = radixLsdSort2,
	    },
	    {
	        .id = "radix_lsd_16",
	        .name = "Radix sort (LSD, base 16)",
	        .family = "Distribution",
	        .description = "LSD radix sort on hexadecimal digits: 16 buckets per pass, so keys up to 999 "
	                       "need only three passes. Real implementations use base 256 (one byte per pass).",
	        .pseudocode = {"for exp = 1, 16, 256, ... (while max / exp > 0):", "  counts[0..15] = 0",
	                       "  for each a[i]: counts[hexdigit(a[i], exp)]++", "  prefix sums over counts",
	                       "  for i = n-1 down to 0: aux[--counts[digit]] = a[i]", "  copy aux back to a"},
	        .complexity = {"O(d n)", "O(d n)", "O(d n)", "O(n + 16)"},
	        .stable = true,
	        .inPlace = false,
	        .usesAux = true,
	        .usesCounts = true,
	        .maxSize = 2000,
	        .stepUnit = "digit",
	        .run = radixLsdSort16,
	    },
	    {
	        .id = "radix_lsd_256",
	        .name = "Radix sort (LSD, base 256)",
	        .family = "Distribution",
	        .description =
	            "LSD radix sort on bytes, as real implementations do: 256 buckets per pass, so keys below "
	            "256 need one pass (a counting sort) and keys up to 65535 two. The counts strip shows "
	            "only the buckets up to the largest key; the others stay empty.",
	        .pseudocode = {"for exp = 1, 256, 65536, ... (while max / exp > 0):", "  counts[0..255] = 0",
	                       "  for each a[i]: counts[byte(a[i], exp)]++", "  prefix sums over counts",
	                       "  for i = n-1 down to 0: aux[--counts[byte]] = a[i]", "  copy aux back to a"},
	        .complexity = {"O(d n)", "O(d n)", "O(d n)", "O(n + 256)"},
	        .stable = true,
	        .inPlace = false,
	        .usesAux = true,
	        .usesCounts = true,
	        .maxSize = 2000,
	        .stepUnit = "phase",
	        .run = radixLsdSort256,
	    },
	    {
	        .id = "radix_msd",
	        .name = "Radix sort (MSD)",
	        .family = "Distribution",
	        .description = "Sorts by the first (most significant) digit into 10 buckets, then sorts each "
	                       "bucket by the next digit, recursively. Like sorting words in a dictionary letter "
	                       "by letter.",
	        .pseudocode = {"msd(lo, hi, exp):", "  if hi <= lo or exp == 0: return",
	                       "  count the digits of a[lo..hi] at exp",
	                       "  prefix sums: where each digit's bucket starts",
	                       "  distribute a[lo..hi] into aux by digit, copy back",
	                       "  for each digit bucket: msd(bucket, exp / 10)"},
	        .complexity = {"O(d n)", "O(d n)", "O(d n)", "O(n + 10 d)"},
	        .stable = true,
	        .inPlace = false,
	        .usesAux = true,
	        .usesCounts = true,
	        .maxSize = 2000,
	        .stepUnit = "bucket",
	        .calls = {{"msd", {"lo", "hi", "exp"}}},
	        .run = radixMsdSort,
	    },
	    {
	        .id = "bucket",
	        .name = "Bucket sort",
	        .family = "Distribution",
	        .description =
	            "Splits the value range into about sqrt(n) buckets, moves each value into its "
	            "bucket and sorts every bucket with insertion sort. Fast when the values are spread "
	            "evenly; all values in one bucket make it quadratic.",
	        .pseudocode = {"k = sqrt(n) buckets; bucket(v) = v * k / (max + 1)",
	                       "count the values per bucket", "prefix sums: where each bucket ends",
	                       "place every value in its bucket in aux", "copy aux back to a",
	                       "insertion sort each bucket"},
	        .complexity = {"O(n)", "O(n + n^2 / k)", "O(n^2)", "O(n + k)"},
	        .stable = true,
	        .inPlace = false,
	        .usesAux = true,
	        .usesCounts = true,
	        .maxSize = 2000,
	        .stepUnit = "phase",
	        .run = bucketSort,
	    },
	    {
	        .id = "bead",
	        .name = "Bead sort",
	        .family = "Distribution",
	        .description =
	            "Gravity sort: each value is a row of beads on vertical rods (an abacus). The beads fall "
	            "(counts strip: beads per rod), then the rows are read off from the bottom: each row's "
	            "width is a value, smallest on top. Non-negative integers only, and it writes back numbers, "
	            "not the original values. S = sum of the values; in hardware the beads fall at once.",
	        .pseudocode =
	            {"for each a[i]: one bead on each rod 0..a[i]-1 (it falls: counts[rod]++)",
	             "for row = 0 (bottom) to n-1: take the row off: counts[rod]-- while counts[rod] > 0",
	             "  a[n-1-row] = number of beads in the row"},
	        .complexity = {"O(n + S)", "O(n + S)", "O(n + S)", "O(max)"},
	        .inPlace = false,
	        .usesCounts = true,
	        .rebuildsValues = true,
	        .maxSize = 100,
	        .stepUnit = "row",
	        .run = beadSort,
	    },
	};
}

} // namespace sorts
