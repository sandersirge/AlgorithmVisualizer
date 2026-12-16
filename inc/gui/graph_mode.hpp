#pragma once

#include "core/edit_history.hpp"
#include "core/graph.hpp"
#include "core/graph_algorithms.hpp"
#include "core/graph_state.hpp"
#include "core/graph_tracer.hpp"
#include "core/paths.hpp"
#include "core/player.hpp"
#include "gui/caption.hpp"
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
	void saveSettings(Settings& settings) const override;
	void loadSettings(const Settings& settings) override;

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
	sf::Vector2f positionOf(int node, sf::FloatRect area) const;
	std::optional<int> nodeAt(sf::Vector2f point, sf::FloatRect area) const;
	std::optional<int> edgeAt(sf::Vector2f point, sf::FloatRect area) const;
	// The edge drawn between u and v in the run's state (path searches: the parent link)
	int edgeBetween(int u, int v) const;
	std::string edgeName(int edge) const;
	std::string_view algorithmId() const override { return entry().id(); }
	std::string_view algorithmName() const override { return entry().name(); }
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
	void popups();

	Graph graph_;
	std::vector<Entry> entries_;
	int entryIndex_ = 0;
	int presetIndex_ = 0;
	int nodeCount_ = 10;
	int seed_ = 4;
	bool showWeights_ = true;
	bool showValues_ = true;

	// Editing
	int dragNode_ = -1;
	bool dragged_ = false;
	int edgeFrom_ = -1; // right-drag from this node makes an edge
	sf::Vector2f mouse_;
	int hoverNode_ = -1;
	int hoverEdge_ = -1;
	int popupNode_ = -1;
	int popupEdge_ = -1;
	int queryFrom_ = -1; // the clicked distance matrix cell (row, column), -1 = none
	int queryTo_ = -1;
	bool openNodePopup_ = false;
	bool openEdgePopup_ = false;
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
