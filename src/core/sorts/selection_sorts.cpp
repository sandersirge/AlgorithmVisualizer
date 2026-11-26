// Sorts that repeatedly select the value for a position
#include "common.hpp"

namespace sorts {
namespace {

Generator<Event> selectionSort(SortTracer& t) {
	int n = t.size();
	for (int i = 0; i < n - 1; i++) {
		t.beginStep();
		co_yield t.range(i, n - 1, 0);
		int min = i;
		co_yield t.pivot(min, 1);
		for (int j = i + 1; j < n; j++) {
			co_yield t.compare(j, min, 3);
			if (t.less()) {
				min = j;
				co_yield t.pivot(min, 3);
			}
		}
		if (min != i) {
			co_yield t.swap(i, min, 4);
		}
		co_yield t.markSorted(i, 5);
	}
	YIELD_FROM(finish(t));
}

// Counts the values smaller than item to the right of start: that is item's final position
Generator<Event> cyclePosition(SortTracer& t, int start, int item, int& pos, int lineCount, int lineSkip) {
	pos = start;
	for (int i = start + 1; i < t.size(); i++) {
		co_yield t.compareValue(i, item, lineCount);
		if (t.less()) {
			pos++;
		}
	}
	if (pos == start) {
		co_return;
	}
	// Equal values go after each other
	while (true) {
		co_yield t.compareValue(pos, item, lineSkip);
		if (!t.equal()) {
			break;
		}
		pos++;
	}
}

Generator<Event> cycleSort(SortTracer& t) {
	int n = t.size();
	for (int start = 0; start < n - 1; start++) {
		t.beginStep();
		co_yield t.range(start, n - 1, 0);
		co_yield t.pivot(start, 1);
		int item = t.at(start);
		int pos = start;
		YIELD_FROM(cyclePosition(t, start, item, pos, 2, 4));
		if (pos == start) {
			co_yield t.markSorted(start, 3);
			continue;
		}
		int taken = t.at(pos);
		co_yield t.set(pos, item, 5);
		co_yield t.markSorted(pos, 5);
		item = taken;
		while (pos != start) {
			YIELD_FROM(cyclePosition(t, start, item, pos, 7, 8));
			if (pos == start) {
				co_yield t.set(start, item, 8);
				co_yield t.markSorted(start, 8);
				break;
			}
			taken = t.at(pos);
			co_yield t.set(pos, item, 8);
			co_yield t.markSorted(pos, 8);
			item = taken;
		}
	}
	YIELD_FROM(finish(t));
}

// Reverses a[0..k] with swaps from both ends
Generator<Event> flip(SortTracer& t, int k, int line) {
	for (int i = 0, j = k; i < j; i++, j--) {
		co_yield t.swap(i, j, line);
	}
}

Generator<Event> pancakeSort(SortTracer& t) {
	for (int size = t.size(); size > 1; size--) {
		t.beginStep();
		co_yield t.range(0, size - 1, 0);
		int max = 0;
		co_yield t.pivot(max, 1);
		for (int j = 1; j < size; j++) {
			co_yield t.compare(j, max, 1);
			if (t.greater()) {
				max = j;
				co_yield t.pivot(max, 1);
			}
		}
		if (max != size - 1) {
			co_yield t.pivot(-1, 2);
			YIELD_FROM(flip(t, max, 2));
			YIELD_FROM(flip(t, size - 1, 3));
		}
		co_yield t.markSorted(size - 1, 4);
	}
	YIELD_FROM(finish(t));
}

Generator<Event> siftDown(SortTracer& t, int i, int size) {
	while (true) {
		int child = 2 * i + 1;
		if (child >= size) {
			co_return;
		}
		if (child + 1 < size) {
			co_yield t.compare(child + 1, child, 6);
			if (t.greater()) {
				child++;
			}
		}
		co_yield t.compare(child, i, 7);
		if (!t.greater()) {
			co_return;
		}
		co_yield t.swap(child, i, 7);
		i = child;
	}
}

Generator<Event> heapSort(SortTracer& t) {
	int n = t.size();
	for (int i = n / 2 - 1; i >= 0; i--) {
		t.beginStep();
		co_yield t.pivot(i, 0);
		YIELD_FROM(siftDown(t, i, n));
	}
	co_yield t.pivot(-1, 1);
	for (int end = n - 1; end > 0; end--) {
		t.beginStep();
		co_yield t.range(0, end, 1);
		co_yield t.swap(0, end, 2);
		co_yield t.markSorted(end, 3);
		YIELD_FROM(siftDown(t, 0, end));
	}
	YIELD_FROM(finish(t));
}

} // namespace

std::vector<SortAlgorithm> selectionSorts() {
	return {
	    {
	        .id = "selection",
	        .name = "Selection sort",
	        .family = "Selection",
	        .description =
	            "Finds the smallest value of the unsorted part (purple) and swaps it to the front. "
	            "Always n^2/2 comparisons but at most n-1 swaps.",
	        .pseudocode = {"for i = 0 to n-2:", "  min = i", "  for j = i+1 to n-1:",
	                       "    if a[j] < a[min]: min = j", "  swap a[i], a[min]", "  a[i] is in place"},
	        .complexity = {"O(n^2)", "O(n^2)", "O(n^2)", "O(1)"},
	        .stepUnit = "pass",
	        .run = selectionSort,
	    },
	    {
	        .id = "cycle",
	        .name = "Cycle sort",
	        .family = "Selection",
	        .description =
	            "Picks up a value, counts how many values are smaller to find its final place, puts "
	            "it there and picks up the value it replaced, until the cycle returns to the start. "
	            "Writes every value at most once: the minimum number of writes.",
	        .pseudocode = {"for start = 0 to n-2:", "  item = a[start]",
	                       "  pos = start + count of a[i] < item (i > start)", "  if pos == start: continue",
	                       "  while a[pos] == item: pos++", "  put item at a[pos], pick up the old a[pos]",
	                       "  while pos != start:", "    pos = start + count of a[i] < item",
	                       "    skip equal values; put item at a[pos], pick up the old value"},
	        .complexity = {"O(n^2)", "O(n^2)", "O(n^2)", "O(1)"},
	        .stepUnit = "cycle",
	        .run = cycleSort,
	    },
	    {
	        .id = "pancake",
	        .name = "Pancake sort",
	        .family = "Selection",
	        .description =
	            "The only allowed operation is flipping a prefix, like a spatula in a pancake stack: "
	            "flip the largest pancake to the top, then flip the whole unsorted stack so it lands "
	            "at the bottom.",
	        .pseudocode = {"for size = n down to 2:", "  m = index of the max of a[0..size-1]",
	                       "  flip a[0..m]", "  flip a[0..size-1]", "  a[size-1] is in place"},
	        .complexity = {"O(n^2)", "O(n^2)", "O(n^2)", "O(1)"},
	        .stepUnit = "round",
	        .run = pancakeSort,
	    },
	    {
	        .id = "heap",
	        .name = "Heap sort",
	        .family = "Selection",
	        .description = "Turns the array into a max-heap (every parent >= its children), then repeatedly "
	                       "swaps the root, the largest value, to the end and sifts the new root down. "
	                       "O(n log n) in every case with no extra memory.",
	        .pseudocode = {"for i = n/2-1 down to 0: siftDown(i, n)  (build max-heap)",
	                       "for end = n-1 down to 1:", "  swap a[0], a[end]", "  a[end] is in place",
	                       "  siftDown(0, end)", "siftDown(i, size):", "  child = the larger child of i",
	                       "  if a[child] > a[i]: swap; i = child; repeat"},
	        .complexity = {"O(n log n)", "O(n log n)", "O(n log n)", "O(1)"},
	        .maxSize = 2000,
	        .stepUnit = "sift",
	        .run = heapSort,
	    },
	};
}

} // namespace sorts
