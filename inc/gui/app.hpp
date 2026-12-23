#pragma once

#include "core/gif_writer.hpp"
#include "gui/file_dialog.hpp"
#include "gui/mode.hpp"
#include "gui/panel_layout.hpp"
#include "gui/search.hpp"
#include "gui/tour.hpp"

#include <SFML/Graphics/RenderWindow.hpp>
#include <SFML/Graphics/Texture.hpp>
#include <SFML/System/Clock.hpp>

#include <array>
#include <cstdint>
#include <filesystem>
#include <memory>
#include <optional>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

// The window: panels around a drawing area, one tab per mode
class App {
public:
	App();
	~App();
	App(const App&) = delete;
	App& operator=(const App&) = delete;

	// What to capture with --screenshot (a PNG), --record (a GIF) or --step-log (text): a tab, a
	// playback step and the output file
	struct Screenshot {
		enum class Output { Picture, Gif, StepLog };
		Output output = Output::Picture;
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
		// --record: the GIF shows `frames` steps evenly spread from `step` to `lastStep` (0 = the end
		// of the run), `delay` hundredths of a second each
		std::size_t lastStep = 0;
		int frames = 60;
		int delay = 10;
		// Frames per recorded step: 1 shows each step at rest; more draw the step's animation in
		// between (the `delay` is shared among them)
		int motion = 1;
	};

	// Runs until the window is closed, or renders a few frames, saves a screenshot and returns.
	// Settings are loaded from and saved to settingsFile (none when empty); screenshots ignore them.
	// scenario: a scenario file, JSON text or code to open (--scenario; its tab is shown).
	// Returns the exit code.
	int run(const std::optional<Screenshot>& screenshot = std::nullopt,
	        const std::filesystem::path& settingsFile = {}, const std::string& scenario = {});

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
	// Panel widths as shown (in window pixels): eased while a panel opens or closes, a narrow strip with
	// buttons when collapsed
	float leftWidth() const;
	float rightWidth() const;
	// The width an open panel is laid out at: wider than shown while it slides in or out
	float openWidth(panel_layout::Side side) const;
	// Below 1 when the scaled panels would leave too little room for the drawing area
	float panelFit() const;
	// Moves the shown widths towards the panels' state (at once when instant or motion is reduced)
	void animatePanels(float dt, bool instant);
	void togglePanel(panel_layout::Side side);
	// The drag zone on a panel's inner edge: resize, double-click for the default width
	void panelEdge(panel_layout::Side side, float height);
	sf::FloatRect canvasArea() const;
	// The status bar along the bottom of the window (app_status.cpp): its height (0 when turned off),
	// drawing it, and picking up new export and scenario messages as its notice
	float statusHeight() const;
	void statusBar();
	void watchNotices();
	// The toolbar above the drawing area (app_toolbar.cpp): its height (0 in tabs without edit tools and
	// in focus mode, where only the focus and "?" buttons float over the drawing), drawing it, and the list
	// of shortcuts
	float toolbarHeight() const;
	void toolBar();
	void shortcutList();
	// Focus mode: the panels and the toolbar slide out of the window (gui/panel_layout.hpp)
	bool focusButton(bool raised);
	void setFocus(bool on);
	// The search palette (app_search.cpp; what it finds: gui/search.hpp): opening it with a query, its
	// button in the panel header, drawing it, and doing what was chosen
	void openSearch(std::string_view query);
	bool searchButton();
	void searchPalette();
	void choose(const search::Entry& entry);
	void doAction(std::string_view id);
	// The short tour (app_tour.cpp; its steps and rules: gui/tour.hpp): starting it at a step, ending it
	// (done: it does not start by itself again), its keys and buttons, and drawing it over everything. It
	// opens panels and cards for a step in the live layout; what was there is kept and put back.
	void startTour(int step);
	void endTour(bool done);
	void showTourStep(int step);
	void restoreTourPanels();
	void moveTour(tour::Move move);
	void tourKey(const sf::Event::KeyPressed& key);
	std::vector<tour::Step> tourSteps() const;
	bool tourPoints(std::string_view part) const;
	std::vector<tour::Rect> tourTargets() const;
	void tourScroll(panel_layout::Side side);
	void tourCard();
	// Keys the app handles itself (quit, panels, about). Returns true when used.
	bool appKey(const sf::Event::KeyPressed& key);
	Mode& mode() { return *modes_[static_cast<size_t>(active_)]; }
	const Mode& mode() const { return *modes_[static_cast<size_t>(active_)]; }
	void applySettings(const Settings& settings);
	// Saves the settings (unless taking a screenshot) and closes the window
	void quit();
	// The Export section of the right panel: save the step log, record the drawing area as a GIF
	void exportSection();
	void saveStepLog();
	void startRecording();
	void stopRecording();
	// While recording: adds the drawing area to the GIF when it changed (after drawing a frame)
	void recordFrame();
	// The window's pixels in a rectangle, as RGBA
	std::vector<std::uint8_t> capture(sf::IntRect rect);
	// For --screenshot, --record and --step-log: renders the frames and writes the file
	int headlessFrame(const Screenshot& screenshot, int frame);
	// A new file name in the export folder: algoviz-<name>-<date and time>.<extension>; the name is the
	// algorithm id unless given
	std::filesystem::path exportFile(std::string_view extension, std::string_view name = {});
	// The Scenario section below Export: save the tab's input as a file, copy it as a code, load a
	// file, code or link, or pasted JSON
	void scenarioSection();
	void saveScenario();
	void copyScenarioCode();
	// Loads a scenario file, JSON text, code or link into its tab. switchTab: show that tab (else a
	// scenario of another tab is an error). Returns what to tell the user; false when nothing loaded.
	bool openScenario(std::string_view source, bool switchTab, std::string& message);

	sf::RenderWindow window_;
	std::vector<std::unique_ptr<Mode>> modes_;
	int active_ = 0;
	int forcedTab_ = -1;         // tab to select on the next frame
	panel_layout::State layout_; // panel widths and open state (kept in the settings)
	// The panels' shown widths in unscaled pixels; panelsSettled_: false until the first frame places them
	panel_layout::Tween leftShown_{panel_layout::LEFT.initial};
	panel_layout::Tween rightShown_{panel_layout::RIGHT.initial};
	bool panelsSettled_ = false;
	// Focus mode (not kept between runs), and how much of the toolbar shows: 1 = all, 0 = slid out
	bool focus_ = false;
	panel_layout::Tween toolbarShown_{1.f};
	// An edge drag: which panel, where the mouse and the shown and open widths were when it started
	std::optional<panel_layout::Side> dragging_;
	float dragMouse_ = 0.f;
	float dragShown_ = 0.f;
	float dragWidth_ = 0.f;
	bool imguiReady_ = false;
	bool openAbout_ = false;
	bool openShortcuts_ = false;
	// The search palette: shown (it takes every key then), its text, the entries it was opened with, the
	// results of the text and the selected one, and the recently chosen algorithms
	bool searchOpen_ = false;
	bool searchOpening_ = false;
	std::array<char, 128> searchText_{};
	std::vector<search::Entry> searchEntries_;
	std::vector<search::Result> searchResults_;
	int searchSelected_ = 0;
	bool searchScroll_ = false; // bring the selected result into view
	std::vector<std::string> recent_;
	// The tour while it is shown: its step and what to put back; whether it was ended before (setting
	// app.tour_done, not saved while unknown); where the panels' targets were drawn; the panels' scroll
	// positions to go back to
	struct Tour {
		panel_layout::State layout;
		bool focus = false;
		int at = 0;
		tour::Step step;
	};
	std::optional<Tour> tour_;
	std::vector<std::string> tourUnfolded_; // the cards it unfolded, by key
	std::optional<bool> tourDone_;
	tour::Rect tourTabs_, tourControls_, tourSearch_;
	std::array<std::optional<float>, 2> tourScroll_;
	float scaleSetting_ = 0.f;           // interface scale chosen by the user; 0 = automatic
	std::filesystem::path settingsFile_; // empty: settings are not kept (screenshots)

	struct Recording {
		std::unique_ptr<GifWriter> gif;
		std::filesystem::path file;
		sf::IntRect area;
		std::vector<std::uint8_t> pending; // the last frame captured: written when the next one differs
		sf::Clock clock;
		float pendingSince = 0.f; // when the pending frame appeared (seconds since the start)
		float lastCapture = -1.f;
	};
	std::optional<Recording> recording_;
	sf::Texture captureTexture_;
	std::string exportMessage_; // "Saved ..." after an export
	file_dialog::Dialog scenarioDialog_;
	std::string scenarioSource_;  // the Load field: a file, code or link
	std::string scenarioJson_;    // the Paste JSON box
	std::string scenarioMessage_; // what the last save, copy or load did
	// The status bar (setting app.status_bar) and its notice: the last message, shown NOTICE_SECONDS
	bool statusBarOn_ = true;
	std::string notice_;
	sf::Clock noticeClock_;
	std::string seenExport_; // exportMessage_ and scenarioMessage_ as last shown in the notice
	std::string seenScenario_;
	sf::Clock statusClock_; // the playing dot's pulse
	// --record: the steps to capture
	std::vector<std::size_t> recordSteps_;
	std::unique_ptr<GifWriter> headlessGif_;
};
