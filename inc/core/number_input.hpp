#pragma once

#include <string_view>
#include <vector>

// Numbers typed by the user for the sorting tab: every run of digits is one number, everything else
// separates them. Minus signs are ignored and numbers above maxValue become maxValue.
struct ParsedNumbers {
	std::vector<int> values;
	bool clamped = false;  // some number was above maxValue
	bool negative = false; // some number had a minus sign in front
};

ParsedNumbers parseNumbers(std::string_view text, int maxValue);
