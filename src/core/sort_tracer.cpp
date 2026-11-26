#include "core/sort_tracer.hpp"

#include <algorithm>
#include <utility>

SortTracer::SortTracer(std::vector<int> input, int keyDivisor)
    : values_(std::move(input)), keyDivisor_(std::max(1, keyDivisor)) {
	for (int value : values_) {
		maxKey_ = std::max(maxKey_, key(value));
	}
	aux_.assign(values_.size(), 0);
	counts_.assign(std::max({size_t{16}, static_cast<size_t>(maxKey_) + 1, values_.size()}), 0);
	sorted_.assign(values_.size(), 0);
}

Event SortTracer::emit(Event event) {
	event.begins = std::exchange(beginNext_, false);
	return event;
}

Event SortTracer::compareKeys(int left, int right, Event event) {
	result_ = (left > right) - (left < right);
	event.type = EventType::Compare;
	event.value = result_;
	return event;
}

Event SortTracer::compare(int i, int j, int line) {
	return emit(compareKeys(keyAt(i), keyAt(j), {.a = i, .b = j, .line = line}));
}

Event SortTracer::compareAux(int i, int j, int line) {
	return emit(compareKeys(key(auxAt(i)), key(auxAt(j)),
	                        {.flags = operand::AUX_A | operand::AUX_B, .a = i, .b = j, .line = line}));
}

Event SortTracer::compareValue(int i, int value, int line) {
	return emit(
	    compareKeys(keyAt(i), key(value), {.flags = operand::CONST_B, .a = i, .line = line, .old = value}));
}

Event SortTracer::swap(int i, int j, int line) {
	std::swap(values_[static_cast<size_t>(i)], values_[static_cast<size_t>(j)]);
	return emit({.type = EventType::Swap, .a = i, .b = j, .line = line});
}

Event SortTracer::set(int i, int value, int line, int auxSource) {
	int old = std::exchange(values_[static_cast<size_t>(i)], value);
	return emit({.type = EventType::Set, .a = i, .b = auxSource, .line = line, .value = value, .old = old});
}

Event SortTracer::setAux(int i, int value, int line, int source) {
	int old = std::exchange(aux_[static_cast<size_t>(i)], value);
	return emit({.type = EventType::AuxSet, .a = i, .b = source, .line = line, .value = value, .old = old});
}

Event SortTracer::setCount(int i, int value, int line, int source) {
	int old = std::exchange(counts_[static_cast<size_t>(i)], value);
	return emit({.type = EventType::CountSet, .a = i, .b = source, .line = line, .value = value, .old = old});
}

Event SortTracer::markSorted(int i, int line) {
	int old = std::exchange(sorted_[static_cast<size_t>(i)], std::uint8_t{1});
	return emit({.type = EventType::MarkSorted, .a = i, .line = line, .old = old});
}

Event SortTracer::pivot(int i, int line) {
	int old = std::exchange(pivot_, i);
	return emit({.type = EventType::Pivot, .a = i, .line = line, .old = old});
}

Event SortTracer::range(int lo, int hi, int line) {
	long long old = packPair(rangeLo_, rangeHi_);
	rangeLo_ = lo;
	rangeHi_ = hi;
	return emit({.type = EventType::Range, .a = lo, .b = hi, .line = line, .old = old});
}

Event SortTracer::message(std::string text, int line) {
	messages_.push_back(std::move(text));
	return emit({.type = EventType::Message, .a = static_cast<int>(messages_.size()) - 1, .line = line});
}
