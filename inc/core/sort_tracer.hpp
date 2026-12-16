#pragma once

#include "core/call_stack.hpp"
#include "core/event.hpp"

#include <string>
#include <vector>

// The data a sorting algorithm works on. Every method does the operation on the tracer's own copy
// of the array and returns the matching event, which the algorithm passes on with co_yield:
//
//     co_yield t.compare(j, j + 1, LINE_COMPARE);
//     if (t.greater()) {
//         co_yield t.swap(j, j + 1, LINE_SWAP);
//     }
//
// Comparisons use key(value) = value / keyDivisor. The app uses keyDivisor 1; the tests store
// "key * 1000 + original index" with keyDivisor 1000 to check that stable sorts keep equal keys
// in their original order. Non-comparison sorts (counting, radix, bucket) read digits from key().
//
// Helper arrays: aux (n values, e.g. merge sort's copy) and counts (one per key, at least 16;
// counting sort's tallies, radix sort's digit counts, bucket sizes).
class SortTracer {
public:
	explicit SortTracer(std::vector<int> input, int keyDivisor = 1);

	int size() const { return static_cast<int>(values_.size()); }
	int at(int i) const { return values_[static_cast<size_t>(i)]; }
	int auxAt(int i) const { return aux_[static_cast<size_t>(i)]; }
	int countAt(int i) const { return counts_[static_cast<size_t>(i)]; }
	int key(int value) const { return value / keyDivisor_; }
	int keyDivisor() const { return keyDivisor_; }
	int keyAt(int i) const { return key(at(i)); }
	// Largest key in the input (counting/radix/bucket sorts size their buckets with it)
	int maxKey() const { return maxKey_; }
	bool isSorted(int i) const { return sorted_[static_cast<size_t>(i)] != 0; }
	int pivotIndex() const { return pivot_; }
	int rangeLo() const { return rangeLo_; }
	const std::vector<int>& values() const { return values_; }
	const std::vector<int>& aux() const { return aux_; }
	const std::vector<int>& counts() const { return counts_; }
	const std::vector<std::string>& messages() const { return messages_; }

	// Three-way comparisons. The result is kept for less()/greater()/equal().
	Event compare(int i, int j, int line);          // values[i] vs values[j]
	Event compareAux(int i, int j, int line);       // aux[i] vs aux[j]
	Event compareValue(int i, int value, int line); // values[i] vs a value the algorithm holds
	bool less() const { return result_ < 0; }
	bool greater() const { return result_ > 0; }
	bool equal() const { return result_ == 0; }
	bool lessOrEqual() const { return result_ <= 0; }

	Event swap(int i, int j, int line);
	// source = where the value comes from (aux index for set, values index for setAux), -1 = none
	Event set(int i, int value, int line, int auxSource = -1);
	Event setAux(int i, int value, int line, int source = -1);
	// source = the element whose key was counted (highlighted), -1 = none
	Event setCount(int i, int value, int line, int source = -1);
	Event markSorted(int i, int line);
	Event pivot(int i, int line);
	Event range(int lo, int hi, int line);
	Event message(std::string text, int line = -1);
	// Recursive calls for the call stack panel: call() pushes a frame (kind = index into the
	// algorithm's SortAlgorithm::calls), ret() pops the top one. Every call() needs its ret().
	Event call(int kind, int a, int b = -1, int c = -1, int line = -1);
	Event ret(int line = -1);
	int depth() const { return static_cast<int>(frames_.size()); }

	// The next event starts a larger step (a pass, a merge, ...); see Event::begins
	void beginStep() { beginNext_ = true; }

private:
	Event compareKeys(int left, int right, Event event);
	// Every event leaves through here: attaches a pending beginStep()
	Event emit(Event event);

	bool beginNext_ = false;
	std::vector<int> values_;
	std::vector<int> aux_;
	std::vector<int> counts_;
	std::vector<std::uint8_t> sorted_;
	std::vector<std::string> messages_;
	std::vector<Frame> frames_;
	int keyDivisor_;
	int maxKey_ = 0;
	int result_ = 0;
	int pivot_ = -1;
	int rangeLo_ = -1;
	int rangeHi_ = -1;
};
