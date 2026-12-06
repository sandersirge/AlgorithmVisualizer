#include "core/sort_state.hpp"

#include "core/sort_tracer.hpp"

#include <utility>

SortState SortState::initial(const std::vector<int>& input, int keyDivisor) {
	SortTracer tracer(input, keyDivisor);
	SortState state;
	state.values = input;
	state.aux = tracer.aux();
	state.counts = tracer.counts();
	state.sorted.assign(input.size(), 0);
	return state;
}

namespace {

int& at(std::vector<int>& array, int i) {
	return array[static_cast<size_t>(i)];
}

} // namespace

void apply(SortState& state, const Event& event) {
	switch (event.type) {
	case EventType::Compare:
		state.comparisons++;
		break;
	case EventType::Swap:
		std::swap(at(state.values, event.a), at(state.values, event.b));
		state.swaps++;
		break;
	case EventType::Set:
		at(state.values, event.a) = static_cast<int>(event.value);
		state.writes++;
		break;
	case EventType::AuxSet:
		at(state.aux, event.a) = static_cast<int>(event.value);
		state.auxWrites++;
		break;
	case EventType::CountSet:
		at(state.counts, event.a) = static_cast<int>(event.value);
		state.auxWrites++;
		break;
	case EventType::MarkSorted:
		state.sorted[static_cast<size_t>(event.a)] = 1;
		break;
	case EventType::Pivot:
		state.pivot = event.a;
		break;
	case EventType::Range:
		state.rangeLo = event.a;
		state.rangeHi = event.b;
		break;
	case EventType::Call:
	case EventType::Return:
		applyFrame(state.frames, state.calls, event);
		break;
	default: // messages and graph events do not change a sorting state
		break;
	}
}

void undo(SortState& state, const Event& event) {
	switch (event.type) {
	case EventType::Compare:
		state.comparisons--;
		break;
	case EventType::Swap:
		std::swap(at(state.values, event.a), at(state.values, event.b));
		state.swaps--;
		break;
	case EventType::Set:
		at(state.values, event.a) = static_cast<int>(event.old);
		state.writes--;
		break;
	case EventType::AuxSet:
		at(state.aux, event.a) = static_cast<int>(event.old);
		state.auxWrites--;
		break;
	case EventType::CountSet:
		at(state.counts, event.a) = static_cast<int>(event.old);
		state.auxWrites--;
		break;
	case EventType::MarkSorted:
		state.sorted[static_cast<size_t>(event.a)] = static_cast<std::uint8_t>(event.old);
		break;
	case EventType::Pivot:
		state.pivot = static_cast<int>(event.old);
		break;
	case EventType::Range:
		state.rangeLo = pairFirst(event.old);
		state.rangeHi = pairSecond(event.old);
		break;
	case EventType::Call:
	case EventType::Return:
		undoFrame(state.frames, state.calls, event);
		break;
	default: // messages and graph events do not change a sorting state
		break;
	}
}
