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

#include <memory>
#include <optional>
#include <string>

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

	// The run reads these, so they are replaced only after the player dropped its generator
	std::unique_ptr<Grid> runGrid_;
	std::unique_ptr<SearchProblem> problem_;
	std::unique_ptr<GraphTracer> tracer_;
};
