#pragma once

#include "gui/mode.hpp"

#include <SFML/Graphics/RenderWindow.hpp>

#include <filesystem>
#include <memory>
#include <optional>
#include <string>
#include <utility>
#include <vector>

// The window: panels around a drawing area, one tab per mode
class App {
public:
	App();
	~App();
	App(const App&) = delete;
	App& operator=(const App&) = delete;

	// What to capture with --screenshot: a tab, a playback step and the output file
	struct Screenshot {
		std::filesystem::path file;
		int mode = 0;
		std::size_t step = 0;
		std::string algorithm; // algorithm id, empty = the default one
		std::string view;      // e.g. "benchmark" (the sorting tab's chart), empty = the default view
		std::vector<std::pair<std::string, std::string>> options; // --option name=value, tab-specific
		int preset = -1;       // input preset index, -1 = the default input
		bool hideLeft = false; // collapsed side panels
		bool hideRight = false;
		float scale = 1.f; // interface scale (1 = 100%)
	};

	// Runs until the window is closed, or renders a few frames, saves a screenshot and returns.
	// Settings are loaded from and saved to settingsFile (none when empty); screenshots ignore them.
	// Returns the exit code.
	int run(const std::optional<Screenshot>& screenshot = std::nullopt,
	        const std::filesystem::path& settingsFile = {});

private:
	void loadFonts();
	// The interface scale from the setting, or detected when the setting is automatic
	float wantedScale() const;
	// Sets the interface scale and rebuilds fonts and styles (call between frames)
	void applyScale(float factor);
	void layoutPanels();
	void leftPanel(float height);
	void rightPanel(float x, float height);
	void aboutDialog();
	// Panel widths: full when open, a narrow strip with buttons when collapsed
	float leftWidth() const;
	float rightWidth() const;
	// Below 1 when the scaled panels would leave too little room for the drawing area
	float panelFit() const;
	sf::FloatRect canvasArea() const;
	// Keys the app handles itself (quit, panels, about). Returns true when used.
	bool appKey(const sf::Event::KeyPressed& key);
	Mode& mode() { return *modes_[static_cast<size_t>(active_)]; }
	void applySettings(const Settings& settings);
	// Saves the settings (unless taking a screenshot) and closes the window
	void quit();

	sf::RenderWindow window_;
	std::vector<std::unique_ptr<Mode>> modes_;
	int active_ = 0;
	int forcedTab_ = -1; // tab to select on the next frame
	bool leftOpen_ = true;
	bool rightOpen_ = true;
	bool imguiReady_ = false;
	bool openAbout_ = false;
	float scaleSetting_ = 0.f;           // interface scale chosen by the user; 0 = automatic
	std::filesystem::path settingsFile_; // empty: settings are not kept (screenshots)
};
