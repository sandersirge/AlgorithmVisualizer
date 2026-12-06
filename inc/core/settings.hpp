#pragma once

#include <filesystem>
#include <functional>
#include <map>
#include <optional>
#include <string>
#include <string_view>

// Settings that are kept between runs of the app (speed, open panels, the last tab and algorithm, ...),
// saved as a small text file with one "key = value" per line. Lines starting with # are comments.
// Unknown keys are kept, and values that do not parse fall back to the default.
class Settings {
public:
	static Settings parse(std::string_view text);
	std::string serialize() const;

	// An empty Settings when the file does not exist or cannot be read
	static Settings load(const std::filesystem::path& file);
	// Creates the folder if needed. Returns false when the file cannot be written.
	bool save(const std::filesystem::path& file) const;

	void set(std::string_view key, std::string_view value);
	void setInt(std::string_view key, long long value);
	void setDouble(std::string_view key, double value);
	void setBool(std::string_view key, bool value);

	std::optional<std::string> get(std::string_view key) const;
	std::string getString(std::string_view key, std::string_view fallback) const;
	// The value clamped to [lo, hi], or the fallback when it is missing or not a number
	long long getInt(std::string_view key, long long fallback, long long lo, long long hi) const;
	double getDouble(std::string_view key, double fallback, double lo, double hi) const;
	bool getBool(std::string_view key, bool fallback) const;

	bool empty() const { return values_.empty(); }
	bool operator==(const Settings&) const = default;

private:
	std::map<std::string, std::string, std::less<>> values_;
};

// Where the app keeps its settings file: %APPDATA%\AlgorithmVisualizer on Windows,
// ~/Library/Application Support/AlgorithmVisualizer on macOS, $XDG_CONFIG_HOME/algorithm-visualizer
// (default ~/.config) elsewhere. Empty when none of these can be found.
std::filesystem::path defaultSettingsFile();

// Where the app saves step logs and GIF recordings: Pictures/Algorithm Visualizer in the user's home
// folder (%USERPROFILE% on Windows, $HOME elsewhere); the current folder when there is no home.
std::filesystem::path defaultExportFolder();
