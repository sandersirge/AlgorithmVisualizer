#pragma once

#include "core/scenario.hpp"
#include "core/settings.hpp"
#include "gui/caption.hpp"
#include "gui/status_bar.hpp"
#include "gui/toolbar.hpp"

#include <SFML/Graphics/Rect.hpp>
#include <SFML/Graphics/RenderTarget.hpp>
#include <SFML/Window/Event.hpp>

#include <cstddef>
#include <optional>
#include <span>
#include <string>
#include <string_view>
#include <vector>

// How a toolbar item looks now
struct ToolbarLook {
	bool active = false; // the selected tool
	bool enabled = true;
	bool shown = true;
	std::string text = {}; // of a value ("120%")
};

// One tab of the app (sorting, grid pathfinding, graph algorithms). The app owns the window and the
// panel layout; a mode fills the panels with ImGui widgets and draws its drawing area with SFML.
class Mode {
public:
	virtual ~Mode() = default;

	virtual const char* name() const = 0;
	// ImGui contents of the left panel (below the tabs), the right panel and the playback bar
	virtual void controls() = 0;
	virtual void info() = 0;
	virtual void playback() = 0;

	virtual void update(double seconds) = 0;
	// area = the drawing area in window pixels
	virtual void draw(sf::RenderTarget& target, sf::FloatRect area) = 0;

	// Keys and mouse input that ImGui did not take. Returns true when used.
	// Mouse button releases and sf::Event::FocusLost always arrive, so a drag can always end.
	virtual bool keyPressed(const sf::Event::KeyPressed& key) = 0;
	// Jumps the playback to a step (used by --screenshot)
	virtual void seek(std::size_t /*step*/) {}
	// The playback step shown now, and the caption of that step (used by the tests)
	virtual std::size_t step() const { return 0; }
	virtual Caption currentCaption() const { return {}; }
	// The run as text, one line per step (at most maxSteps), for "Save step log" and --step-log.
	// Empty when the tab has no run.
	virtual std::string stepLog(std::size_t /*maxSteps*/) { return {}; }
	// A short name for exported files (the algorithm id)
	virtual std::string exportName() const { return name(); }
	// Selects an algorithm by its id (used by --screenshot). Returns false if the mode has no such id.
	virtual bool selectAlgorithm(std::string_view /*id*/) { return false; }
	// Switches what the tab shows ("benchmark" for the sorting tab's chart; used by --screenshot).
	// Returns false if the mode has no such view.
	virtual bool selectView(std::string_view /*view*/) { return false; }
	// The view shown now, and switching as the buttons at the top of the controls do (used by the search
	// palette): nothing is measured to its end first
	virtual std::string_view view() const { return "animation"; }
	virtual void switchView(std::string_view /*view*/) {}
	// A tab-specific setting by name (used by --screenshot --option name=value). False if unknown.
	virtual bool setOption(std::string_view /*name*/, std::string_view /*value*/) { return false; }
	// Generates the input from a preset (graph presets, grid mazes) by index (used by --screenshot)
	virtual bool selectPreset(int /*index*/) { return false; }
	virtual void mouseEvent(const sf::Event& /*event*/, sf::Vector2f /*mouse*/, sf::FloatRect /*area*/) {}
	// The tab's input as a scenario (core/scenario.hpp) for "Save scenario" and "Copy code"; nullopt when
	// the tab has none
	virtual std::optional<Scenario> scenario() const { return std::nullopt; }
	// Loads a scenario of this tab: its input (one undo step where the tab has undo), algorithm and step.
	// Returns an error (then nothing changed), or "" and adds notes (an unknown algorithm was kept, ...).
	virtual std::string loadScenario(const Scenario& /*scenario*/, std::vector<std::string>& /*notes*/) {
		return "This tab has no scenarios.";
	}
	// The toolbar above the drawing area (gui/toolbar.hpp): its items (none: only the "?" button), how
	// each looks and what clicking one does; brushWeight: the number its slider edits
	virtual std::span<const toolbar::Item> toolbarItems() const { return {}; }
	virtual ToolbarLook toolbarLook(std::string_view /*id*/) const { return {}; }
	virtual void toolbarAction(std::string_view /*id*/) {}
	virtual int* brushWeight() { return nullptr; }
	// What the tab does now, for the status bar (the app adds the tab name and a GIF recording)
	virtual status_bar::Info status() const { return {}; }
	// Settings kept between runs; each mode uses keys with its own prefix ("sort.", "grid.", ...)
	virtual void saveSettings(Settings& /*settings*/) const {}
	virtual void loadSettings(const Settings& /*settings*/) {}
};
