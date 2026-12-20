#pragma once

#include "core/edit_history.hpp"
#include "core/graph.hpp"
#include "core/graph_algorithms.hpp"
#include "core/graph_state.hpp"
#include "core/graph_tracer.hpp"
#include "core/paths.hpp"
#include "core/player.hpp"
#include "gui/caption.hpp"
#include "gui/context_popup.hpp"
#include "gui/file_dialog.hpp"
#include "gui/player_mode.hpp"

#include <SFML/Graphics/Color.hpp>

#include <memory>
#include <optional>
#include <string>
#include <vector>

// The graph tab: a node/edge editor, preset graphs, and both the path searches and the graph
// algorithms (all pairs, spanning trees, topological sort, components)
class GraphMode : public PlayerMode<GraphState> {
public:
	GraphMode();

	const char* name() const override { return "Graph"; }
	void controls() override;
	void info() override;
	void update(double seconds) override;
	void draw(sf::RenderTarget& target, sf::FloatRect area) override;
	bool keyPressed(const sf::Event::KeyPressed& key) override;
	void mouseEvent(const sf::Event& event, sf::Vector2f mouse, sf::FloatRect area) override;
	bool selectAlgorithm(std::string_view id) override;
	bool selectPreset(int index) override;
	std::span<const toolbar::Item> toolbarItems() const override { return toolbar::graphItems(); }
	ToolbarLook toolbarLook(std::string_view id) const override;
	// Selects a tool, or undo, redo, layout, fit, zoom_in, zoom_out, zoom (back to 100%)
	void toolbarAction(std::string_view id) override;
	// Editing while a node is dragged or an edge drawn
	status_bar::Info status() const override {
		status_bar::Info info = PlayerMode::status();
		if ((dragNode_ >= 0 && dragged_) || edgeFrom_ >= 0 || draft_.active()) {
			info.state = status_bar::State::Editing;
		}
		return info;
	}
	void saveSettings(Settings& settings) const override;
	void loadSettings(const Settings& settings) override;
	std::optional<Scenario> scenario() const override;
	// The graph replaces the edited one (an undo step); an algorithm that needs a directed or an
	// undirected graph switches Directed (with a note), as choosing it does
	std::string loadScenario(const Scenario& scenario, std::vector<std::string>& notes) override;

	// The menu asked for or open, what it belongs to, and whether an item is enabled (for the tests)
	context_menu::Target menuTarget() const { return menu_.target(); }
	context_menu::State menuState() const;
	// Carries out an item of the menu
	void menuAction(std::string_view id, int value = 0);

private:
	// One entry of the algorithm list: a path search or a graph algorithm
	struct Entry {
		const PathAlgorithm* path = nullptr;
		const GraphAlgorithm* graph = nullptr;
		std::string_view id() const { return path ? path->id : graph->id; }
		std::string_view name() const { return path ? path->name : graph->name; }
		const std::vector<std::string_view>& pseudocode() const {
			return path ? path->pseudocode : graph->pseudocode;
		}
		std::string_view stepUnit() const { return path ? path->stepUnit : graph->stepUnit; }
		const std::vector<CallSignature>& calls() const { return path ? path->calls : graph->calls; }
		std::string_view family() const {
			return path ? std::string_view{"Shortest path (start to goal)"} : graph->family;
		}
	};

	const Entry& entry() const { return entries_[static_cast<size_t>(entryIndex_)]; }
	void restartRun();
	void generate(bool newSeed);
	// Forgets the hovered, dragged and edge-drawing nodes and edges: after nodes or edges were removed
	// or the whole graph was replaced, their indexes may point elsewhere or past the end
	void forgetPointers();
	// Records the edits made since the last call as one undo step, once no edit is in progress;
	// force records an unfinished popup or widget edit too (not a mouse drag)
	void commitEdits(bool force = false);
	void undoEdit(bool redo);
	// Where the graph is drawn: the drawing area below the caption, with a margin
	static sf::FloatRect graphArea(sf::FloatRect area);
	// A node's position on the screen: its place in the unit square scaled to graphArea, then the
	// zoom and pan of the view (and while a layout animates, on the way from its old place)
	sf::Vector2f positionOf(int node, sf::FloatRect area) const;
	// The inverse: a point on the screen in the unit square of node positions
	sf::Vector2f toGraph(sf::Vector2f point, sf::FloatRect area) const;
	// Zoom by factor around a point on the screen (positions scale, node sizes and text do not)
	void zoomAt(sf::Vector2f point, float factor, sf::FloatRect area);
	// Zoom and pan so the nodes fill the view
	void fitView();
	// Arranges the graph with the force-directed layout (an undo step), animated
	void layoutGraph();
	// Replaces the graph with the edge list in importText_ (an undo step); errors go to importErrors_
	void importEdgeList();
	// Reads the file importPath_ (UTF-8) into importText_; errors go to importErrors_
	void loadEdgeFile();
	void importExportPanel();
	// A new edge with a weight that fits its length
	void connect(int from, int to);
	// Removes a node, else an edge (-1 = none). Returns false when there is neither.
	bool removeAt(int node, int edge);
	std::optional<int> nodeAt(sf::Vector2f point, sf::FloatRect area) const;
	std::optional<int> edgeAt(sf::Vector2f point, sf::FloatRect area) const;
	// The edge drawn between u and v in the run's state (path searches: the parent link)
	int edgeBetween(int u, int v) const;
	std::string edgeName(int edge) const;
	std::string_view algorithmId() const override { return entry().id(); }
	std::string_view algorithmName() const override { return entry().name(); }
	std::string inputSummary() const override {
		return status_bar::graphInput(graph_.nodes().size(), graph_.edges().size());
	}
	const std::vector<std::string_view>& pseudocode() const override { return entry().pseudocode(); }
	std::string_view stepUnit() const override { return entry().stepUnit(); }
	const std::vector<CallSignature>& callSignatures() const override { return entry().calls(); }
	std::string nodeName(int node) const override { return Graph::nodeName(node); }
	std::string describe(const Event& event) const override;
	Caption captionFor(const Event* event) const override;
	std::string nodeValues(int node) const;
	void matrixTable();
	// The path of the clicked matrix cell, by the next-hop matrix (empty: none, or not known yet)
	std::vector<int> queryPath() const;
	// The text above the matrix: how to query, or the queried path and its cost
	void queryText();
	bool setOption(std::string_view name, std::string_view value) override;
	// The menu of the node, else the edge, else the empty space at a point of the window
	void openMenu(sf::Vector2f point, int node, int edge, bool byKey = false);
	void drawMenu();
	// The right button went down: an edge drawn from the node there, or a click that opens the menu
	void rightPress(sf::Vector2f point, sf::FloatRect area);

	Graph graph_;
	std::vector<Entry> entries_;
	int entryIndex_ = 0;
	int presetIndex_ = 0;
	int nodeCount_ = 10;
	int seed_ = 4;
	bool showWeights_ = true;
	bool showValues_ = true;

	// The view: positions scale by zoom_ around the middle of graphArea, then move by pan_ pixels
	float zoom_ = 1.f;
	sf::Vector2f pan_;
	bool panning_ = false; // dragging with the middle mouse button
	sf::Vector2f panFrom_;
	// A layout moves the nodes from these positions over LAYOUT_SECONDS (empty: no animation)
	std::vector<GraphNode> layoutFrom_;
	double layoutStart_ = 0.0;
	double clock_ = 0.0; // seconds since the tab started (update)
	// Import and export of edge lists
	std::string importText_;
	std::string importPath_;
	file_dialog::Dialog importDialog_;
	bool importDirected_ = false;
	std::vector<std::string> importErrors_;
	std::string exportNote_;
	// The TSP tour cost needs all-pairs distances of the run's graph: computed once per run
	std::vector<long long> tourDistances_;

	// Editing
	int dragNode_ = -1;
	bool dragged_ = false;
	context_menu::Press rightPress_; // may still become a click
	int edgeFrom_ = -1;              // right-drag from this node makes an edge, with any tool
	toolbar::GraphTool tool_ = toolbar::GraphTool::Select;
	toolbar::EdgeDraft draft_; // the edge being made with the Add edge tool
	sf::Vector2f mouse_;
	int hoverNode_ = -1;
	int hoverEdge_ = -1;
	// The menu, its node or edge, and its place in the unit square (Add node here)
	ContextPopup menu_;
	int menuNode_ = -1;
	int menuEdge_ = -1;
	sf::Vector2f menuAt_;
	std::string menuOption_; // --option menu=...: opened when the drawing's place is known
	int queryFrom_ = -1;     // the clicked distance matrix cell (row, column), -1 = none
	int queryTo_ = -1;
	sf::FloatRect lastArea_;
	Graph committed_; // graph_ as of the last undo step
	EditHistory<Graph> history_;

	// Step animation: nodes and edges fade to a new colour when a step changes it (nodes also pop and
	// send out a ring). Reset whenever the step shown jumps.
	std::vector<sf::Color> nodeTarget_;
	std::vector<sf::Color> nodeFadeFrom_;
	std::vector<double> nodeFadeStart_;
	std::vector<sf::Color> edgeTarget_;
	std::vector<sf::Color> edgeFadeFrom_;
	std::vector<double> edgeFadeStart_;
	std::size_t fadeEpoch_ = static_cast<std::size_t>(-1);
	double fadeLength_ = 0.0; // seconds, shorter as playback speeds up

	// The run reads these, so they are replaced only after the player dropped its generator
	std::unique_ptr<Graph> runGraph_;
	std::unique_ptr<SearchProblem> problem_;
	std::unique_ptr<GraphTracer> tracer_;
};
