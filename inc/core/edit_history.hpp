#pragma once

#include <cstddef>
#include <deque>
#include <utility>

// Undo and redo for an editor that works on one value (a grid, a graph): a snapshot of the value is
// kept before every change. Snapshots are cheap here (a few kilobytes), so no diffing is needed.
template <typename T>
class EditHistory {
public:
	static constexpr std::size_t DEFAULT_LIMIT = 200;

	explicit EditHistory(std::size_t limit = DEFAULT_LIMIT) : limit_(limit) {}

	// Remembers `before`, the value just before a change, for undo; forgets everything that could be redone
	void record(T before) {
		undo_.push_back(std::move(before));
		if (undo_.size() > limit_) {
			undo_.pop_front();
		}
		redo_.clear();
	}

	// Replaces `current` with the value before the last change. Returns false if there is none.
	bool undo(T& current) { return step(undo_, redo_, current); }
	// Takes back the last undo. Returns false if there is none.
	bool redo(T& current) { return step(redo_, undo_, current); }

	bool canUndo() const { return !undo_.empty(); }
	bool canRedo() const { return !redo_.empty(); }
	std::size_t undoCount() const { return undo_.size(); }
	std::size_t redoCount() const { return redo_.size(); }
	void clear() {
		undo_.clear();
		redo_.clear();
	}

private:
	static bool step(std::deque<T>& from, std::deque<T>& to, T& current) {
		if (from.empty()) {
			return false;
		}
		to.push_back(std::move(current));
		current = std::move(from.back());
		from.pop_back();
		return true;
	}

	std::size_t limit_;
	std::deque<T> undo_;
	std::deque<T> redo_;
};
