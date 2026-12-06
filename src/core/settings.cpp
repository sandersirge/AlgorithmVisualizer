#include "core/settings.hpp"

#include <algorithm>
#include <cerrno>
#include <charconv>
#include <cmath>
#include <cstdlib>
#include <format>
#include <fstream>
#include <sstream>
#include <system_error>

namespace {

std::string_view trim(std::string_view text) {
	auto space = [](char c) { return c == ' ' || c == '\t' || c == '\r' || c == '\n'; };
	while (!text.empty() && space(text.front())) {
		text.remove_prefix(1);
	}
	while (!text.empty() && space(text.back())) {
		text.remove_suffix(1);
	}
	return text;
}

// Keys and values are single lines; a key cannot contain '='
std::string oneLine(std::string_view text, bool key) {
	std::string result(trim(text));
	for (char& c : result) {
		if (c == '\n' || c == '\r' || (key && c == '=')) {
			c = ' ';
		}
	}
	return result;
}

} // namespace

Settings Settings::parse(std::string_view text) {
	Settings settings;
	while (!text.empty()) {
		std::size_t end = text.find('\n');
		std::string_view line = trim(text.substr(0, end));
		text.remove_prefix(end == std::string_view::npos ? text.size() : end + 1);
		std::size_t equals = line.find('=');
		if (line.empty() || line.front() == '#' || equals == std::string_view::npos) {
			continue;
		}
		std::string_view key = trim(line.substr(0, equals));
		if (!key.empty()) {
			settings.values_[std::string(key)] = std::string(trim(line.substr(equals + 1)));
		}
	}
	return settings;
}

std::string Settings::serialize() const {
	std::string text = "# Algorithm Visualizer settings (delete this file to start from the defaults)\n";
	for (const auto& [key, value] : values_) {
		text += std::format("{} = {}\n", key, value);
	}
	return text;
}

Settings Settings::load(const std::filesystem::path& file) {
	std::ifstream in(file, std::ios::binary);
	if (!in) {
		return {};
	}
	std::ostringstream text;
	text << in.rdbuf();
	return parse(text.str());
}

bool Settings::save(const std::filesystem::path& file) const {
	std::error_code error;
	if (file.has_parent_path()) {
		std::filesystem::create_directories(file.parent_path(), error);
	}
	// Write a temporary file first, so a crash never leaves half a settings file
	std::filesystem::path temporary = file;
	temporary += ".tmp";
	{
		std::ofstream out(temporary, std::ios::binary | std::ios::trunc);
		if (!(out << serialize()) || !out.flush()) {
			return false;
		}
	}
	std::filesystem::rename(temporary, file, error);
	if (error) {
		// Some platforms do not replace an existing file on rename
		std::filesystem::remove(file, error);
		std::filesystem::rename(temporary, file, error);
	}
	return !error;
}

void Settings::set(std::string_view key, std::string_view value) {
	std::string k = oneLine(key, true);
	if (!k.empty()) {
		values_[k] = oneLine(value, false);
	}
}

void Settings::setInt(std::string_view key, long long value) {
	set(key, std::to_string(value));
}

void Settings::setDouble(std::string_view key, double value) {
	set(key, std::format("{}", value));
}

void Settings::setBool(std::string_view key, bool value) {
	set(key, value ? "true" : "false");
}

std::optional<std::string> Settings::get(std::string_view key) const {
	auto it = values_.find(key);
	if (it == values_.end()) {
		return std::nullopt;
	}
	return it->second;
}

std::string Settings::getString(std::string_view key, std::string_view fallback) const {
	return get(key).value_or(std::string(fallback));
}

long long Settings::getInt(std::string_view key, long long fallback, long long lo, long long hi) const {
	auto text = get(key);
	if (!text) {
		return fallback;
	}
	long long value = 0;
	const char* last = text->data() + text->size();
	auto [end, error] = std::from_chars(text->data(), last, value);
	if (error != std::errc{} || end != last) {
		return fallback;
	}
	return std::clamp(value, lo, hi);
}

double Settings::getDouble(std::string_view key, double fallback, double lo, double hi) const {
	auto text = get(key);
	if (!text || text->empty()) {
		return fallback;
	}
	// strtod: floating point std::from_chars is missing from older standard libraries. The app never
	// changes the C locale, so the decimal point is always '.'.
	char* end = nullptr;
	errno = 0;
	double value = std::strtod(text->c_str(), &end);
	if (errno != 0 || end != text->c_str() + text->size() || std::isnan(value)) {
		return fallback;
	}
	return std::clamp(value, lo, hi);
}

bool Settings::getBool(std::string_view key, bool fallback) const {
	auto text = get(key);
	if (text == "true" || text == "1") {
		return true;
	}
	if (text == "false" || text == "0") {
		return false;
	}
	return fallback;
}

namespace {

// An environment variable as a path; empty when it is not set
[[maybe_unused]] std::filesystem::path pathFromEnvironment(const char* name) {
	const char* value = std::getenv(name);
	return value && *value ? std::filesystem::path(value) : std::filesystem::path{};
}

} // namespace

std::filesystem::path defaultSettingsFile() {
#if defined(_WIN32)
	// _wgetenv: getenv gives the ANSI code page, which cannot spell every user name
	const wchar_t* appData = _wgetenv(L"APPDATA");
	std::filesystem::path base =
	    appData && *appData ? std::filesystem::path(appData) : std::filesystem::path{};
	return base.empty() ? base : base / "AlgorithmVisualizer" / "settings.ini";
#elif defined(__APPLE__)
	std::filesystem::path home = pathFromEnvironment("HOME");
	return home.empty() ? home
	                    : home / "Library" / "Application Support" / "AlgorithmVisualizer" / "settings.ini";
#else
	std::filesystem::path base = pathFromEnvironment("XDG_CONFIG_HOME");
	if (base.empty()) {
		std::filesystem::path home = pathFromEnvironment("HOME");
		if (home.empty()) {
			return {};
		}
		base = home / ".config";
	}
	return base / "algorithm-visualizer" / "settings.ini";
#endif
}

std::filesystem::path defaultExportFolder() {
#if defined(_WIN32)
	const wchar_t* profile = _wgetenv(L"USERPROFILE");
	std::filesystem::path home =
	    profile && *profile ? std::filesystem::path(profile) : std::filesystem::path{};
#else
	std::filesystem::path home = pathFromEnvironment("HOME");
#endif
	if (home.empty()) {
		std::error_code error;
		return std::filesystem::current_path(error);
	}
	return home / "Pictures" / "Algorithm Visualizer";
}
