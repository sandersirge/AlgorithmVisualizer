#pragma once

#include "gui/mode.hpp"

#include <SFML/Graphics/RenderWindow.hpp>

#include <filesystem>
#include <memory>
#include <optional>
#include <string>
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
		int preset = -1;       // input preset index, -1 = the default input
		bool hideLeft = false; // collapsed side panels
		bool hideRight = false;
	};

	// Runs until the window is closed, or renders a few frames, saves a screenshot and returns.
	// Returns the exit code.
	int run(const std::optional<Screenshot>& screenshot = std::nullopt);

private:
	void loadFonts();
	void layoutPanels();
	void leftPanel(float height);
	void rightPanel(float x, float height);
	// Panel widths: full when open, a narrow strip with buttons when collapsed
	float leftWidth() const;
	float rightWidth() const;
	sf::FloatRect canvasArea() const;
	// Keys the app handles itself (quit, panels). Returns true when used.
	bool appKey(const sf::Event::KeyPressed& key);
	Mode& mode() { return *modes_[static_cast<size_t>(active_)]; }

	sf::RenderWindow window_;
	std::vector<std::unique_ptr<Mode>> modes_;
	int active_ = 0;
	int forcedTab_ = -1; // tab to select on the next frame
	bool leftOpen_ = true;
	bool rightOpen_ = true;
	bool imguiReady_ = false;
};
