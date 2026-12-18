// The operation lists of the data structures tab: random ones from a seed, typed ones, and as text
#include "core/random.hpp"
#include "core/structures.hpp"

#include <algorithm>
#include <cctype>
#include <format>
#include <span>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

namespace {

bool isWord(std::string_view word, std::initializer_list<std::string_view> words) {
	return std::ranges::find(words, word) != words.end();
}

// What can be typed for a structure, for the error messages
std::string_view operationWords(StructureKind kind) {
	switch (kind) {
	case StructureKind::Heap:
		return "insert, extract or build";
	case StructureKind::UnionFind:
		return "union or find";
	default:
		return "insert, delete or find";
	}
}

std::string_view example(StructureKind kind) {
	switch (kind) {
	case StructureKind::Heap:
		return "build 9 4 7 1, insert 3, extract";
	case StructureKind::UnionFind:
		return "union 1 2, union 3 4, find 2";
	default:
		return "insert 50 30 70, delete 30, find 70";
	}
}

} // namespace

std::vector<Operation> randomOperations(StructureKind kind, int size, std::uint64_t seed) {
	size = std::clamp(size, MIN_SIZE, MAX_SIZE);
	Rng rng(seed);
	std::vector<Operation> ops;
	if (kind == StructureKind::UnionFind) {
		ops.push_back({.kind = StructOpKind::Create, .a = size});
		for (int i = 0; i < size * 2 / 3; i++) {
			int a = rng.uniform(0, size - 1);
			int b = rng.uniform(0, size - 1);
			ops.push_back({.kind = StructOpKind::Union, .a = a, .b = b});
		}
		for (int i = 0; i < 3; i++) {
			ops.push_back({.kind = StructOpKind::Find, .a = rng.uniform(0, size - 1)});
		}
		return ops;
	}
	std::vector<int> keys;
	keys.reserve(static_cast<size_t>(std::max(size, 0)));
	for (int i = 0; i < size; i++) {
		keys.push_back(rng.uniform(1, MAX_RANDOM_KEY));
	}
	if (kind == StructureKind::Heap) {
		int half = (size + 1) / 2;
		ops.push_back({.kind = StructOpKind::Build, .keys = {keys.begin(), keys.begin() + half}});
		for (int i = half; i < size; i++) {
			ops.push_back({.kind = StructOpKind::Insert, .a = keys[static_cast<size_t>(i)]});
		}
		for (int i = 0; i < std::min(3, size); i++) {
			ops.push_back({.kind = StructOpKind::ExtractMin});
		}
		return ops;
	}
	for (int key : keys) {
		ops.push_back({.kind = StructOpKind::Insert, .a = key});
	}
	ops.push_back({.kind = StructOpKind::Find, .a = keys[static_cast<size_t>(rng.uniform(0, size - 1))]});
	ops.push_back({.kind = StructOpKind::Find, .a = rng.uniform(1, MAX_RANDOM_KEY)});
	std::vector<int> order = keys;
	rng.shuffle(std::span(order));
	for (int i = 0; i < size / 3; i++) {
		ops.push_back({.kind = StructOpKind::Delete, .a = order[static_cast<size_t>(i)]});
	}
	if (kind == StructureKind::HashChaining || kind == StructureKind::HashProbing) {
		for (int i = 0; i < 2; i++) {
			ops.push_back({.kind = StructOpKind::Insert, .a = rng.uniform(1, MAX_RANDOM_KEY)});
		}
	}
	return ops;
}

ParsedOperations parseOperations(std::string_view text, StructureKind kind) {
	ParsedOperations result;
	bool heap = kind == StructureKind::Heap;
	bool sets = kind == StructureKind::UnionFind;
	StructOpKind standard = sets ? StructOpKind::Union : StructOpKind::Insert;
	StructOpKind verb = standard;
	std::vector<Operation>& ops = result.operations;
	int pending = -1; // union: the first element, waiting for the second
	bool negative = false;
	bool clamped = false;
	bool odd = false;
	std::string previous; // the last word
	auto fail = [&](std::string message) {
		result.operations.clear();
		result.error = std::move(message);
		return result;
	};
	auto lower = [](char c) { return static_cast<char>(std::tolower(static_cast<unsigned char>(c))); };
	std::size_t i = 0;
	while (i < text.size()) {
		char c = lower(text[i]);
		if (std::isdigit(static_cast<unsigned char>(c))) {
			negative = negative || (i > 0 && text[i - 1] == '-');
			long long value = 0;
			while (i < text.size() && std::isdigit(static_cast<unsigned char>(text[i]))) {
				value = std::min(value * 10 + (text[i] - '0'), 1'000'000'000LL);
				i++;
			}
			previous.clear();
			if (sets) {
				if (value >= MAX_ELEMENTS) {
					return fail(std::format("Union-find elements are 0..{}.", MAX_ELEMENTS - 1));
				}
				int element = static_cast<int>(value);
				if (verb == StructOpKind::Find) {
					ops.push_back({.kind = StructOpKind::Find, .a = element});
				} else if (pending < 0) {
					pending = element;
				} else {
					ops.push_back({.kind = StructOpKind::Union, .a = pending, .b = element});
					pending = -1;
				}
				continue;
			}
			if (value > MAX_KEY) {
				clamped = true;
				value = MAX_KEY;
			}
			int key = static_cast<int>(value);
			if (heap && verb == StructOpKind::Delete) {
				return fail("A heap only takes out its smallest key: use extract.");
			}
			if (heap && verb == StructOpKind::Find) {
				return fail("A heap has no find: it only knows where its smallest key is.");
			}
			if (verb == StructOpKind::Build) {
				ops.back().keys.push_back(key);
			} else {
				ops.push_back({.kind = verb, .a = key});
			}
			continue;
		}
		if (!std::isalpha(static_cast<unsigned char>(c))) {
			i++;
			continue;
		}
		std::string word;
		while (i < text.size() && std::isalpha(static_cast<unsigned char>(text[i]))) {
			word += lower(text[i]);
			i++;
		}
		std::string before = std::exchange(previous, word);
		StructOpKind next = standard;
		if (isWord(word, {"and", "then"})) {
			continue;
		}
		if (word == "min") {
			// "extract min", "delete min"
			if (isWord(before, {"extract", "pop", "extractmin", "deletemin"})) {
				continue;
			}
			if (!heap || !isWord(before, {"delete", "remove", "del", "erase", "rm", "d"})) {
				return fail(std::format("Unknown word \"{}\": use {}.", word, operationWords(kind)));
			}
			next = StructOpKind::ExtractMin;
		} else if (isWord(word, {"insert", "add", "ins", "push", "put", "i"})) {
			next = StructOpKind::Insert;
		} else if (isWord(word, {"delete", "remove", "del", "erase", "rm", "d"})) {
			next = StructOpKind::Delete;
		} else if (isWord(word, {"find", "search", "contains", "lookup", "has", "get", "f", "s"})) {
			next = StructOpKind::Find;
		} else if (isWord(word, {"extract", "pop", "extractmin", "deletemin"})) {
			next = StructOpKind::ExtractMin;
		} else if (isWord(word, {"build", "heapify"})) {
			next = StructOpKind::Build;
		} else if (isWord(word, {"union", "join", "merge", "u"})) {
			next = StructOpKind::Union;
		} else {
			return fail(std::format("Unknown word \"{}\": use {}.", word, operationWords(kind)));
		}
		bool allowed = sets   ? next == StructOpKind::Union || next == StructOpKind::Find
		               : heap ? next != StructOpKind::Union
		                      : next == StructOpKind::Insert || next == StructOpKind::Delete ||
		                            next == StructOpKind::Find;
		if (!allowed) {
			return fail(std::format("\"{}\" does not work here: use {}.", word, operationWords(kind)));
		}
		if (pending >= 0) {
			odd = true;
			pending = -1;
		}
		if (next == StructOpKind::ExtractMin) {
			ops.push_back({.kind = StructOpKind::ExtractMin});
			verb = standard;
		} else if (next == StructOpKind::Build) {
			ops.push_back({.kind = StructOpKind::Build});
			verb = StructOpKind::Build;
		} else {
			verb = next;
		}
	}
	odd = odd || pending >= 0;
	std::erase_if(ops, [](const Operation& op) { return op.kind == StructOpKind::Build && op.keys.empty(); });
	if (ops.empty()) {
		return fail(std::format("Type operations, e.g. {}", example(kind)));
	}
	std::string note;
	if (static_cast<int>(ops.size()) > MAX_OPERATIONS) {
		ops.resize(MAX_OPERATIONS);
		note += std::format("Only the first {} operations are used. ", MAX_OPERATIONS);
	}
	if (negative) {
		note += "Minus signs were ignored. ";
	}
	if (clamped) {
		note += std::format("Keys above {} became {}. ", MAX_KEY, MAX_KEY);
	}
	if (odd) {
		note += "Union takes two elements: a single one was ignored. ";
	}
	if (!note.empty()) {
		note.pop_back();
	}
	result.note = note;
	if (sets) {
		int largest = 1;
		for (const Operation& op : ops) {
			largest = std::max({largest, op.a, op.b});
		}
		ops.insert(ops.begin(), Operation{.kind = StructOpKind::Create, .a = largest + 1});
	}
	return result;
}

std::string operationText(const Operation& operation, StructureKind kind) {
	switch (operation.kind) {
	case StructOpKind::Insert:
		return std::format("insert {}", operation.a);
	case StructOpKind::Delete:
		return std::format("delete {}", operation.a);
	case StructOpKind::Find:
		return std::format("find {}", operation.a);
	case StructOpKind::ExtractMin:
		return "extract";
	case StructOpKind::Build: {
		std::string text = "build";
		for (int key : operation.keys) {
			text += std::format(" {}", key);
		}
		return text;
	}
	case StructOpKind::Union:
		return std::format("union {} {}", operation.a, operation.b);
	case StructOpKind::Create:
		return kind == StructureKind::UnionFind ? std::format("make {} sets", operation.a)
		                                        : std::string("new table");
	}
	return {};
}

std::string operationsText(const std::vector<Operation>& operations, StructureKind kind) {
	std::string text;
	for (const Operation& op : operations) {
		if (op.kind == StructOpKind::Create) {
			continue;
		}
		if (!text.empty()) {
			text += ", ";
		}
		text += operationText(op, kind);
	}
	return text;
}
