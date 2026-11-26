#include "core/number_input.hpp"

#include <algorithm>

ParsedNumbers parseNumbers(std::string_view text, int maxValue) {
	ParsedNumbers result;
	auto digit = [](char c) { return c >= '0' && c <= '9'; };
	for (std::size_t i = 0; i < text.size();) {
		if (digit(text[i])) {
			long long value = 0;
			for (; i < text.size() && digit(text[i]); i++) {
				// Stop growing far above any useful limit, so long digit runs cannot overflow
				value = std::min<long long>(value * 10 + (text[i] - '0'), 1'000'000'000);
			}
			result.clamped |= value > maxValue;
			result.values.push_back(static_cast<int>(std::min<long long>(value, maxValue)));
		} else {
			result.negative |= text[i] == '-' && i + 1 < text.size() && digit(text[i + 1]);
			i++;
		}
	}
	return result;
}
