#include "gui/graph_mode.hpp"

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

namespace {

using scale::px;

// Sizes in pixels at scale 1
float nodeRadius() {
	return px(17.f);
}
float margin() {
	return px(34.f);
}

const sf::Color MUTED{150, 158, 180};
const sf::Color EDGE{105, 113, 135};
const sf::Color REJECTED{120, 62, 66};
const sf::Color NODE{70, 76, 95};

// Component colours (spanning-tree sets, strongly connected components)
const sf::Color GROUP_COLORS[] = {{90, 190, 120}, {230, 150, 70}, {120, 140, 235}, {220, 90, 140},
                                  {70, 185, 195}, {200, 190, 80}, {170, 110, 220}, {150, 200, 90},
                                  {235, 110, 90}, {110, 170, 170}};

sf::Color groupColor(int group) {
	return GROUP_COLORS[static_cast<size_t>(group) % std::size(GROUP_COLORS)];
}

ImU32 toU32(sf::Color color, std::uint8_t alpha = 255) {
	return IM_COL32(color.r, color.g, color.b, alpha);
}

void legend(sf::Color color, const char* label) {
	ui::legend(color, label);
}

std::string number(long long value) {
	return value >= INF_DISTANCE ? std::string("∞") : std::to_string(value);
}

// A thick line as two triangles
void addLine(sf::VertexArray& vertices, sf::Vector2f a, sf::Vector2f b, float thickness, sf::Color color) {
	sf::Vector2f d = b - a;
	float length = std::hypot(d.x, d.y);
	if (length <= 0.f) {
		return;
	}
	sf::Vector2f n{-d.y / length * thickness / 2.f, d.x / length * thickness / 2.f};
	for (sf::Vector2f corner : {a + n, b + n, b - n, a + n, b - n, a - n}) {
		vertices.append(sf::Vertex{corner, color});
	}
}

void addArrowHead(sf::VertexArray& vertices, sf::Vector2f tip, sf::Vector2f direction, float size,
                  sf::Color color) {
	sf::Vector2f n{-direction.y, direction.x};
	sf::Vector2f back = tip - direction * size;
	for (sf::Vector2f corner : {tip, back + n * (size * 0.5f), back - n * (size * 0.5f)}) {
		vertices.append(sf::Vertex{corner, color});
	}
}

float distanceToSegment(sf::Vector2f p, sf::Vector2f a, sf::Vector2f b) {
	sf::Vector2f ab = b - a;
	float lengthSquared = ab.x * ab.x + ab.y * ab.y;
	float t = lengthSquared > 0.f
	              ? std::clamp(((p - a).x * ab.x + (p - a).y * ab.y) / lengthSquared, 0.f, 1.f)
	              : 0.f;
	sf::Vector2f closest = a + ab * t;
	return std::hypot(p.x - closest.x, p.y - closest.y);
}

} // namespace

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
	dragged_ = false;
	popupNode_ = popupEdge_ = -1; // an open popup closes instead of editing another node or edge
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

void GraphMode::restartRun() {
	stopRun(); // the old generator reads the old graph, problem and tracer: drop it first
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

sf::FloatRect GraphMode::graphArea(sf::FloatRect area) {
	float m = margin();
	return {{area.position.x + m, area.position.y + caption::height() + m / 2.f},
	        {area.size.x - 2 * m, area.size.y - caption::height() - 1.5f * m}};
}

sf::Vector2f GraphMode::positionOf(int node, sf::FloatRect area) const {
	sf::FloatRect box = graphArea(area);
	const GraphNode& n = graph_.nodes()[static_cast<size_t>(node)];
	return {box.position.x + n.x * box.size.x, box.position.y + n.y * box.size.y};
}

std::optional<int> GraphMode::nodeAt(sf::Vector2f point, sf::FloatRect area) const {
	for (int node = graph_.nodeCount() - 1; node >= 0; node--) {
		sf::Vector2f p = positionOf(node, area);
		if (std::hypot(point.x - p.x, point.y - p.y) <= nodeRadius() + px(3.f)) {
			return node;
		}
	}
	return std::nullopt;
}

std::optional<int> GraphMode::edgeAt(sf::Vector2f point, sf::FloatRect area) const {
	int best = -1;
	float bestDistance = px(7.f);
	for (int e = 0; e < graph_.edgeCount(); e++) {
		const GraphEdge& edge = graph_.edges()[static_cast<size_t>(e)];
		float d = distanceToSegment(point, positionOf(edge.from, area), positionOf(edge.to, area));
		if (d < bestDistance) {
			bestDistance = d;
			best = e;
		}
	}
	return best == -1 ? std::nullopt : std::optional<int>{best};
}

int GraphMode::edgeBetween(int u, int v) const {
	int e = runGraph_->findEdge(u, v);
	return e != -1 ? e : runGraph_->findEdge(v, u);
}

std::string GraphMode::edgeName(int edge) const {
	const GraphEdge& e = runGraph_->edges()[static_cast<size_t>(edge)];
	return std::format("{}{}{} ({})", Graph::nodeName(e.from), runGraph_->directed() ? "→" : "–",
	                   Graph::nodeName(e.to), e.weight);
}

void GraphMode::mouseEvent(const sf::Event& event, sf::Vector2f mouse, sf::FloatRect area) {
	mouse_ = mouse;
	lastArea_ = area;
	if (const auto* pressed = event.getIf<sf::Event::MouseButtonPressed>()) {
		if (dragNode_ != -1 || edgeFrom_ != -1) {
			return; // one thing at a time
		}
		auto node = nodeAt(mouse, area);
		if (pressed->button == sf::Mouse::Button::Left) {
			if (node) {
				dragNode_ = *node;
				dragged_ = false;
			} else if (auto edge = edgeAt(mouse, area)) {
				popupEdge_ = *edge;
				openEdgePopup_ = true;
			} else if (graphArea(area).contains(mouse)) {
				sf::FloatRect box = graphArea(area);
				graph_.addNode((mouse.x - box.position.x) / box.size.x,
				               (mouse.y - box.position.y) / box.size.y);
				restartRun();
			}
		} else if (pressed->button == sf::Mouse::Button::Right) {
			if (node) {
				edgeFrom_ = *node;
			} else if (auto edge = edgeAt(mouse, area)) {
				popupEdge_ = *edge;
				openEdgePopup_ = true;
			}
		}
	} else if (event.is<sf::Event::MouseMoved>()) {
		auto node = nodeAt(mouse, area);
		hoverNode_ = node.value_or(-1);
		hoverEdge_ = node ? -1 : edgeAt(mouse, area).value_or(-1);
		if (dragNode_ != -1) {
			sf::FloatRect box = graphArea(area);
			graph_.moveNode(dragNode_, (mouse.x - box.position.x) / box.size.x,
			                (mouse.y - box.position.y) / box.size.y);
			dragged_ = true;
		}
	} else if (const auto* released = event.getIf<sf::Event::MouseButtonReleased>()) {
		if (released->button == sf::Mouse::Button::Left && dragNode_ != -1) {
			if (dragged_) {
				restartRun(); // positions change the A* heuristic
			}
			dragNode_ = -1;
		} else if (released->button == sf::Mouse::Button::Right && edgeFrom_ != -1) {
			auto node = nodeAt(mouse, area);
			if (node && *node != edgeFrom_) {
				long long weight =
				    std::max<long long>(1, std::llround(graph_.length(edgeFrom_, *node) / 4.0));
				graph_.addEdge(edgeFrom_, *node, weight);
				restartRun();
			} else if (node) {
				popupNode_ = *node;
				openNodePopup_ = true;
			}
			edgeFrom_ = -1;
		}
	} else if (event.is<sf::Event::FocusLost>()) {
		// The release may never come: end what the mouse was doing
		if (dragNode_ != -1 && dragged_) {
			restartRun();
		}
		dragNode_ = edgeFrom_ = -1;
	}
}

bool GraphMode::keyPressed(const sf::Event::KeyPressed& key) {
	using Key = sf::Keyboard::Key;
	if (int action = ui::undoRedoKey(key)) {
		undoEdit(action > 0);
		return true;
	}
	bool busy = dragNode_ != -1 || edgeFrom_ != -1;
	if (key.code == Key::R && !busy) {
		generate(true);
		return true;
	}
	if ((key.code == Key::Delete || key.code == Key::Backspace) && !busy) {
		if (hoverNode_ >= 0 && hoverNode_ < graph_.nodeCount()) {
			graph_.removeNode(hoverNode_);
		} else if (hoverEdge_ >= 0 && hoverEdge_ < graph_.edgeCount()) {
			graph_.removeEdge(hoverEdge_);
		} else {
			return false;
		}
		forgetPointers();
		restartRun();
		return true;
	}
	return playbackKey(key);
}

void GraphMode::popups() {
	if (openNodePopup_) {
		ImGui::OpenPopup("node");
		openNodePopup_ = false;
	}
	if (openEdgePopup_) {
		ImGui::OpenPopup("edge");
		openEdgePopup_ = false;
	}
	if (ImGui::BeginPopup("node")) {
		if (popupNode_ >= 0 && popupNode_ < graph_.nodeCount()) {
			ImGui::TextDisabled("Node %s", Graph::nodeName(popupNode_).c_str());
			if (ImGui::MenuItem("Start here")) {
				graph_.setStart(popupNode_);
				restartRun();
			}
			if (ImGui::MenuItem("Goal here")) {
				graph_.setGoal(popupNode_);
				restartRun();
			}
			if (ImGui::MenuItem("Delete node")) {
				graph_.removeNode(popupNode_);
				popupNode_ = -1;
				forgetPointers();
				restartRun();
			}
		} else {
			ImGui::CloseCurrentPopup(); // the node is gone (undo, generate)
		}
		ImGui::EndPopup();
	}
	if (ImGui::BeginPopup("edge")) {
		if (popupEdge_ >= 0 && popupEdge_ < graph_.edgeCount()) {
			const GraphEdge& e = graph_.edges()[static_cast<size_t>(popupEdge_)];
			ImGui::TextDisabled("Edge %s%s%s", Graph::nodeName(e.from).c_str(),
			                    graph_.directed() ? " -> " : " - ", Graph::nodeName(e.to).c_str());
			int weight = static_cast<int>(e.weight);
			ImGui::SetNextItemWidth(px(120.f));
			if (ImGui::InputInt("Weight", &weight)) {
				graph_.setWeight(popupEdge_, std::clamp(weight, -99, 999));
				restartRun();
			}
			if (graph_.directed() && ImGui::MenuItem("Reverse direction")) {
				GraphEdge reversed{e.to, e.from, e.weight};
				graph_.removeEdge(popupEdge_);
				forgetPointers(); // the edges after the removed one moved down
				popupEdge_ = graph_.addEdge(reversed.from, reversed.to, reversed.weight);
				restartRun();
			}
			if (ImGui::MenuItem("Delete edge")) {
				graph_.removeEdge(popupEdge_);
				popupEdge_ = -1;
				forgetPointers();
				ImGui::CloseCurrentPopup();
				restartRun();
			}
		} else {
			ImGui::CloseCurrentPopup(); // the edge is gone (undo, generate)
		}
		ImGui::EndPopup();
	}
}

void GraphMode::controls() {
	ui::section("Algorithm");
	ImGui::SetNextItemWidth(-1.f);
	if (ImGui::BeginCombo("##algorithm", std::string(entry().name()).c_str(), ImGuiComboFlags_HeightLarge)) {
		for (int i = 0; i < static_cast<int>(entries_.size()); i++) {
			const Entry& e = entries_[static_cast<size_t>(i)];
			if (i == 0 || e.family() != entries_[static_cast<size_t>(i) - 1].family()) {
				ImGui::SeparatorText(std::string(e.family()).c_str());
			}
			if (ImGui::Selectable(std::string(e.name()).c_str(), i == entryIndex_)) {
				entryIndex_ = i;
				restartRun();
			}
		}
		ImGui::EndCombo();
	}

	ui::section("Graph");
	ImGui::SetNextItemWidth(-1.f);
	if (ImGui::BeginCombo("##preset", std::string(presetName(ALL_PRESETS[presetIndex_])).c_str())) {
		for (int i = 0; i < static_cast<int>(std::size(ALL_PRESETS)); i++) {
			if (ImGui::Selectable(std::string(presetName(ALL_PRESETS[i])).c_str(), i == presetIndex_)) {
				presetIndex_ = i;
				generate(true);
			}
		}
		ImGui::EndCombo();
	}
	ImGui::SetNextItemWidth(-px(90.f));
	if (ImGui::SliderInt("Nodes", &nodeCount_, 2, Graph::MAX_NODES, "%d", ImGuiSliderFlags_AlwaysClamp)) {
		generate(false);
	}
	if (ImGui::Button("Generate (R)", ImVec2{px(140.f), 0.f})) {
		generate(true);
	}
	ImGui::SameLine();
	if (ImGui::Button("Clear", ImVec2{-1.f, 0.f})) {
		graph_ = Graph{};
		graph_.setDirected(false);
		forgetPointers();
		restartRun();
	}
	bool directed = graph_.directed();
	if (ImGui::Checkbox("Directed", &directed)) {
		graph_.setDirected(directed);
		restartRun();
	}
	ImGui::SetItemTooltip("Edges go one way (arrows). The negative presets and the DAG are always directed.");

	ui::section("Edit with the mouse");
	ui::keys("Click", "add a node");
	ui::keys("Drag", "move a node");
	ui::keys("Right-drag", "edge to another node");
	ui::keys("Right-click", "node: start, goal, delete");
	ui::keys("Click edge", "weight, direction, delete");
	ui::keys("Delete", "remove what is under the mouse");
	ui::keys("Ctrl+Z  Ctrl+Y", "undo / redo an edit");
	ui::keys("Shift+\u2190 \u2192", "a whole step (edge, round, ...)");
	if (int action = ui::undoRedoButtons(history_.canUndo() || !(graph_ == committed_), history_.canRedo())) {
		undoEdit(action > 0);
	}

	ui::section("View");
	ImGui::Checkbox("Weights", &showWeights_);
	ImGui::SameLine();
	ImGui::Checkbox("Values", &showValues_);
	ImGui::SetItemTooltip("Distances, keys, indexes and labels next to the nodes");

	ui::section("Colours");
	if (entry().path) {
		legend(theme::FRONTIER, "frontier (in the queue)");
		legend(theme::VISITED, "visited");
		legend(theme::PATH, "path");
	} else if (entry().graph->family == "Minimum spanning tree") {
		legend(theme::FRONTIER, "candidate edge");
		legend(theme::SORTED, "tree edge");
		legend(REJECTED, "dropped edge (closes a cycle)");
		ImGui::TextDisabled("Node colours: components");
	} else if (entry().graph->id == "tarjan") {
		legend(theme::FRONTIER, "on the stack");
		ImGui::TextDisabled("Node colours: components");
	} else if (entry().graph->id == "topological") {
		legend(theme::FRONTIER, "in-degree 0, waiting");
		legend(theme::VISITED, "placed in the order");
		legend(theme::SORTED, "edge removed");
	} else {
		legend(theme::FRONTIER, "current k (paths may go through it)");
		legend(theme::VISITED, "done as k");
	}
	if (entry().path || entry().graph->id == "prim") {
		legend(theme::START, "start");
	}
	if (entry().path) {
		legend(theme::GOAL, "goal");
	}
}

Caption GraphMode::captionFor(const Event* event) const {
	auto node = [](int n) { return Graph::nodeName(n); };
	if (runGraph_->nodeCount() == 0) {
		return {{"Empty graph: click to add nodes, or choose a preset and Generate", MUTED}};
	}
	if (!event) {
		return {{"Press "},
		        {"Play", theme::PATH},
		        {" (Space) or step with "},
		        {"→", theme::PATH},
		        {"   ·   click: add node, right-drag: add edge", MUTED}};
	}
	const GraphState& state = player_.state();
	if (player_.atEnd()) {
		if (entry().path && !tracer_->path().empty()) {
			std::string route;
			for (int n : tracer_->path()) {
				route += (route.empty() ? "" : " → ") + node(n);
			}
			return {
			    {"Path: ", theme::PATH},
			    {route},
			    {std::format("   cost {}", number(state.distance[static_cast<size_t>(runGraph_->goal())])),
			     MUTED}};
		}
		if (entry().graph && entry().graph->family == "Minimum spanning tree") {
			long long weight = 0;
			for (int e = 0; e < runGraph_->edgeCount(); e++) {
				weight += state.edgeMarks[static_cast<size_t>(e)] == EdgeMark::Tree
				              ? runGraph_->edges()[static_cast<size_t>(e)].weight
				              : 0;
			}
			return {{"Spanning tree: ", theme::SORTED},
			        {std::format("{} edges, total weight {}", state.accepted, weight)}};
		}
		if (!tracer_->messages().empty()) {
			return {{tracer_->messages().back(), tracer_->negativeCycle() ? theme::GOAL : theme::PATH}};
		}
	}
	std::string_view distanceName = entry().graph ? entry().graph->distanceName : std::string_view{"d"};
	std::string_view labelName = entry().graph ? entry().graph->labelName : std::string_view{};
	switch (event->type) {
	case EventType::Reach: {
		Caption c{{node(event->a), theme::FRONTIER}};
		if (event->b >= 0) {
			c.push_back({" reached from "});
			c.push_back({node(event->b)});
		} else {
			c.push_back({" starts"});
		}
		if (!distanceName.empty()) {
			c.push_back({std::format("     {} = {}", distanceName, number(event->value)), MUTED});
			if (event->old < INF_DISTANCE && entry().path) {
				c.push_back({std::format(" (was {})", number(event->old)), MUTED});
			}
		}
		return c;
	}
	case EventType::Mark:
		switch (static_cast<NodeMark>(event->value)) {
		case NodeMark::Visited:
			return {{"Done with "}, {node(event->a), theme::VISITED}};
		case NodeMark::Frontier:
			return {{node(event->a), theme::FRONTIER},
			        {entry().graph && entry().graph->usesMatrix ? " is now k: allow paths through it"
			                                                    : " is waiting"}};
		case NodeMark::Path:
			return {{"Path goes through "}, {node(event->a), theme::PATH}};
		default:
			return {{"Mark "}, {node(event->a)}};
		}
	case EventType::EdgeMark:
		switch (static_cast<EdgeMark>(event->value)) {
		case EdgeMark::Candidate:
			return {{"Consider edge "}, {edgeName(event->a), theme::FRONTIER}};
		case EdgeMark::Tree:
			if (entry().graph && entry().graph->id == "topological") {
				return {{"Remove edge "}, {edgeName(event->a), theme::SORTED}};
			}
			return {{"Edge "}, {edgeName(event->a), theme::SORTED}, {" joins the tree"}};
		case EdgeMark::Rejected:
			return {{"Drop edge "}, {edgeName(event->a), REJECTED}, {": its ends are already connected"}};
		default:
			return {{"Edge "}, {edgeName(event->a)}};
		}
	case EventType::MatrixSet:
		return {{std::format("dist[{}][{}] = ", node(event->a), node(event->b))},
		        {number(event->value), theme::WRITE},
		        {std::format("  (was {})", number(event->old)), MUTED}};
	case EventType::NodeLabel:
		return {{std::format("{}[{}] = ", labelName.empty() ? "label" : labelName, node(event->a))},
		        {number(event->value), theme::WRITE},
		        {std::format("  (was {})", number(event->old)), MUTED}};
	case EventType::NodeGroup:
		return {{node(event->a), groupColor(static_cast<int>(event->value))},
		        {entry().graph && entry().graph->id == "tarjan"
		             ? std::format(" belongs to component {}", event->value + 1)
		             : std::format(" joins the component of {}", node(static_cast<int>(event->value)))}};
	case EventType::Message:
		return {{tracer_->messages()[static_cast<size_t>(event->a)]}};
	default:
		return {};
	}
}

std::string GraphMode::nodeValues(int node) const {
	const GraphState& state = player_.state();
	std::string distanceName(entry().graph ? entry().graph->distanceName : std::string_view{"d"});
	std::string labelName(entry().graph ? entry().graph->labelName : std::string_view{});
	std::string text;
	long long distance = state.distance[static_cast<size_t>(node)];
	if (!distanceName.empty() && (distance < INF_DISTANCE || entry().path)) {
		if (state.marks[static_cast<size_t>(node)] != NodeMark::Unseen || distance < INF_DISTANCE) {
			text = std::format("{} {}", distanceName, number(distance));
		}
	}
	long long label = state.label[static_cast<size_t>(node)];
	if (!labelName.empty() && label != NO_LABEL) {
		text += (text.empty() ? "" : "  ") + std::format("{} {}", labelName, label);
	}
	return text;
}

bool GraphMode::setOption(std::string_view name, std::string_view value) {
	// query=B,D: the distance matrix entry from B to D (node names A..Z)
	if (name != "query" || value.size() != 3 || value[1] != ',') {
		return false;
	}
	queryFrom_ = value[0] - 'A';
	queryTo_ = value[2] - 'A';
	return true;
}

std::vector<int> GraphMode::queryPath() const {
	const GraphState& state = player_.state();
	if (queryFrom_ < 0 || queryFrom_ >= state.matrixSize || queryTo_ < 0 || queryTo_ >= state.matrixSize) {
		return {};
	}
	return matrixPath(state, queryFrom_, queryTo_);
}

void GraphMode::queryText() {
	const GraphState& state = player_.state();
	if (queryFrom_ < 0 || queryFrom_ >= state.matrixSize || queryTo_ < 0 || queryTo_ >= state.matrixSize) {
		ImGui::TextDisabled("Click an entry to see its path on the graph.");
		return;
	}
	std::string pair = std::format("{} \u2192 {}", Graph::nodeName(queryFrom_), Graph::nodeName(queryTo_));
	long long distance = state.matrixAt(queryFrom_, queryTo_);
	std::vector<int> path = queryPath();
	ImGui::PushTextWrapPos(0.f);
	if (distance >= INF_DISTANCE) {
		ImGui::TextColored(ui::MUTED, "%s: no path known (yet)", pair.c_str());
	} else if (path.empty()) {
		ImGui::TextColored(ui::MUTED, "%s: distance %lld; the route is not complete yet", pair.c_str(),
		                   distance);
		ImGui::TextDisabled("Its next hops are in rows that are not filled in yet.");
	} else {
		std::string route;
		for (int node : path) {
			route += (route.empty() ? "" : " \u2192 ") + Graph::nodeName(node);
		}
		long long cost = 0;
		for (std::size_t i = 1; i < path.size(); i++) {
			int e = runGraph_->findEdge(path[i - 1], path[i]);
			cost += e >= 0 ? runGraph_->edges()[static_cast<size_t>(e)].weight : 0;
		}
		ImGui::TextColored(ImVec4{0.98f, 0.84f, 0.31f, 1.f}, "%s", route.c_str());
		ImGui::SameLine();
		ImGui::TextColored(ui::MUTED, "cost %lld", cost);
		if (cost != distance) {
			ImGui::TextDisabled("The next hops of this round are still being updated: the route settles "
			                    "(cost %lld) when the round ends.",
			                    distance);
		}
	}
	ImGui::PopTextWrapPos();
}

void GraphMode::matrixTable() {
	const GraphState& state = player_.state();
	int n = state.matrixSize;
	if (n == 0) {
		return;
	}
	ui::section("Distance matrix (row = from)");
	queryText();
	const Event* current = player_.current();
	int k = -1;
	for (int v = 0; v < n; v++) {
		if (state.marks[static_cast<size_t>(v)] == NodeMark::Frontier) {
			k = v;
		}
	}
	ImGuiTableFlags flags = ImGuiTableFlags_Borders | ImGuiTableFlags_ScrollX | ImGuiTableFlags_ScrollY |
	                        ImGuiTableFlags_SizingFixedFit;
	float height =
	    std::min(ImGui::GetContentRegionAvail().y, ImGui::GetFrameHeight() * static_cast<float>(n + 2));
	if (ImGui::BeginTable("matrix", n + 1, flags, ImVec2{0.f, std::max(px(80.f), height)})) {
		ImGui::TableSetupScrollFreeze(1, 1);
		ImGui::TableSetupColumn("");
		for (int c = 0; c < n; c++) {
			ImGui::TableSetupColumn(Graph::nodeName(c).c_str());
		}
		ImGui::TableHeadersRow();
		for (int r = 0; r < n; r++) {
			ImGui::TableNextRow();
			ImGui::TableNextColumn();
			ImGui::TextUnformatted(Graph::nodeName(r).c_str());
			for (int c = 0; c < n; c++) {
				ImGui::TableNextColumn();
				bool changed =
				    current && current->type == EventType::MatrixSet && current->a == r && current->b == c;
				if (changed) {
					ImGui::TableSetBgColor(ImGuiTableBgTarget_CellBg, toU32(theme::WRITE, 150));
				} else if (r == k || c == k) {
					ImGui::TableSetBgColor(ImGuiTableBgTarget_CellBg, toU32(theme::FRONTIER, 45));
				}
				long long value = state.matrixAt(r, c);
				// A click shows (or hides) this entry's path on the graph
				std::string text = value >= INF_DISTANCE ? std::string("∞") : std::to_string(value);
				bool queried = r == queryFrom_ && c == queryTo_;
				ImGui::PushID(r * n + c);
				ImGui::PushStyleColor(ImGuiCol_Text,
				                      value >= INF_DISTANCE ? ui::MUTED : ImVec4{0.9f, 0.91f, 0.95f, 1.f});
				if (ImGui::Selectable(text.c_str(), queried)) {
					queryFrom_ = queried ? -1 : r;
					queryTo_ = queried ? -1 : c;
				}
				ImGui::PopStyleColor();
				ImGui::PopID();
			}
		}
		ImGui::EndTable();
	}
}

void GraphMode::info() {
	const Entry& e = entry();
	ui::title(e.name(), e.family());
	ui::paragraph(e.path ? e.path->description : e.graph->description);
	ui::section("Complexity");
	ui::chips({{"Time", std::string(e.path ? e.path->time : e.graph->time)},
	           {"Memory", std::string(e.path ? e.path->space : e.graph->space)}});
	if (e.path && runGraph_->hasNegativeWeight() && !e.path->negativeWeights) {
		ui::note(std::format(
		    "This graph has negative weights: {} may give a wrong answer. Bellman-Ford handles them.",
		    e.path->name));
	}
	if (e.graph && e.graph->kind == GraphKind::Directed && !runGraph_->directed()) {
		ui::note("Needs a directed graph: tick Directed or pick the DAG preset.");
	}
	if (e.graph && e.graph->kind == GraphKind::Undirected && runGraph_->directed()) {
		ui::note("Spanning trees ignore directions: the edges count as undirected.", ui::ACCENT);
	}
	if (e.path && e.path->usesHeuristic) {
		ui::paragraph(
		    "h = straight-line distance \u00D7 the smallest weight per length of any edge, so it never "
		    "overestimates (0 with negative weights).");
	}

	const GraphState& state = player_.state();
	std::vector<std::pair<std::string, std::string>> counters;
	if (e.path) {
		counters = {{"nodes visited", std::to_string(state.visited)},
		            {"nodes reached", std::to_string(state.reached)}};
	} else if (e.graph->usesMatrix) {
		counters = {{"matrix updates", std::to_string(state.matrixWrites)}};
	} else if (e.graph->family == "Minimum spanning tree") {
		counters = {{"edges kept", std::to_string(state.accepted)}};
	} else {
		counters = {{"nodes done", std::to_string(state.visited)}};
	}
	progressSections(std::move(counters));
	matrixTable();
}

void GraphMode::update(double seconds) {
	commitEdits();
	updatePlayer(seconds);
}

void GraphMode::draw(sf::RenderTarget& target, sf::FloatRect area) {
	lastArea_ = area;
	popups();
	caption::draw(area, captionFor(player_.current()));
	const GraphState& state = player_.state();
	const Event* current = player_.current();
	bool sameShape =
	    runGraph_->nodeCount() == graph_.nodeCount() && runGraph_->edgeCount() == graph_.edgeCount();
	if (!sameShape) {
		return; // a restart is pending
	}

	// Edge colours: the algorithm's edge marks, or for path searches the parent links and the path
	int n = graph_.nodeCount();
	std::vector<sf::Color> edgeColor(static_cast<size_t>(graph_.edgeCount()), EDGE);
	std::vector<float> edgeWidth(static_cast<size_t>(graph_.edgeCount()), 2.f);
	for (int e = 0; e < graph_.edgeCount(); e++) {
		switch (state.edgeMarks[static_cast<size_t>(e)]) {
		case EdgeMark::Candidate:
			edgeColor[static_cast<size_t>(e)] = theme::FRONTIER;
			edgeWidth[static_cast<size_t>(e)] = 3.f;
			break;
		case EdgeMark::Tree:
			edgeColor[static_cast<size_t>(e)] = theme::SORTED;
			edgeWidth[static_cast<size_t>(e)] = 5.f;
			break;
		case EdgeMark::Rejected:
			edgeColor[static_cast<size_t>(e)] = REJECTED;
			break;
		case EdgeMark::None:
			break;
		}
	}
	if (entry().path) {
		for (int v = 0; v < n; v++) {
			int p = state.parent[static_cast<size_t>(v)];
			NodeMark mark = state.marks[static_cast<size_t>(v)];
			if (p < 0 || mark == NodeMark::Unseen) {
				continue;
			}
			int e = edgeBetween(p, v);
			if (e == -1) {
				continue;
			}
			bool onPath = mark == NodeMark::Path && state.marks[static_cast<size_t>(p)] == NodeMark::Path;
			edgeColor[static_cast<size_t>(e)] =
			    onPath ? theme::PATH
			           : (mark == NodeMark::FrontierB || mark == NodeMark::VisitedB ? theme::FRONTIER_B
			                                                                        : theme::VISITED);
			edgeWidth[static_cast<size_t>(e)] = onPath ? 6.f : 3.5f;
		}
	}
	// The clicked matrix entry's path, in the path colour
	std::vector<int> query = queryPath();
	for (std::size_t i = 1; i < query.size(); i++) {
		int e = runGraph_->findEdge(query[i - 1], query[i]);
		if (e >= 0) {
			edgeColor[static_cast<size_t>(e)] = theme::PATH;
			edgeWidth[static_cast<size_t>(e)] = 7.f;
		}
	}
	int currentEdge = -1;
	if (current && current->type == EventType::EdgeMark) {
		currentEdge = current->a;
	} else if (current && current->type == EventType::Reach && current->b >= 0) {
		currentEdge = edgeBetween(current->b, current->a);
	}

	sf::VertexArray shapes(sf::PrimitiveType::Triangles);
	float fontSize = ImGui::GetFontSize();
	struct WeightLabel {
		ImVec2 at;
		std::string text;
		ImU32 color;
	};
	std::vector<WeightLabel> weightLabels;
	for (int e = 0; e < graph_.edgeCount(); e++) {
		const GraphEdge& edge = graph_.edges()[static_cast<size_t>(e)];
		sf::Vector2f a = positionOf(edge.from, area);
		sf::Vector2f b = positionOf(edge.to, area);
		sf::Vector2f d = b - a;
		float length = std::hypot(d.x, d.y);
		if (length < 1.f) {
			continue;
		}
		sf::Vector2f dir = d / length;
		sf::Vector2f normal{-dir.y, dir.x};
		// Two directed edges between the same nodes are drawn side by side
		bool twin = graph_.directed() && graph_.findEdge(edge.to, edge.from) != -1 &&
		            graph_.edges()[static_cast<size_t>(graph_.findEdge(edge.to, edge.from))].from == edge.to;
		sf::Vector2f offset = twin ? normal * px(5.f) : sf::Vector2f{};
		sf::Vector2f from = a + dir * nodeRadius() + offset;
		sf::Vector2f to = b - dir * (nodeRadius() + (graph_.directed() ? px(2.f) : 0.f)) + offset;
		float width = px(edgeWidth[static_cast<size_t>(e)]);
		if (e == currentEdge) {
			addLine(shapes, from, to, width + px(5.f), theme::CURRENT);
		} else if (e == hoverEdge_) {
			addLine(shapes, from, to, width + px(3.f), sf::Color{255, 255, 255, 90});
		}
		addLine(shapes, from, to, width, edgeColor[static_cast<size_t>(e)]);
		if (graph_.directed()) {
			addArrowHead(shapes, to, dir, px(13.f) + width,
			             e == currentEdge ? theme::CURRENT : edgeColor[static_cast<size_t>(e)]);
		}
		if (showWeights_) {
			sf::Vector2f mid = (from + to) / 2.f + normal * px(twin ? 13.f : 11.f);
			ImU32 color = edge.weight < 0 ? toU32(theme::GOAL) : toU32(sf::Color{215, 220, 232});
			weightLabels.push_back({{mid.x, mid.y}, std::to_string(edge.weight), color});
		}
	}
	// The edge being drawn with the right mouse button
	if (edgeFrom_ != -1) {
		addLine(shapes, positionOf(edgeFrom_, area), mouse_, px(2.f), sf::Color{255, 255, 255, 140});
	}
	target.draw(shapes);

	// Nodes
	for (int v = 0; v < n; v++) {
		sf::Vector2f p = positionOf(v, area);
		sf::Color fill = NODE;
		switch (state.marks[static_cast<size_t>(v)]) {
		case NodeMark::Frontier:
			fill = theme::FRONTIER;
			break;
		case NodeMark::Visited:
			fill = theme::VISITED;
			break;
		case NodeMark::Path:
			fill = theme::PATH;
			break;
		case NodeMark::FrontierB:
			fill = theme::FRONTIER_B;
			break;
		case NodeMark::VisitedB:
			fill = theme::VISITED_B;
			break;
		default:
			break;
		}
		int group = state.group[static_cast<size_t>(v)];
		if (group >= 0 && state.marks[static_cast<size_t>(v)] != NodeMark::Frontier) {
			fill = groupColor(group);
		}
		float radius = nodeRadius();
		sf::CircleShape circle(radius);
		circle.setOrigin({radius, radius});
		circle.setPosition(p);
		circle.setFillColor(fill);
		bool isCurrent = current &&
		                 (current->type == EventType::Reach || current->type == EventType::Mark ||
		                  current->type == EventType::NodeLabel || current->type == EventType::NodeGroup) &&
		                 current->a == v;
		// A matrix update: the row (from) and column (to) nodes
		isCurrent |= current && current->type == EventType::MatrixSet && (current->a == v || current->b == v);
		bool endpoint = entry().path || (entry().graph && entry().graph->id == "prim");
		if (isCurrent) {
			circle.setOutlineColor(theme::CURRENT);
			circle.setOutlineThickness(px(4.f));
		} else if (std::ranges::find(query, v) != query.end()) {
			circle.setOutlineColor(theme::PATH);
			circle.setOutlineThickness(px(3.5f));
		} else if (endpoint && v == graph_.start()) {
			circle.setOutlineColor(theme::START);
			circle.setOutlineThickness(px(3.5f));
		} else if (entry().path && v == graph_.goal()) {
			circle.setOutlineColor(theme::GOAL);
			circle.setOutlineThickness(px(3.5f));
		} else if (v == hoverNode_) {
			circle.setOutlineColor(sf::Color{255, 255, 255, 150});
			circle.setOutlineThickness(px(2.f));
		}
		target.draw(circle);
		bool dark = fill == theme::PATH || fill == theme::FRONTIER || group >= 0;
		caption::label({p.x, p.y}, Graph::nodeName(v),
		               dark ? IM_COL32(20, 22, 28, 255) : IM_COL32(235, 238, 245, 255), fontSize * 1.05f,
		               false);
		if (showValues_) {
			std::string values = nodeValues(v);
			if (!values.empty()) {
				caption::label({p.x, p.y + radius + px(11.f)}, values, toU32(sf::Color{225, 228, 238}),
				               fontSize * 0.85f);
			}
		}
	}
	for (const WeightLabel& label : weightLabels) {
		caption::label(label.at, label.text, label.color, fontSize * 0.85f);
	}
}
