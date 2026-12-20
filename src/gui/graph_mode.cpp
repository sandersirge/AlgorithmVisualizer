// The graph tab: settings, the algorithm list, runs, undo of edits and keys
#include "gui/graph_mode.hpp"

#include "graph_mode_shared.hpp"

#include "core/edge_list.hpp"
#include "core/graph_layout.hpp"
#include "core/random.hpp"
#include "gui/playback.hpp"
#include "gui/scale.hpp"
#include "gui/theme.hpp"
#include "gui/ui.hpp"

#include <SFML/Graphics/CircleShape.hpp>
#include <SFML/Graphics/VertexArray.hpp>
#include <imgui.h>

#include <algorithm>
#include <cmath>
#include <format>

using namespace graph_view;

GraphMode::GraphMode() : PlayerMode("graph", 3) {
	for (const PathAlgorithm& algorithm : pathAlgorithms()) {
		if (!algorithm.gridOnly) {
			entries_.push_back({&algorithm, nullptr});
		}
	}
	for (const GraphAlgorithm& algorithm : graphAlgorithms()) {
		entries_.push_back({nullptr, &algorithm});
	}
	selectAlgorithm("dijkstra");
	generate(false);
	committed_ = graph_;
}

void GraphMode::saveSettings(Settings& settings) const {
	settings.set("graph.algorithm", entry().id());
	settings.setInt("graph.preset", presetIndex_);
	settings.setInt("graph.nodes", nodeCount_);
	settings.setInt("graph.seed", seed_);
	settings.setBool("graph.directed", graph_.directed());
	saveSpeed(settings);
	settings.setBool("graph.show_weights", showWeights_);
	settings.setBool("graph.show_values", showValues_);
}

void GraphMode::loadSettings(const Settings& settings) {
	selectAlgorithm(settings.getString("graph.algorithm", ""));
	presetIndex_ = static_cast<int>(
	    settings.getInt("graph.preset", presetIndex_, 0, static_cast<long long>(std::size(ALL_PRESETS)) - 1));
	nodeCount_ = static_cast<int>(settings.getInt("graph.nodes", nodeCount_, 2, Graph::MAX_NODES));
	seed_ = static_cast<int>(settings.getInt("graph.seed", seed_, 1, 999'999));
	showWeights_ = settings.getBool("graph.show_weights", showWeights_);
	showValues_ = settings.getBool("graph.show_values", showValues_);
	graph_.setDirected(settings.getBool("graph.directed", graph_.directed()));
	generate(false);
	loadSpeed(settings);
	history_.clear();
	committed_ = graph_;
}

void GraphMode::forgetPointers() {
	hoverNode_ = hoverEdge_ = -1;
	dragNode_ = edgeFrom_ = -1;
	rightPress_.cancel();
	draft_.cancel();
	dragged_ = false;
	menuNode_ = menuEdge_ = -1; // an open menu closes instead of editing another node or edge
	layoutFrom_.clear();
}

void GraphMode::commitEdits(bool force) {
	// A node drag, an edge being drawn, a popup or a slider counts as one edit, recorded when finished
	// (or right away when forced, before an undo)
	bool editing =
	    dragNode_ != -1 || edgeFrom_ != -1 ||
	    (!force && (ImGui::IsAnyItemActive() ||
	                ImGui::IsPopupOpen("", ImGuiPopupFlags_AnyPopupId | ImGuiPopupFlags_AnyPopupLevel)));
	if (editing || graph_ == committed_) {
		return;
	}
	history_.record(committed_);
	committed_ = graph_;
}

void GraphMode::undoEdit(bool redo) {
	if (dragNode_ != -1 || edgeFrom_ != -1) {
		return;
	}
	commitEdits(true);
	if (redo ? history_.redo(graph_) : history_.undo(graph_)) {
		committed_ = graph_;
		forgetPointers();
		restartRun();
	}
}

bool GraphMode::selectAlgorithm(std::string_view id) {
	for (int i = 0; i < static_cast<int>(entries_.size()); i++) {
		if (entries_[static_cast<size_t>(i)].id() == id) {
			entryIndex_ = i;
			// Directed algorithms get a directed graph, undirected ones an undirected graph (as in the web
			// version): the graph stays, only the Directed setting changes (an undo step)
			if (const GraphAlgorithm* algorithm = entry().graph;
			    algorithm && algorithm->kind != GraphKind::Any) {
				graph_.setDirected(algorithm->kind == GraphKind::Directed);
			}
			if (runGraph_) {
				restartRun();
			}
			return true;
		}
	}
	return false;
}

bool GraphMode::selectPreset(int index) {
	if (index < 0 || index >= static_cast<int>(std::size(ALL_PRESETS))) {
		return false;
	}
	presetIndex_ = index;
	generate(false);
	return true;
}

std::optional<Scenario> GraphMode::scenario() const {
	return Scenario{std::string(entry().id()), player_.cursor(), GraphInput{graph_}};
}

std::string GraphMode::loadScenario(const Scenario& scenario, std::vector<std::string>& notes) {
	const auto* input = std::get_if<GraphInput>(&scenario.input);
	if (!input) {
		return "Not a graph scenario.";
	}
	auto found = std::ranges::find(entries_, std::string_view{scenario.algorithm}, &Entry::id);
	if (found != entries_.end()) {
		entryIndex_ = static_cast<int>(found - entries_.begin());
	} else if (!scenario.algorithm.empty()) {
		notes.push_back(
		    std::format("Unknown algorithm \"{}\": kept {}.", scenario.algorithm, entry().name()));
	}
	// The edits before it and the loaded graph are separate undo steps
	dragNode_ = edgeFrom_ = -1;
	commitEdits(true);
	graph_ = input->graph;
	nodeCount_ =
	    std::clamp(graph_.nodeCount(), 2, Graph::MAX_NODES); // the Nodes slider shows the loaded size
	if (const GraphAlgorithm* algorithm = entry().graph; algorithm && algorithm->kind != GraphKind::Any) {
		bool directed = algorithm->kind == GraphKind::Directed;
		if (graph_.directed() != directed) {
			graph_.setDirected(directed);
			notes.push_back(std::format("{} needs {} graph: Directed was switched {}.", algorithm->name,
			                            directed ? "a directed" : "an undirected", directed ? "on" : "off"));
		}
	}
	commitEdits(true);
	forgetPointers();
	queryFrom_ = queryTo_ = -1;
	zoom_ = 1.f;
	pan_ = {};
	restartRun();
	seek(scenario.step);
	return {};
}

void GraphMode::layoutGraph() {
	if (dragNode_ != -1 || edgeFrom_ != -1 || graph_.nodeCount() == 0) {
		return;
	}
	layoutFrom_ = graph_.nodes();
	layoutStart_ = clock_;
	moveNodes(graph_, forceLayout(graph_));
	restartRun(); // positions change the A* heuristic
}

void GraphMode::importEdgeList() {
	EdgeList list = parseEdgeList(importText_, importDirected_);
	importErrors_.clear();
	for (const EdgeListError& error : list.errors) {
		importErrors_.push_back(error.line > 0 ? std::format("line {}: {}", error.line, error.message)
		                                       : error.message);
	}
	if (list.graph.nodeCount() == 0) {
		return;
	}
	graph_ = std::move(list.graph);
	layoutFrom_.clear();
	zoom_ = 1.f;
	pan_ = {};
	forgetPointers();
	restartRun();
}

void GraphMode::restartRun() {
	stopRun(); // the old generator reads the old graph, problem and tracer: drop it first
	tourDistances_.clear();
	runGraph_ = std::make_unique<Graph>(graph_);
	problem_ = std::make_unique<SearchProblem>(*runGraph_, nullptr, runGraph_->start(), runGraph_->goal());
	bool matrix = entry().graph && entry().graph->usesMatrix;
	tracer_ = std::make_unique<GraphTracer>(runGraph_->nodeCount(), runGraph_->edgeCount(), matrix);
	GraphState initial = GraphState::initial(runGraph_->nodeCount(), runGraph_->edgeCount(), matrix);
	if (runGraph_->nodeCount() == 0) {
		startRun(std::move(initial), Generator<Event>{});
	} else if (entry().path) {
		startRun(std::move(initial), entry().path->run(*tracer_, *problem_));
	} else {
		startRun(std::move(initial), entry().graph->run(*tracer_, *runGraph_));
	}
}

void GraphMode::generate(bool newSeed) {
	if (newSeed) {
		seed_ = Rng(static_cast<std::uint64_t>(seed_) * 7919 + 3).uniform(1, 999'999);
	}
	graph_ = makeGraph(ALL_PRESETS[presetIndex_], nodeCount_, graph_.directed(),
	                   static_cast<std::uint64_t>(seed_));
	forgetPointers();
	restartRun();
}

bool GraphMode::keyPressed(const sf::Event::KeyPressed& key) {
	using Key = sf::Keyboard::Key;
	if (menu_.keyPressed(key)) {
		return true; // the open menu's own keys
	}
	if (int action = ui::undoRedoKey(key)) {
		undoEdit(action > 0);
		return true;
	}
	bool busy = dragNode_ != -1 || edgeFrom_ != -1;
	if (context_menu::opensMenu(key) && !busy) {
		bool onSomething = hoverNode_ >= 0 || hoverEdge_ >= 0;
		sf::Vector2f at =
		    onSomething || lastArea_.contains(mouse_) ? mouse_ : graphArea(lastArea_).getCenter();
		openMenu(at, hoverNode_, hoverEdge_, true);
		return true;
	}
	if (key.code == Key::R && !busy) {
		generate(true);
		return true;
	}
	if (const toolbar::Item* item = ui::toolbarKey(toolbarItems(), key)) {
		if (item->kind != toolbar::Kind::Tool || !busy) { // a drag ends with the tool it began with
			toolbarAction(item->id);
		}
		return true;
	}
	if (key.code == Key::Escape && !busy) {
		toolbarAction("select");
		return true;
	}
	if ((key.code == Key::Delete || key.code == Key::Backspace) && !busy) {
		return removeAt(hoverNode_, hoverEdge_);
	}
	return playbackKey(key);
}

ToolbarLook GraphMode::toolbarLook(std::string_view id) const {
	ToolbarLook look;
	look.active = id == toolbar::graphToolId(tool_);
	if (id == "undo") {
		look.enabled = history_.canUndo() || !(graph_ == committed_);
	} else if (id == "redo") {
		look.enabled = history_.canRedo();
	} else if (id == "layout" || id == "fit") {
		look.enabled = graph_.nodeCount() > 0;
	} else if (id == "zoom_out") {
		look.enabled = zoom_ > MIN_ZOOM;
	} else if (id == "zoom_in") {
		look.enabled = zoom_ < MAX_ZOOM;
	} else if (id == "zoom") {
		look.text = std::format("{:.0f}%", zoom_ * 100.f);
	}
	return look;
}

void GraphMode::toolbarAction(std::string_view id) {
	// Zooming with the buttons keeps the middle of the drawing where it is
	constexpr float STEP = 1.25f;
	if (toolbar::graphToolFromId(id, tool_)) {
		draft_.cancel();
	} else if (id == "undo" || id == "redo") {
		undoEdit(id == "redo");
	} else if (id == "layout") {
		layoutGraph();
	} else if (id == "fit") {
		fitView();
	} else if (id == "zoom_in" || id == "zoom_out") {
		zoomAt(graphArea(lastArea_).getCenter(), id == "zoom_in" ? STEP : 1.f / STEP, lastArea_);
	} else if (id == "zoom") {
		zoom_ = 1.f;
		pan_ = {};
	}
}

void GraphMode::update(double seconds) {
	clock_ += seconds;
	if (!layoutFrom_.empty() && clock_ - layoutStart_ >= LAYOUT_SECONDS) {
		layoutFrom_.clear();
	}
	commitEdits();
	updatePlayer(seconds);
}
