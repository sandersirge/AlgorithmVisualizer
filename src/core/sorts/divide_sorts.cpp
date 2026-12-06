// Divide and conquer sorts
#include "common.hpp"

#include <algorithm>
#include <string>
#include <utility>
#include <vector>

namespace sorts {

Generator<Event> mergeRuns(SortTracer& t, int lo, int mid, int hi, int lineCopy, int lineMerge) {
	t.beginStep();
	co_yield t.range(lo, hi, lineCopy);
	for (int k = lo; k <= hi; k++) {
		co_yield t.setAux(k, t.at(k), lineCopy, k);
	}
	int i = lo;
	int j = mid + 1;
	for (int k = lo; k <= hi; k++) {
		if (i > mid) {
			co_yield t.set(k, t.auxAt(j), lineMerge, j);
			j++;
		} else if (j > hi) {
			co_yield t.set(k, t.auxAt(i), lineMerge + 1, i);
			i++;
		} else {
			// Taking from the left run on ties keeps the sort stable
			co_yield t.compareAux(j, i, lineMerge + 2);
			if (t.less()) {
				co_yield t.set(k, t.auxAt(j), lineMerge + 2, j);
				j++;
			} else {
				co_yield t.set(k, t.auxAt(i), lineMerge + 3, i);
				i++;
			}
		}
	}
}

namespace {

// Recursion depth is log2(n), so forwarding events through the nested generators is cheap
Generator<Event> mergeSortRange(SortTracer& t, int lo, int hi) {
	if (hi - lo < 1) {
		co_return;
	}
	co_yield t.call(0, lo, hi, -1, 0);
	int mid = (lo + hi) / 2;
	YIELD_FROM(mergeSortRange(t, lo, mid));
	YIELD_FROM(mergeSortRange(t, mid + 1, hi));
	YIELD_FROM(mergeRuns(t, lo, mid, hi, 4, 7));
	co_yield t.ret(3); // back at the caller's line
}

Generator<Event> mergeSort(SortTracer& t) {
	YIELD_FROM(mergeSortRange(t, 0, t.size() - 1));
	YIELD_FROM(finish(t));
}

// Real Timsort uses MIN_MERGE = 64 (minrun 32..64); 16 keeps the merges visible on small arrays
int timMinRun(int n) {
	int r = 0;
	while (n >= 16) {
		r |= n & 1;
		n >>= 1;
	}
	return n + r;
}

struct Run {
	int start;
	int length;
};

// Merges runs k and k+1 of the run stack (the Tim pseudocode has one line for a whole merge)
Generator<Event> timMergeAt(SortTracer& t, std::vector<Run>& runs, size_t k) {
	Run a = runs[k];
	Run b = runs[k + 1];
	runs[k].length += b.length;
	runs.erase(runs.begin() + static_cast<std::ptrdiff_t>(k) + 1);
	t.beginStep();
	co_yield t.range(a.start, b.start + b.length - 1, 4);
	for (int i = a.start; i < b.start + b.length; i++) {
		co_yield t.setAux(i, t.at(i), 4, i);
	}
	int i = a.start;
	int j = b.start;
	int mid = b.start - 1;
	int hi = b.start + b.length - 1;
	for (int k2 = a.start; k2 <= hi; k2++) {
		if (i > mid) {
			co_yield t.set(k2, t.auxAt(j), 4, j);
			j++;
		} else if (j > hi) {
			co_yield t.set(k2, t.auxAt(i), 4, i);
			i++;
		} else {
			co_yield t.compareAux(j, i, 4);
			int from = t.less() ? j++ : i++;
			co_yield t.set(k2, t.auxAt(from), 4, from);
		}
	}
}

Generator<Event> timSort(SortTracer& t) {
	int n = t.size();
	int minRun = timMinRun(n);
	co_yield t.message("minrun = " + std::to_string(minRun), 0);
	std::vector<Run> runs;
	int lo = 0;
	while (lo < n) {
		// Find the natural run starting at lo
		t.beginStep();
		int end = lo + 1;
		if (end < n) {
			co_yield t.compare(end, lo, 1);
			if (t.less()) {
				// Strictly descending: extend, then reverse (strictly, so stability is kept)
				end++;
				while (end < n) {
					co_yield t.compare(end, end - 1, 1);
					if (!t.less()) {
						break;
					}
					end++;
				}
				for (int i = lo, j = end - 1; i < j; i++, j--) {
					co_yield t.swap(i, j, 1);
				}
			} else {
				end++;
				while (end < n) {
					co_yield t.compare(end, end - 1, 1);
					if (t.less()) {
						break;
					}
					end++;
				}
			}
		}
		// Short runs are extended to minrun with insertion sort
		if (end - lo < minRun) {
			int forced = std::min(n, lo + minRun);
			co_yield t.range(lo, forced - 1, 2);
			YIELD_FROM(insertionRange(t, lo, forced - 1, 2, 2, 2));
			end = forced;
		}
		runs.push_back({lo, end - lo});
		lo = end;

		// Keep the run lengths on the stack growing fast enough (Timsort's invariants)
		while (runs.size() > 1) {
			size_t k = runs.size() - 2;
			bool topThree = k > 0 && runs[k - 1].length <= runs[k].length + runs[k + 1].length;
			bool topFour = k > 1 && runs[k - 2].length <= runs[k - 1].length + runs[k].length;
			if (topThree || topFour) {
				if (runs[k - 1].length < runs[k + 1].length) {
					k--;
				}
			} else if (runs[k].length > runs[k + 1].length) {
				break;
			}
			YIELD_FROM(timMergeAt(t, runs, k));
		}
	}
	while (runs.size() > 1) {
		YIELD_FROM(timMergeAt(t, runs, runs.size() - 2));
	}
	YIELD_FROM(finish(t, 5));
}

// Recursion on sorted input would be n levels deep, so the ranges wait on an explicit stack. A
// RETURN entry under a call's two parts pops its frame once both are done, which gives the call
// stack panel the same frames real recursion would have.
constexpr std::pair<int, int> RETURN{-1, -2};

Generator<Event> quickSort(SortTracer& t) {
	std::vector<std::pair<int, int>> stack{{0, t.size() - 1}};
	while (!stack.empty()) {
		auto [lo, hi] = stack.back();
		stack.pop_back();
		if (std::pair{lo, hi} == RETURN) {
			co_yield t.ret(8);
			continue;
		}
		if (lo >= hi) {
			if (lo == hi) {
				co_yield t.markSorted(lo, 1);
			}
			continue;
		}
		t.beginStep();
		co_yield t.call(0, lo, hi, -1, 0);
		co_yield t.range(lo, hi, 0);
		co_yield t.pivot(hi, 2);
		int i = lo;
		for (int j = lo; j < hi; j++) {
			co_yield t.compare(j, hi, 5);
			if (t.less()) {
				if (i != j) {
					co_yield t.swap(i, j, 6);
				}
				i++;
			}
		}
		if (i != hi) {
			co_yield t.swap(i, hi, 7);
		}
		co_yield t.markSorted(i, 7);
		// The left part is sorted first, so it goes on the stack last
		stack.push_back(RETURN);
		stack.emplace_back(i + 1, hi);
		stack.emplace_back(lo, i - 1);
	}
	YIELD_FROM(finish(t));
}

Generator<Event> quickSort3Way(SortTracer& t) {
	std::vector<std::pair<int, int>> stack{{0, t.size() - 1}};
	while (!stack.empty()) {
		auto [lo, hi] = stack.back();
		stack.pop_back();
		if (std::pair{lo, hi} == RETURN) {
			co_yield t.ret(8);
			continue;
		}
		if (lo >= hi) {
			if (lo == hi) {
				co_yield t.markSorted(lo, 1);
			}
			continue;
		}
		t.beginStep();
		co_yield t.call(0, lo, hi, -1, 0);
		co_yield t.range(lo, hi, 0);
		int pivot = t.at(lo);
		int lt = lo;
		int gt = hi;
		int i = lo + 1;
		co_yield t.pivot(lt, 2);
		while (i <= gt) {
			co_yield t.compareValue(i, pivot, 3);
			if (t.less()) {
				co_yield t.swap(lt, i, 4);
				lt++;
				i++;
				co_yield t.pivot(lt, 4);
			} else if (t.greater()) {
				co_yield t.swap(i, gt, 5);
				gt--;
			} else {
				i++;
			}
		}
		for (int k = lt; k <= gt; k++) {
			co_yield t.markSorted(k, 7);
		}
		stack.push_back(RETURN);
		stack.emplace_back(gt + 1, hi);
		stack.emplace_back(lo, lt - 1);
	}
	YIELD_FROM(finish(t));
}

int powerOfTwoBelow(int n) {
	int k = 1;
	while (k * 2 < n) {
		k *= 2;
	}
	return k;
}

// Bitonic sorting network for any n (H. W. Lang's variant)
Generator<Event> bitonicMerge(SortTracer& t, int lo, int n, bool up) {
	if (n <= 1) {
		co_return;
	}
	co_yield t.call(1, lo, n, up ? 1 : 0, 5);
	int m = powerOfTwoBelow(n);
	for (int i = lo; i < lo + n - m; i++) {
		co_yield t.compare(i, i + m, 8);
		if (up ? t.greater() : t.less()) {
			co_yield t.swap(i, i + m, 8);
		}
	}
	YIELD_FROM(bitonicMerge(t, lo, m, up));
	YIELD_FROM(bitonicMerge(t, lo + m, n - m, up));
	co_yield t.ret(8);
}

Generator<Event> bitonicSortRange(SortTracer& t, int lo, int n, bool up) {
	if (n <= 1) {
		co_return;
	}
	co_yield t.call(0, lo, n, up ? 1 : 0, 0);
	int m = n / 2;
	YIELD_FROM(bitonicSortRange(t, lo, m, !up));
	YIELD_FROM(bitonicSortRange(t, lo + m, n - m, up));
	t.beginStep();
	co_yield t.range(lo, lo + n - 1, 4);
	YIELD_FROM(bitonicMerge(t, lo, n, up));
	co_yield t.ret(3);
}

Generator<Event> bitonicSort(SortTracer& t) {
	YIELD_FROM(bitonicSortRange(t, 0, t.size(), true));
	YIELD_FROM(finish(t));
}

// Dual-pivot quick sort (Yaroslavskiy, used by Java for primitives): two pivots p <= q split the
// range into < p, p..q and > q. Explicit stack with RETURN entries, as in quickSort.
Generator<Event> dualPivotQuickSort(SortTracer& t) {
	std::vector<std::pair<int, int>> stack{{0, t.size() - 1}};
	while (!stack.empty()) {
		auto [lo, hi] = stack.back();
		stack.pop_back();
		if (std::pair{lo, hi} == RETURN) {
			co_yield t.ret(10);
			continue;
		}
		if (lo >= hi) {
			if (lo == hi) {
				co_yield t.markSorted(lo, 1);
			}
			continue;
		}
		t.beginStep();
		co_yield t.call(0, lo, hi, -1, 0);
		co_yield t.range(lo, hi, 0);
		co_yield t.compare(lo, hi, 2);
		if (t.greater()) {
			co_yield t.swap(lo, hi, 2);
		}
		int p = t.at(lo);
		int q = t.at(hi);
		co_yield t.pivot(lo, 2);
		int lt = lo + 1;
		int gt = hi - 1;
		int k = lo + 1;
		while (k <= gt) {
			co_yield t.compareValue(k, p, 4);
			if (t.less()) {
				if (k != lt) {
					co_yield t.swap(k, lt, 4);
				}
				lt++;
			} else {
				co_yield t.compareValue(k, q, 5);
				if (t.greater()) {
					while (k < gt) {
						co_yield t.compareValue(gt, q, 6);
						if (!t.greater()) {
							break;
						}
						gt--;
					}
					co_yield t.swap(k, gt, 6);
					gt--;
					co_yield t.compareValue(k, p, 6);
					if (t.less()) {
						if (k != lt) {
							co_yield t.swap(k, lt, 6);
						}
						lt++;
					}
				}
			}
			k++;
		}
		lt--;
		gt++;
		if (lo != lt) {
			co_yield t.swap(lo, lt, 8);
		}
		if (hi != gt) {
			co_yield t.swap(hi, gt, 8);
		}
		co_yield t.markSorted(lt, 8);
		co_yield t.markSorted(gt, 8);
		co_yield t.pivot(-1, 8);
		stack.push_back(RETURN);
		stack.emplace_back(gt + 1, hi);
		stack.emplace_back(lt + 1, gt - 1);
		stack.emplace_back(lo, lt - 1);
	}
	YIELD_FROM(finish(t));
}

// Heap sort of a[lo..hi] only: the heap's root is lo (introsort's fallback)
Generator<Event> siftDownRange(SortTracer& t, int lo, int i, int size) {
	while (true) {
		int child = 2 * i + 1;
		if (child >= size) {
			co_return;
		}
		if (child + 1 < size) {
			co_yield t.compare(lo + child + 1, lo + child, 5);
			if (t.greater()) {
				child++;
			}
		}
		co_yield t.compare(lo + child, lo + i, 5);
		if (!t.greater()) {
			co_return;
		}
		co_yield t.swap(lo + child, lo + i, 5);
		i = child;
	}
}

Generator<Event> heapSortRange(SortTracer& t, int lo, int hi) {
	int n = hi - lo + 1;
	for (int i = n / 2 - 1; i >= 0; i--) {
		YIELD_FROM(siftDownRange(t, lo, i, n));
	}
	for (int end = n - 1; end > 0; end--) {
		co_yield t.swap(lo, lo + end, 5);
		YIELD_FROM(siftDownRange(t, lo, 0, end));
	}
}

constexpr int INTRO_SMALL = 16; // ranges this small are left for the final insertion sort

// Introsort (what std::sort does): quick sort with a median-of-three pivot, heap sort once the
// recursion gets deeper than 2 log2 n (so never O(n^2)), and one insertion sort pass at the end over
// the nearly sorted array.
Generator<Event> introRange(SortTracer& t, int lo, int hi, int depth, int callLine) {
	if (hi - lo + 1 <= INTRO_SMALL) {
		co_return;
	}
	co_yield t.call(0, lo, hi, depth, 0);
	t.beginStep();
	co_yield t.range(lo, hi, 1);
	if (depth == 0) {
		co_yield t.message(
		    "depth limit reached: heap sort on a[" + std::to_string(lo) + ".." + std::to_string(hi) + "]", 4);
		YIELD_FROM(heapSortRange(t, lo, hi));
		co_yield t.ret(callLine);
		co_return;
	}
	// Median of three: order a[lo], a[mid], a[hi], then move the median to hi
	int mid = lo + (hi - lo) / 2;
	co_yield t.compare(mid, lo, 6);
	if (t.less()) {
		co_yield t.swap(mid, lo, 6);
	}
	co_yield t.compare(hi, lo, 6);
	if (t.less()) {
		co_yield t.swap(hi, lo, 6);
	}
	co_yield t.compare(mid, hi, 6);
	if (t.less()) {
		co_yield t.swap(mid, hi, 6);
	}
	co_yield t.pivot(hi, 7);
	int i = lo;
	for (int j = lo; j < hi; j++) {
		co_yield t.compare(j, hi, 7);
		if (t.less()) {
			if (i != j) {
				co_yield t.swap(i, j, 7);
			}
			i++;
		}
	}
	if (i != hi) {
		co_yield t.swap(i, hi, 7);
	}
	co_yield t.pivot(-1, 7);
	YIELD_FROM(introRange(t, lo, i - 1, depth - 1, 8));
	YIELD_FROM(introRange(t, i + 1, hi, depth - 1, 8));
	co_yield t.ret(callLine);
}

Generator<Event> introSort(SortTracer& t) {
	int depth = 0;
	for (int n = t.size(); n > 1; n /= 2) {
		depth += 2;
	}
	YIELD_FROM(introRange(t, 0, t.size() - 1, depth, 0));
	if (t.rangeLo() != -1) {
		co_yield t.range(-1, -1, 9);
	}
	t.beginStep();
	YIELD_FROM(insertionRange(t, 0, t.size() - 1, 9, 9, 9));
	YIELD_FROM(finish(t, 9));
}

} // namespace

std::vector<SortAlgorithm> divideSorts() {
	return {
	    {
	        .id = "merge",
	        .name = "Merge sort",
	        .family = "Merge and partition",
	        .description = "Splits the array in halves, sorts each half and merges the two sorted halves "
	                       "through a helper array (shown below the bars). Always O(n log n), but needs "
	                       "O(n) extra memory.",
	        .pseudocode = {"mergeSort(lo, hi):", "  if hi - lo < 1: return", "  mid = (lo + hi) / 2",
	                       "  mergeSort(lo, mid); mergeSort(mid+1, hi)", "  copy a[lo..hi] to aux",
	                       "  i = lo; j = mid + 1", "  for k = lo to hi:", "    if i > mid: a[k] = aux[j++]",
	                       "    elif j > hi: a[k] = aux[i++]", "    elif aux[j] < aux[i]: a[k] = aux[j++]",
	                       "    else: a[k] = aux[i++]"},
	        .complexity = {"O(n log n)", "O(n log n)", "O(n log n)", "O(n)"},
	        .stable = true,
	        .inPlace = false,
	        .usesAux = true,
	        .maxSize = 2000,
	        .stepUnit = "merge",
	        .calls = {{"mergeSort", {"lo", "hi"}}},
	        .run = mergeSort,
	    },
	    {
	        .id = "tim",
	        .name = "Timsort",
	        .family = "Merge and partition",
	        .description =
	            "The sort of Python and Java. Finds the runs that are already sorted (reversing "
	            "descending ones), extends short runs with insertion sort and merges the runs, "
	            "keeping their lengths balanced. Linear on sorted data. (Simplified: no galloping, "
	            "and minrun is computed for 16 instead of 64 so the merges are visible.)",
	        .pseudocode = {"minrun = 8..16, from n", "find the next natural run (reverse it if descending)",
	                       "if shorter than minrun: extend it with insertion sort",
	                       "push the run; merge while run lengths break the rules",
	                       "merge two neighbouring runs through aux", "at the end merge all runs"},
	        .complexity = {"O(n)", "O(n log n)", "O(n log n)", "O(n)"},
	        .stable = true,
	        .inPlace = false,
	        .usesAux = true,
	        .maxSize = 2000,
	        .stepUnit = "run or merge",
	        .run = timSort,
	    },
	    {
	        .id = "quick",
	        .name = "Quick sort (Lomuto)",
	        .family = "Merge and partition",
	        .description = "Picks the last value as pivot, moves everything smaller to the left of it "
	                       "(Lomuto partition) and sorts both sides. Fast on average; already sorted input "
	                       "or many equal values make it quadratic.",
	        .pseudocode = {"quickSort(lo, hi):", "  if lo >= hi: return", "  pivot = a[hi]", "  i = lo",
	                       "  for j = lo to hi-1:", "    if a[j] < pivot:", "      swap a[i], a[j]; i++",
	                       "  swap a[i], a[hi]  (pivot in place)",
	                       "  quickSort(lo, i-1); quickSort(i+1, hi)"},
	        .complexity = {"O(n log n)", "O(n log n)", "O(n^2)", "O(log n)"},
	        .maxSize = 1000,
	        .stepUnit = "partition",
	        .calls = {{"quickSort", {"lo", "hi"}}},
	        .run = quickSort,
	    },
	    {
	        .id = "quick3",
	        .name = "3-way quick sort",
	        .family = "Merge and partition",
	        .description =
	            "Dijkstra's Dutch national flag partition: values smaller than the pivot go left, "
	            "larger right, and all values equal to the pivot end up in the middle and are done. "
	            "Many duplicates make it faster, not slower.",
	        .pseudocode = {"quick3(lo, hi):", "  if lo >= hi: return",
	                       "  pivot = a[lo]; lt = lo; gt = hi; i = lo + 1",
	                       "  while i <= gt:", "    if a[i] < pivot: swap a[lt], a[i]; lt++; i++",
	                       "    elif a[i] > pivot: swap a[i], a[gt]; gt--", "    else: i++",
	                       "  a[lt..gt] == pivot: in place", "  quick3(lo, lt-1); quick3(gt+1, hi)"},
	        .complexity = {"O(n)", "O(n log n)", "O(n^2)", "O(log n)"},
	        .maxSize = 1000,
	        .stepUnit = "partition",
	        .calls = {{"quick3", {"lo", "hi"}}},
	        .run = quickSort3Way,
	    },
	    {
	        .id = "dual_pivot_quick",
	        .name = "Dual-pivot quick sort",
	        .family = "Merge and partition",
	        .description =
	            "Java's sort for numbers (Yaroslavskiy): two pivots p <= q split the range into three "
	            "parts, smaller than p, between p and q, and larger than q, which are sorted the same "
	            "way. Fewer passes over memory than quick sort with one pivot.",
	        .pseudocode = {"dualPivot(lo, hi):", "  if lo >= hi: return",
	                       "  if a[lo] > a[hi]: swap; p = a[lo]; q = a[hi]",
	                       "  lt = lo + 1; gt = hi - 1; k = lo + 1; while k <= gt:",
	                       "    if a[k] < p: swap a[k], a[lt]; lt++", "    elif a[k] > q:",
	                       "      while a[gt] > q: gt--; swap a[k], a[gt--]; if a[k] < p: swap a[k], a[lt++]",
	                       "    k++", "  swap a[lo], a[--lt]; swap a[hi], a[++gt]  (pivots in place)",
	                       "  dualPivot(lo, lt-1); dualPivot(lt+1, gt-1); dualPivot(gt+1, hi)", "  return"},
	        .complexity = {"O(n log n)", "O(n log n)", "O(n^2)", "O(log n)"},
	        .maxSize = 1000,
	        .stepUnit = "partition",
	        .calls = {{"dualPivot", {"lo", "hi"}}},
	        .run = dualPivotQuickSort,
	    },
	    {
	        .id = "intro",
	        .name = "Introsort",
	        .family = "Merge and partition",
	        .description =
	            "What std::sort does: quick sort with a median-of-three pivot, but when the recursion "
	            "gets deeper than 2 log2 n it switches to heap sort for that range, so it is never "
	            "O(n^2). Ranges of 16 or fewer values are left alone and one insertion sort pass at the "
	            "end finishes them.",
	        .pseudocode = {"intro(lo, hi, depth):", "  if hi - lo + 1 <= 16: return (insertion sort later)",
	                       "  depth limit starts at 2 log2 n", "  if depth == 0:",
	                       "    heap sort a[lo..hi]; return", "    (sift down: the larger child moves up)",
	                       "  median of a[lo], a[mid], a[hi] -> a[hi]",
	                       "  partition around a[hi] (as quick sort)",
	                       "  intro(lo, p-1, depth-1); intro(p+1, hi, depth-1)",
	                       "insertion sort over the whole array"},
	        .complexity = {"O(n log n)", "O(n log n)", "O(n log n)", "O(log n)"},
	        .maxSize = 2000,
	        .stepUnit = "partition",
	        .calls = {{"intro", {"lo", "hi", "depth"}}},
	        .run = introSort,
	    },
	    {
	        .id = "bitonic",
	        .name = "Bitonic sort",
	        .family = "Merge and partition",
	        .description = "A sorting network: which pairs are compared does not depend on the data, so all "
	                       "comparisons of a stage can run in parallel (GPUs). Builds bitonic sequences (up "
	                       "then down) and merges them. This variant works for any n.",
	        .pseudocode = {"bitonicSort(lo, n, up):", "  if n <= 1: return", "  m = n / 2",
	                       "  bitonicSort(lo, m, !up); bitonicSort(lo+m, n-m, up)",
	                       "  bitonicMerge(lo, n, up)", "bitonicMerge(lo, n, up):", "  if n <= 1: return",
	                       "  m = largest power of 2 below n",
	                       "  for i in lo..lo+n-m-1: order a[i], a[i+m]; merge both parts"},
	        .complexity = {"O(n log^2 n)", "O(n log^2 n)", "O(n log^2 n)", "O(1)"},
	        .maxSize = 1024,
	        .stepUnit = "merge",
	        .calls = {{"bitonicSort", {"lo", "n", "up"}, 0, CallRange::LoLength},
	                  {"bitonicMerge", {"lo", "n", "up"}, 0, CallRange::LoLength}},
	        .run = bitonicSort,
	    },
	};
}

} // namespace sorts
