#pragma once

#include "core/edit_history.hpp"
#include "core/graph_state.hpp"
#include "core/graph_tracer.hpp"
#include "core/grid.hpp"
#include "core/paths.hpp"
#include "core/player.hpp"
#include "gui/caption.hpp"
#include "gui/grid_race_view.hpp"
#include "gui/player_mode.hpp"

#include <SFML/Graphics/Color.hpp>

#include <memory>
#include <optional>
#include <string>
#include <vector>

// The grid tab: a wall/weight editor, mazes, and path searches played on the grid
class GridMode : public PlayerMode<GraphState> {
public:
	GridMode();

	const char* name() const override { return "Grid"; }
	void controls() override;
	void info() override;
	void update(double seconds) override;
	void draw(sf::RenderTarget& target, sf::FloatRect area) override;
	bool keyPressed(const sf::Event::KeyPressed& key) override;
	void mouseEvent(const sf::Event& event, sf::Vector2f mouse, sf::FloatRect area) override;
	bool selectAlgorithm(std::string_view id) override;
	bool selectPreset(int index) override;
	bool selectView(std::string_view view) override;
	void seek(std::size_t step) override;
	void playback() override;
	// edit=STEP:X1,Y1-X2,Y2[:WEIGHT]: paints a wall (or weight) line at that step of a dynamic run, as
	// the mouse would (for screenshots of a repair); other options as PlayerMode
	bool setOption(std::string_view name, std::string_view value) override;
	void saveSettings(Settings& settings) const override;
	void loadSettings(const Settings& settings) override;

private:
	enum class Tool { Wall, Erase, Weight, Start, Goal };
	enum class Drag { None, Paint, Erase, Start, Goal };

	// While painting, the run restarts at most this often (and once more when the mouse is released)
	static constexpr double RESTART_INTERVAL = 0.1;

	const PathAlgorithm& algorithm() const { return pathAlgorithms()[static_cast<size_t>(algorithmIndex_)]; }
	// A new run of the selected algorithm on a copy of the edited grid
	void restartRun();
	// Starts the run on runGrid_ (and for dynamic runs a copy of it, which takes changes_)
	void launchRun();
	// Dynamic runs (LPA*, D* Lite): an edit while the run plays does not restart it. The difference
	// between the edited grid and the run's grid at the step shown becomes a cost change at that
	// step (changes after it are dropped: an edit in the past makes a new future). The run is replayed
	// with its changes and seeks back to the step, then repairs its path from there. The player
	// records and undoes the run's events as always, and stepping back past a change shows the grid
	// as it was (gridAt()), so undo and seeking work across edits.
	bool canRepair() const;
	void repairRun();
	// An edit that is not a mouse stroke (undo, clear): a repair when possible, else a restart
	void gridEdited();
	// The run's grid after `step` events: runGrid_ plus the changes made up to then
	Grid gridAt(std::size_t step) const;
	// What the drawing shows: the edited grid while an edit waits for the run, else the run's grid
	Grid shownGrid() const;
	// D* Lite's agent (node group 1) at the step shown, -1 = none
	int agentCell() const;
	// The path at the step shown, from the Path marks and their parents (dynamic runs repair it)
	std::vector<std::pair<int, int>> pathLinks() const;
	void resizeGrid();
	void generate(bool newSeed);
	// The cell under a point of the drawing area, if any
	std::optional<int> cellAt(sf::Vector2f point, sf::FloatRect area) const;
	void editCell(int cell, Drag drag);
	// Edits every cell on the straight line from `from` (exclusive) to `to`, so a fast stroke has no gaps
	void editLine(int from, int to, Drag drag);
	// Records the edits made since the last call as one undo step, once no edit is in progress;
	// force records an unfinished popup or widget edit too (not a mouse drag)
	void commitEdits(bool force = false);
	void undoEdit(bool redo);
	// Distances: steps for BFS/DFS/bidirectional BFS, cost / 10 otherwise
	std::string formatDistance(long long distance) const;
	std::string cellName(int cell) const;
	std::string_view algorithmId() const override { return algorithm().id; }
	std::string_view algorithmName() const override { return algorithm().name; }
	const std::vector<std::string_view>& pseudocode() const override { return algorithm().pseudocode; }
	std::string_view stepUnit() const override { return algorithm().stepUnit; }
	const std::vector<CallSignature>& callSignatures() const override { return algorithm().calls; }
	std::string nodeName(int node) const override { return cellName(node); }
	std::string describe(const Event& event) const override;
	Caption captionFor(const Event* event) const override;
	Caption dynamicCaption(const Event& event) const;
	// "g = 8.4   h = 6.0   f = 14.4" (or steps / distance) for a node of the current run
	std::string numbersFor(int cell, long long distance) const;
	// Cost of the found path in the run's grid
	long long pathCost() const;

	Grid grid_{41, 37};
	int columns_ = 41;
	int rows_ = 37;
	int algorithmIndex_ = 0;
	Tool tool_ = Tool::Wall;
	int brushWeight_ = 5;
	int mazeIndex_ = 0;
	int seed_ = 1;
	bool showNumbers_ = true;
	bool showTree_ = true;   // a short line from each reached cell towards its parent
	bool showRecent_ = true; // the cells changed by the last steps glow
	Drag drag_ = Drag::None;
	int lastEditedCell_ = -1;
	bool runOutdated_ = false;  // grid_ was edited after the run started
	double sinceRestart_ = 0.0; // seconds
	Grid committed_{41, 37};    // grid_ as of the last undo step
	EditHistory<Grid> history_;

	// What the drawing area shows: one search step by step, or a race of several on the same grid
	enum class View { Animation, Race };
	View view_ = View::Animation;
	GridRaceView race_;
	// A new race on the current grid (only while the race is shown)
	void restartRace();

	// Step animation: each cell fades to its new colour (with a small pop) when a step changes its
	// mark, and expanded cells send out a ripple. Reset whenever the step shown jumps.
	struct Ripple {
		int cell;
		double at; // StepClock::time() when it started
		sf::Color color;
	};
	std::vector<NodeMark> shownMarks_;
	std::vector<sf::Color> fadeFrom_;
	std::vector<double> fadeStart_;
	std::vector<Ripple> ripples_;
	std::size_t fadeEpoch_ = static_cast<std::size_t>(-1);
	double fadeLength_ = 0.0; // seconds, shorter as playback speeds up

	// The run reads these, so they are replaced only after the player dropped its generator
	std::unique_ptr<Grid> runGrid_;
	std::unique_ptr<Grid> dynamicGrid_; // the dynamic run's own copy, changed as it applies changes_
	std::vector<CostChange> changes_;
	std::unique_ptr<SearchProblem> problem_;
	std::unique_ptr<GraphTracer> tracer_;
};
