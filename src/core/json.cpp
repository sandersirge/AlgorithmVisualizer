// The JSON reader and writer of core/json.hpp; web/src/app/core/scenario.ts has the same rules
#include "core/json.hpp"

#include <array>
#include <charconv>
#include <cmath>
#include <cstdlib>
#include <format>
#include <limits>
#include <string>
#include <string_view>

Json Json::array(Array items) {
	Json json;
	json.value_ = std::move(items);
	return json;
}

Json Json::object(Object members) {
	Json json;
	json.value_ = std::move(members);
	return json;
}

const Json* Json::find(std::string_view key) const {
	if (!isObject()) {
		return nullptr;
	}
	const Object& members = asObject();
	for (auto it = members.rbegin(); it != members.rend(); ++it) {
		if (it->first == key) {
			return &it->second;
		}
	}
	return nullptr;
}

Json& Json::push(Json item) {
	std::get<Array>(value_).push_back(std::move(item));
	return *this;
}

Json& Json::set(std::string key, Json value) {
	std::get<Object>(value_).emplace_back(std::move(key), std::move(value));
	return *this;
}

namespace {

// Digits without trailing zeros and the decimal exponent: the value is 0.DIGITS * 10^point
struct Decimal {
	std::string digits;
	int point = 0;
};

// A positive number written by std::format ("0.00012", "123.5", "1.25e-05") as digits and exponent
Decimal fromText(std::string_view text) {
	Decimal decimal;
	std::size_t e = text.find('e');
	std::string_view mantissa = text.substr(0, e);
	int exponent = e == std::string_view::npos ? 0 : std::atoi(std::string(text.substr(e + 1)).c_str());
	std::size_t dot = mantissa.find('.');
	int before = static_cast<int>(dot == std::string_view::npos ? mantissa.size() : dot);
	for (char c : mantissa) {
		if (c >= '0' && c <= '9') {
			decimal.digits += c;
		}
	}
	// Leading zeros move the point; trailing zeros go
	std::size_t zeros = decimal.digits.find_first_not_of('0');
	if (zeros == std::string::npos) {
		return {"0", 1};
	}
	decimal.digits.erase(0, zeros);
	decimal.point = before - static_cast<int>(zeros) + exponent;
	while (decimal.digits.size() > 1 && decimal.digits.back() == '0') {
		decimal.digits.pop_back();
	}
	return decimal;
}

// The decimal value as text, as JavaScript's Number.prototype.toString lays it out
std::string layout(bool negative, const Decimal& decimal) {
	const std::string& d = decimal.digits;
	int k = static_cast<int>(d.size());
	int n = decimal.point;
	std::string text = negative ? "-" : "";
	if (k <= n && n <= 21) {
		text += d + std::string(static_cast<std::size_t>(n - k), '0');
	} else if (0 < n && n <= 21) {
		text += d.substr(0, static_cast<std::size_t>(n)) + "." + d.substr(static_cast<std::size_t>(n));
	} else if (-6 < n && n <= 0) {
		text += "0." + std::string(static_cast<std::size_t>(-n), '0') + d;
	} else {
		int exponent = n - 1;
		text += d.substr(0, 1);
		if (k > 1) {
			text += "." + d.substr(1);
		}
		text += std::format("e{}{}", exponent < 0 ? '-' : '+', std::abs(exponent));
	}
	return text;
}

// The decimal rounded to p digits, halves up (the web version rounds the same way)
Decimal rounded(const Decimal& exact, std::size_t p) {
	if (exact.digits.size() <= p) {
		return exact;
	}
	Decimal result{exact.digits.substr(0, p), exact.point};
	if (exact.digits[p] >= '5') {
		int i = static_cast<int>(p) - 1;
		while (i >= 0 && result.digits[static_cast<std::size_t>(i)] == '9') {
			result.digits[static_cast<std::size_t>(i)] = '0';
			i--;
		}
		if (i < 0) {
			result.digits.insert(result.digits.begin(), '1');
			result.digits.pop_back();
			result.point++;
		} else {
			result.digits[static_cast<std::size_t>(i)]++;
		}
	}
	while (result.digits.size() > 1 && result.digits.back() == '0') {
		result.digits.pop_back();
	}
	return result;
}

std::string scientific(const Decimal& decimal) {
	std::string text = decimal.digits.substr(0, 1);
	if (decimal.digits.size() > 1) {
		text += "." + decimal.digits.substr(1);
	}
	return text + std::format("e{}", decimal.point - 1);
}

constexpr int MAX_DEPTH = 100;

class Parser {
public:
	explicit Parser(std::string_view text) : text_(text) {}

	JsonParse run() {
		JsonParse result;
		skipSpace();
		result.value = value(0);
		if (!error_) {
			skipSpace();
			if (at_ < text_.size()) {
				fail("text after the end of the value");
			}
		}
		if (error_) {
			result.value = Json();
			result.error = error_;
		}
		return result;
	}

private:
	void fail(std::string message) {
		if (error_) {
			return;
		}
		JsonError error;
		error.offset = at_;
		std::size_t lineStart = 0;
		for (std::size_t i = 0; i < at_ && i < text_.size(); i++) {
			if (text_[i] == '\n') {
				error.line++;
				lineStart = i + 1;
			}
		}
		error.column = static_cast<int>(at_ - lineStart) + 1;
		error.message = std::move(message);
		error_ = std::move(error);
	}

	void unexpected() {
		if (at_ >= text_.size()) {
			fail("unexpected end of the text");
			return;
		}
		auto c = static_cast<unsigned char>(text_[at_]);
		fail(c >= 0x20 && c < 0x7f ? std::format("unexpected character '{}'", static_cast<char>(c))
		                           : std::format("unexpected character (code {})", c));
	}

	void skipSpace() {
		while (at_ < text_.size() &&
		       (text_[at_] == ' ' || text_[at_] == '\t' || text_[at_] == '\n' || text_[at_] == '\r')) {
			at_++;
		}
	}

	bool literal(std::string_view word) {
		if (text_.substr(at_, word.size()) != word) {
			return false;
		}
		at_ += word.size();
		return true;
	}

	Json value(int depth) {
		if (at_ >= text_.size()) {
			unexpected();
			return {};
		}
		char c = text_[at_];
		if (c == '{' || c == '[') {
			if (depth >= MAX_DEPTH) {
				fail("nested too deeply");
				return {};
			}
			return c == '{' ? object(depth + 1) : array(depth + 1);
		}
		if (c == '"') {
			return string();
		}
		if (c == '-' || (c >= '0' && c <= '9')) {
			return number();
		}
		if (literal("true")) {
			return true;
		}
		if (literal("false")) {
			return false;
		}
		if (literal("null")) {
			return nullptr;
		}
		unexpected();
		return {};
	}

	Json object(int depth) {
		at_++; // {
		Json result = Json::object();
		skipSpace();
		if (at_ < text_.size() && text_[at_] == '}') {
			at_++;
			return result;
		}
		while (!error_) {
			skipSpace();
			if (at_ >= text_.size() || text_[at_] != '"') {
				if (at_ >= text_.size()) {
					unexpected();
				} else {
					fail("expected a string key");
				}
				break;
			}
			std::size_t keyAt = at_;
			Json key = string();
			if (error_) {
				break;
			}
			if (result.find(key.asString())) {
				at_ = keyAt;
				fail(std::format("duplicate key \"{}\"", key.asString()));
				break;
			}
			skipSpace();
			if (at_ >= text_.size() || text_[at_] != ':') {
				if (at_ >= text_.size()) {
					unexpected();
				} else {
					fail("expected ':' after a key");
				}
				break;
			}
			at_++;
			skipSpace();
			Json member = value(depth);
			if (error_) {
				break;
			}
			result.set(key.asString(), std::move(member));
			skipSpace();
			if (at_ < text_.size() && text_[at_] == ',') {
				at_++;
				continue;
			}
			if (at_ < text_.size() && text_[at_] == '}') {
				at_++;
				return result;
			}
			if (at_ >= text_.size()) {
				unexpected();
			} else {
				fail("expected ',' or '}' in an object");
			}
		}
		return {};
	}

	Json array(int depth) {
		at_++; // [
		Json result = Json::array();
		skipSpace();
		if (at_ < text_.size() && text_[at_] == ']') {
			at_++;
			return result;
		}
		while (!error_) {
			skipSpace();
			Json item = value(depth);
			if (error_) {
				break;
			}
			result.push(std::move(item));
			skipSpace();
			if (at_ < text_.size() && text_[at_] == ',') {
				at_++;
				continue;
			}
			if (at_ < text_.size() && text_[at_] == ']') {
				at_++;
				return result;
			}
			if (at_ >= text_.size()) {
				unexpected();
			} else {
				fail("expected ',' or ']' in an array");
			}
		}
		return {};
	}

	static bool digit(char c) { return c >= '0' && c <= '9'; }

	Json number() {
		std::size_t start = at_;
		auto digits = [this] {
			std::size_t from = at_;
			while (at_ < text_.size() && digit(text_[at_])) {
				at_++;
			}
			return at_ > from;
		};
		auto invalid = [this, start] {
			at_ = start;
			fail("invalid number");
			return Json();
		};
		if (text_[at_] == '-') {
			at_++;
		}
		if (at_ < text_.size() && text_[at_] == '0') {
			at_++;
		} else if (!digits()) {
			return invalid();
		}
		if (at_ < text_.size() && text_[at_] == '.') {
			at_++;
			if (!digits()) {
				return invalid();
			}
		}
		if (at_ < text_.size() && (text_[at_] == 'e' || text_[at_] == 'E')) {
			at_++;
			if (at_ < text_.size() && (text_[at_] == '+' || text_[at_] == '-')) {
				at_++;
			}
			if (!digits()) {
				return invalid();
			}
		}
		if (at_ < text_.size() && (digit(text_[at_]) || text_[at_] == '.')) {
			return invalid(); // "01", "1.2.3"
		}
		// strtod, not from_chars: floating-point from_chars needs macOS 26 (the package targets older)
		std::string copy(text_.substr(start, at_ - start));
		double value = std::strtod(copy.c_str(), nullptr);
		if (!std::isfinite(value)) {
			at_ = start;
			fail("number out of range");
			return {};
		}
		return value;
	}

	static int hexValue(char c) {
		if (c >= '0' && c <= '9') {
			return c - '0';
		}
		if (c >= 'a' && c <= 'f') {
			return c - 'a' + 10;
		}
		if (c >= 'A' && c <= 'F') {
			return c - 'A' + 10;
		}
		return -1;
	}

	// Four hex digits after "\u" (at_ on the backslash); -1 when invalid
	int unicodeEscape() {
		if (at_ + 6 > text_.size()) {
			return -1;
		}
		int code = 0;
		for (std::size_t i = at_ + 2; i < at_ + 6; i++) {
			int h = hexValue(text_[i]);
			if (h < 0) {
				return -1;
			}
			code = code * 16 + h;
		}
		return code;
	}

	static void appendUtf8(std::string& out, std::uint32_t code) {
		if (code < 0x80) {
			out += static_cast<char>(code);
		} else if (code < 0x800) {
			out += static_cast<char>(0xc0 | (code >> 6));
			out += static_cast<char>(0x80 | (code & 0x3f));
		} else if (code < 0x10000) {
			out += static_cast<char>(0xe0 | (code >> 12));
			out += static_cast<char>(0x80 | ((code >> 6) & 0x3f));
			out += static_cast<char>(0x80 | (code & 0x3f));
		} else {
			out += static_cast<char>(0xf0 | (code >> 18));
			out += static_cast<char>(0x80 | ((code >> 12) & 0x3f));
			out += static_cast<char>(0x80 | ((code >> 6) & 0x3f));
			out += static_cast<char>(0x80 | (code & 0x3f));
		}
	}

	Json string() {
		std::size_t start = at_;
		at_++; // "
		std::string out;
		while (true) {
			if (at_ >= text_.size()) {
				at_ = start;
				fail("unterminated string");
				return {};
			}
			auto c = static_cast<unsigned char>(text_[at_]);
			if (c == '"') {
				at_++;
				return out;
			}
			if (c < 0x20) {
				fail("control character in a string");
				return {};
			}
			if (c != '\\') {
				out += static_cast<char>(c);
				at_++;
				continue;
			}
			if (at_ + 1 >= text_.size()) {
				at_ = start;
				fail("unterminated string");
				return {};
			}
			char e = text_[at_ + 1];
			std::string_view simple = "\"\\/bfnrt";
			std::string_view meaning = "\"\\/\b\f\n\r\t";
			if (std::size_t k = simple.find(e); k != std::string_view::npos) {
				out += meaning[k];
				at_ += 2;
				continue;
			}
			if (e != 'u') {
				fail(e >= 0x20 && e < 0x7f ? std::format("invalid escape '\\{}'", e) : "invalid escape");
				return {};
			}
			int code = unicodeEscape();
			if (code < 0) {
				fail("invalid \\u escape");
				return {};
			}
			if (code >= 0xdc00 && code <= 0xdfff) {
				fail("lone surrogate in a \\u escape");
				return {};
			}
			if (code >= 0xd800 && code <= 0xdbff) {
				std::size_t high = at_;
				at_ += 6;
				int low = at_ + 1 < text_.size() && text_[at_] == '\\' && text_[at_ + 1] == 'u'
				              ? unicodeEscape()
				              : -1;
				if (low < 0xdc00 || low > 0xdfff) {
					at_ = high;
					fail("lone surrogate in a \\u escape");
					return {};
				}
				appendUtf8(out, 0x10000 + ((static_cast<std::uint32_t>(code) - 0xd800) << 10) +
				                    (static_cast<std::uint32_t>(low) - 0xdc00));
				at_ += 6;
				continue;
			}
			appendUtf8(out, static_cast<std::uint32_t>(code));
			at_ += 6;
		}
	}

	std::string_view text_;
	std::size_t at_ = 0;
	std::optional<JsonError> error_;
};

void writeString(std::string& out, const std::string& text) {
	out += '"';
	for (char ch : text) {
		auto c = static_cast<unsigned char>(ch);
		switch (c) {
		case '"':
			out += "\\\"";
			break;
		case '\\':
			out += "\\\\";
			break;
		case '\b':
			out += "\\b";
			break;
		case '\f':
			out += "\\f";
			break;
		case '\n':
			out += "\\n";
			break;
		case '\r':
			out += "\\r";
			break;
		case '\t':
			out += "\\t";
			break;
		default:
			if (c < 0x20) {
				out += std::format("\\u{:04x}", c);
			} else {
				out += ch;
			}
		}
	}
	out += '"';
}

// Pretty style: on one line when it holds no containers (and, for an array, no strings)
bool inlined(const Json& value) {
	if (value.isArray()) {
		for (const Json& item : value.asArray()) {
			if (item.isArray() || item.isObject() || item.isString()) {
				return false;
			}
		}
		return true;
	}
	for (const auto& [key, member] : value.asObject()) {
		if (member.isArray() || member.isObject()) {
			return false;
		}
	}
	return true;
}

void write(std::string& out, const Json& value, JsonStyle style, int depth) {
	switch (value.type()) {
	case Json::Type::Null:
		out += "null";
		return;
	case Json::Type::Bool:
		out += value.asBool() ? "true" : "false";
		return;
	case Json::Type::Number:
		out += formatJsonNumber(value.asNumber());
		return;
	case Json::Type::String:
		writeString(out, value.asString());
		return;
	case Json::Type::Array:
	case Json::Type::Object:
		break;
	}
	bool isArray = value.isArray();
	std::size_t count = isArray ? value.asArray().size() : value.asObject().size();
	out += isArray ? '[' : '{';
	if (count > 0) {
		bool pretty = style == JsonStyle::Pretty;
		bool oneLine = pretty && depth > 0 && inlined(value);
		std::string indent =
		    pretty && !oneLine ? "\n" + std::string(static_cast<std::size_t>(depth + 1) * 2, ' ') : "";
		for (std::size_t i = 0; i < count; i++) {
			if (i > 0) {
				out += oneLine ? ", " : ",";
			}
			out += indent;
			if (isArray) {
				write(out, value.asArray()[i], style, depth + 1);
			} else {
				const auto& [key, member] = value.asObject()[i];
				writeString(out, key);
				out += pretty ? ": " : ":";
				write(out, member, style, depth + 1);
			}
		}
		if (pretty && !oneLine) {
			out += "\n" + std::string(static_cast<std::size_t>(depth) * 2, ' ');
		}
	}
	out += isArray ? ']' : '}';
}

} // namespace

std::string formatJsonNumber(double value) {
	if (!std::isfinite(value)) {
		return "null";
	}
	if (value == 0.0) {
		return "0";
	}
	bool negative = value < 0;
	double magnitude = std::abs(value);
	if (magnitude <= std::numeric_limits<float>::max() &&
	    static_cast<double>(static_cast<float>(magnitude)) == magnitude) {
		auto single = static_cast<float>(magnitude);
		// The float's exact digits (at most 100 here), then the fewest that read back as the float.
		// Reading goes through a double, as the parser and the web version read it.
		Decimal exact = fromText(std::format("{:.99e}", magnitude));
		for (std::size_t p = 1; p <= 9; p++) {
			Decimal candidate = rounded(exact, p);
			double back = std::strtod(scientific(candidate).c_str(), nullptr);
			if (static_cast<float>(back) == single) {
				return layout(negative, candidate);
			}
		}
	}
	// The shortest text that reads back as the double (to_chars, as std::format: macOS 13.3 has it)
	std::array<char, 64> buffer{};
	auto written =
	    std::to_chars(buffer.data(), buffer.data() + buffer.size(), magnitude, std::chars_format::scientific);
	return layout(negative, fromText(std::string_view(buffer.data(), written.ptr)));
}

std::string writeJson(const Json& value, JsonStyle style) {
	std::string out;
	write(out, value, style, 0);
	return out;
}

std::string JsonError::text() const {
	return std::format("line {}, column {}: {}", line, column, message);
}

JsonParse parseJson(std::string_view text) {
	return Parser(text).run();
}
