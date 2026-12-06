#include "core/call_stack.hpp"

Event callEvent(const Frame& frame, int line) {
	return {.type = EventType::Call,
	        .line = toLine(line),
	        .a = frame.args[0],
	        .b = frame.args[1],
	        .c = frame.args[2],
	        .value = frame.kind};
}

Event returnEvent(const Frame& frame, int line) {
	Event event = callEvent(frame, line);
	event.type = EventType::Return;
	return event;
}

Frame frameOf(const Event& event) {
	return {.kind = static_cast<int>(event.value), .args = {event.a, event.b, event.c}};
}

void applyFrame(std::vector<Frame>& frames, long long& calls, const Event& event) {
	if (event.type == EventType::Call) {
		frames.push_back(frameOf(event));
		calls++;
	} else if (event.type == EventType::Return) {
		frames.pop_back();
	}
}

void undoFrame(std::vector<Frame>& frames, long long& calls, const Event& event) {
	if (event.type == EventType::Call) {
		frames.pop_back();
		calls--;
	} else if (event.type == EventType::Return) {
		frames.push_back(frameOf(event));
	}
}

std::string formatCall(const CallSignature& signature, const Frame& frame,
                       const std::function<std::string(int)>& nodeName) {
	std::string text(signature.name);
	text += '(';
	for (int i = 0; i < signature.arity(); i++) {
		if (i > 0) {
			text += ", ";
		}
		int arg = frame.args[static_cast<size_t>(i)];
		bool node = (signature.nodeParams >> i & 1) != 0;
		text += node && nodeName ? nodeName(arg) : std::to_string(arg);
	}
	text += ')';
	return text;
}
