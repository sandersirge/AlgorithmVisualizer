#pragma once

// Checks the Call/Return events of a recorded run (the call stack panel's frames): every return pops
// the frame on top, kinds index the algorithm's signatures, and algorithms without signatures make no
// calls. Returns the deepest stack and the number of calls.
#include "check.hpp"
#include "core/call_stack.hpp"
#include "core/event.hpp"

#include <algorithm>
#include <string>
#include <vector>

namespace test {

struct CallStats {
	int maxDepth = 0;
	int calls = 0;
	int openAtEnd = 0; // frames still on the stack after the last event
};

inline CallStats checkCalls(const std::vector<Event>& events, const std::vector<CallSignature>& signatures,
                            const std::string& name) {
	CallStats stats;
	std::vector<Frame> stack;
	bool kindsOk = true;
	bool returnsOk = true;
	for (const Event& event : events) {
		if (event.type == EventType::Call) {
			Frame frame = frameOf(event);
			kindsOk = kindsOk && frame.kind >= 0 && frame.kind < static_cast<int>(signatures.size());
			stack.push_back(frame);
			stats.calls++;
			stats.maxDepth = std::max(stats.maxDepth, static_cast<int>(stack.size()));
		} else if (event.type == EventType::Return) {
			returnsOk = returnsOk && !stack.empty() && stack.back() == frameOf(event);
			if (!stack.empty()) {
				stack.pop_back();
			}
		}
	}
	stats.openAtEnd = static_cast<int>(stack.size());
	check(kindsOk, name + ": call kinds index the signatures");
	check(returnsOk, name + ": every return pops the frame on top");
	if (signatures.empty()) {
		check(stats.calls == 0, name + ": no calls without call signatures");
	}
	return stats;
}

} // namespace test
