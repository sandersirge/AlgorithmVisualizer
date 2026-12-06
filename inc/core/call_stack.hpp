#pragma once

#include "core/event.hpp"

#include <array>
#include <cstdint>
#include <functional>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

// The active calls of a recursive algorithm (merge sort's mergeSort(lo, hi), Tarjan's
// strongConnect(v), ...). Algorithms push a frame when a call starts and pop it when it returns
// (Event::Call and Event::Return); the sorting and graph states keep the frames, so the call stack
// can be shown at every step and goes back with the step-back button like everything else.
struct Frame {
	int kind = 0; // which function of the algorithm (index into its CallSignature list)
	std::array<int, 3> args{-1, -1, -1};

	bool operator==(const Frame&) const = default;
};

// Which part of the array a sorting call works on, read from its arguments
enum class CallRange : std::uint8_t {
	None,
	LoHi,     // a[args[0]..args[1]]
	LoLength, // a[args[0]..args[0] + args[1] - 1]
};

// How a function of an algorithm is shown: name and up to three parameters. Parameters whose bit is
// set in nodeParams are nodes or cells and are shown by name ("C", "(4, 7)") instead of as numbers.
struct CallSignature {
	std::string_view name;
	std::array<std::string_view, 3> params{};
	std::uint8_t nodeParams = 0;
	CallRange range = CallRange::LoHi;

	// The index range a sorting call works on; {-1, -1} when it has none
	std::pair<int, int> rangeOf(const Frame& frame) const {
		switch (range) {
		case CallRange::LoHi:
			return {frame.args[0], frame.args[1]};
		case CallRange::LoLength:
			return {frame.args[0], frame.args[0] + frame.args[1] - 1};
		default:
			return {-1, -1};
		}
	}

	int arity() const {
		int count = 0;
		for (std::string_view param : params) {
			count += !param.empty();
		}
		return count;
	}
};

// Call: push frame {kind = value, args = a, b, c}. Return: pop the top frame, which the event repeats
// (same fields) so it can be pushed back by undo.
Event callEvent(const Frame& frame, int line);
Event returnEvent(const Frame& frame, int line);
Frame frameOf(const Event& event);

// For the states' apply/undo: changes the stack for Call/Return events, ignores the rest
void applyFrame(std::vector<Frame>& frames, long long& calls, const Event& event);
void undoFrame(std::vector<Frame>& frames, long long& calls, const Event& event);

// "mergeSort(0, 14)"; nodeName names node parameters
std::string formatCall(const CallSignature& signature, const Frame& frame,
                       const std::function<std::string(int)>& nodeName);
