#pragma once

#include <cstddef>
#include <cstdint>
#include <optional>
#include <string>
#include <string_view>
#include <utility>
#include <variant>
#include <vector>

// A small JSON reader and writer (no third-party library): objects keep their members in the order
// they were added or read. Used for scenarios (core/scenario.hpp). The web version
// (web/src/app/core/scenario.ts) writes byte for byte the same text and reports the same errors.
class Json {
public:
	enum class Type : std::uint8_t { Null, Bool, Number, String, Array, Object };
	using Array = std::vector<Json>;
	using Member = std::pair<std::string, Json>;
	using Object = std::vector<Member>;

	Json() = default; // null
	Json(std::nullptr_t) {}
	Json(bool value) : value_(value) {}
	Json(int value) : value_(static_cast<double>(value)) {}
	Json(long long value) : value_(static_cast<double>(value)) {}
	Json(double value) : value_(value) {}
	Json(const char* value) : value_(std::string(value)) {}
	Json(std::string value) : value_(std::move(value)) {}
	Json(std::string_view value) : value_(std::string(value)) {}
	static Json array(Array items = {});
	static Json object(Object members = {});

	Type type() const { return static_cast<Type>(value_.index()); }
	bool isNull() const { return type() == Type::Null; }
	bool isBool() const { return type() == Type::Bool; }
	bool isNumber() const { return type() == Type::Number; }
	bool isString() const { return type() == Type::String; }
	bool isArray() const { return type() == Type::Array; }
	bool isObject() const { return type() == Type::Object; }
	// The value of that type (the caller checks the type first)
	bool asBool() const { return std::get<bool>(value_); }
	double asNumber() const { return std::get<double>(value_); }
	const std::string& asString() const { return std::get<std::string>(value_); }
	const Array& asArray() const { return std::get<Array>(value_); }
	const Object& asObject() const { return std::get<Object>(value_); }

	// A member of an object (the last one with that key), or nullptr
	const Json* find(std::string_view key) const;
	// Appends an item to an array / a member to an object; returns this
	Json& push(Json item);
	Json& set(std::string key, Json value);

	bool operator==(const Json& other) const { return value_ == other.value_; }

private:
	std::variant<std::nullptr_t, bool, double, std::string, Array, Object> value_;
};

// Compact: no spaces or newlines. Pretty: two spaces per level; arrays and objects that hold no arrays
// or objects stay on one line ("[1, 2, 3]", {"x": 1, "y": 2}), except arrays of strings (one per line)
enum class JsonStyle : std::uint8_t { Compact, Pretty };
std::string writeJson(const Json& value, JsonStyle style = JsonStyle::Pretty);

// A number as JSON writes it: integers in full ("120"), other values as the shortest text that reads
// back as the same number, as JavaScript writes numbers ("0.25", "1e-7", "1.5e+21"). A value that is a
// 32-bit float (a graph node position) gets the shortest text that reads back as the same float.
// NaN and infinities become "null".
std::string formatJsonNumber(double value);

struct JsonError {
	std::size_t offset = 0; // bytes from the start
	int line = 1;           // counted from 1
	int column = 1;
	std::string message;
	// "line 3, column 14: expected ',' or '}' in an object"
	std::string text() const;
};

struct JsonParse {
	Json value;
	std::optional<JsonError> error;
	bool ok() const { return !error; }
};

// Strict JSON (RFC 8259): one value, whitespace around it; duplicate keys are an error; at most 100
// levels of nesting
JsonParse parseJson(std::string_view text);
