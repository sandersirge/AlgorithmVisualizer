#pragma once

#include <coroutine>
#include <exception>
#include <iterator>
#include <optional>
#include <utility>

// A minimal lazy generator for C++20 coroutines. A function that returns Generator<T> and uses
// co_yield produces one value each time next() is called; nothing runs before the first call.
// (std::generator is C++23 but still missing from some standard libraries, so this small one is used.)
//
// Recursive algorithms pass on a sub-generator's values with YIELD_FROM (a range-for loop):
//     YIELD_FROM(sortRange(t, lo, mid));

#define YIELD_FROM(generator)                                                                                \
	for (const auto& yielded_ : generator)                                                                   \
	co_yield yielded_

template <typename T>
class Generator {
public:
	struct promise_type {
		std::optional<T> current;
		std::exception_ptr exception;

		Generator get_return_object() {
			return Generator{std::coroutine_handle<promise_type>::from_promise(*this)};
		}
		std::suspend_always initial_suspend() noexcept { return {}; }
		std::suspend_always final_suspend() noexcept { return {}; }
		std::suspend_always yield_value(T value) {
			current = std::move(value);
			return {};
		}
		void return_void() {}
		void unhandled_exception() { exception = std::current_exception(); }
	};

	using Handle = std::coroutine_handle<promise_type>;

	Generator() = default;
	explicit Generator(Handle handle) : handle_(handle) {}
	Generator(Generator&& other) noexcept : handle_(std::exchange(other.handle_, nullptr)) {}
	Generator& operator=(Generator&& other) noexcept {
		if (this != &other) {
			destroy();
			handle_ = std::exchange(other.handle_, nullptr);
		}
		return *this;
	}
	Generator(const Generator&) = delete;
	Generator& operator=(const Generator&) = delete;
	~Generator() { destroy(); }

	// True while the coroutine may still produce values
	bool valid() const { return handle_ && !handle_.done(); }

	// Runs the coroutine to its next co_yield. Returns the value, or nothing when it has finished.
	std::optional<T> next() {
		if (!valid()) {
			return std::nullopt;
		}
		handle_.promise().current.reset();
		handle_.resume();
		if (handle_.promise().exception) {
			std::rethrow_exception(std::exchange(handle_.promise().exception, nullptr));
		}
		if (handle_.done()) {
			return std::nullopt;
		}
		return std::move(handle_.promise().current);
	}

	// Input iterator so a generator works in a range-for loop
	class Iterator {
	public:
		using iterator_category = std::input_iterator_tag;
		using value_type = T;
		using difference_type = std::ptrdiff_t;

		Iterator() = default;
		explicit Iterator(Generator* generator) : generator_(generator) { advance(); }

		const T& operator*() const { return *value_; }
		Iterator& operator++() {
			advance();
			return *this;
		}
		void operator++(int) { advance(); }
		bool operator==(std::default_sentinel_t) const { return !value_.has_value(); }

	private:
		void advance() { value_ = generator_->next(); }

		Generator* generator_ = nullptr;
		std::optional<T> value_;
	};

	Iterator begin() { return Iterator{this}; }
	std::default_sentinel_t end() { return {}; }

private:
	void destroy() {
		if (handle_) {
			handle_.destroy();
			handle_ = nullptr;
		}
	}

	Handle handle_ = nullptr;
};
