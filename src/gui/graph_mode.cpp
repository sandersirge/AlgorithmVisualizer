#include "gui/graph_mode.hpp"

#include "core/random.hpp"
#include "gui/playback.hpp"
#include "gui/theme.hpp"

#include <SFML/Graphics/CircleShape.hpp>
#include <SFML/Graphics/VertexArray.hpp>
#include <imgui.h>

#include <algorithm>
#include <cmath>
#include <format>

namespace {

constexpr float NODE_RADIUS = 17.f;
constexpr float MARGIN = 34.f;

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
	ImGui::ColorButton(label, ImVec4{color.r / 255.f, color.g / 255.f, color.b / 255.f, 1.f},
	                   ImGuiColorEditFlags_NoTooltip, ImVec2{14.f, 14.f});
	ImGui::SameLine();
	ImGui::TextUnformatted(label);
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

GraphMode::GraphMode() {
	for (const PathAlgorithm& algorithm : pathAlgorithms()) {
		if (!algorithm.gridOnly) {
			entries_.push_back({&algorithm, nullptr});
		}
	}
	for (const GraphAlgorithm& algorithm : graphAlgorithms()) {
		entries_.push_back({nullptr, &algorithm});
	}
	selectAlgorithm("dijkstra");
	player_.setSpeed(3);
	generate(false);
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
	double speed = player_.speed();
	player_.clear(); // the old generator reads the old graph, problem and tracer: drop it first
	runGraph_ = std::make_unique<Graph>(graph_);
	problem_ = std::make_unique<SearchProblem>(*runGraph_, nullptr, runGraph_->start(), runGraph_->goal());
	bool matrix = entry().graph && entry().graph->usesMatrix;
	tracer_ = std::make_unique<GraphTracer>(runGraph_->nodeCount(), runGraph_->edgeCount(), matrix);
	GraphState initial = GraphState::initial(runGraph_->nodeCount(), runGraph_->edgeCount(), matrix);
	if (runGraph_->nodeCount() == 0) {
		player_.load(std::move(initial), Generator<Event>{});
	} else if (entry().path) {
		player_.load(std::move(initial), entry().path->run(*tracer_, *problem_));
	} else {
		player_.load(std::move(initial), entry().graph->run(*tracer_, *runGraph_));
	}
	player_.setSpeed(speed);
}

void GraphMode::generate(bool newSeed) {
	if (newSeed) {
		seed_ = Rng(static_cast<std::uint64_t>(seed_) * 7919 + 3).uniform(1, 999'999);
	}
	graph_ = makeGraph(ALL_PRESETS[presetIndex_], nodeCount_, graph_.directed(),
	                   static_cast<std::uint64_t>(seed_));
	hoverNode_ = hoverEdge_ = -1;
	restartRun();
}

sf::FloatRect GraphMode::graphArea(sf::FloatRect area) {
	return {{area.position.x + MARGIN, area.position.y + caption::HEIGHT + MARGIN / 2.f},
	        {area.size.x - 2 * MARGIN, area.size.y - caption::HEIGHT - 1.5f * MARGIN}};
}

sf::Vector2f GraphMode::positionOf(int node, sf::FloatRect area) const {
	sf::FloatRect box = graphArea(area);
	const GraphNode& n = graph_.nodes()[static_cast<size_t>(node)];
	return {box.position.x + n.x * box.size.x, box.position.y + n.y * box.size.y};
}

std::optional<int> GraphMode::nodeAt(sf::Vector2f point, sf::FloatRect area) const {
	for (int node = graph_.nodeCount() - 1; node >= 0; node--) {
		sf::Vector2f p = positionOf(node, area);
		if (std::hypot(point.x - p.x, point.y - p.y) <= NODE_RADIUS + 3.f) {
			return node;
		}
	}
	return std::nullopt;
}

std::optional<int> GraphMode::edgeAt(sf::Vector2f point, sf::FloatRect area) const {
	int best = -1;
	float bestDistance = 7.f;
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
	}
}

bool GraphMode::keyPressed(const sf::Event::KeyPressed& key) {
	using Key = sf::Keyboard::Key;
	if (key.code == Key::R) {
		generate(true);
		return true;
	}
	if (key.code == Key::Delete || key.code == Key::Backspace) {
		if (hoverNode_ != -1) {
			graph_.removeNode(hoverNode_);
		} else if (hoverEdge_ != -1) {
			graph_.removeEdge(hoverEdge_);
		} else {
			return false;
		}
		hoverNode_ = hoverEdge_ = -1;
		restartRun();
		return true;
	}
	return playback::shortcut(player_, key);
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
				restartRun();
			}
		}
		ImGui::EndPopup();
	}
	if (ImGui::BeginPopup("edge")) {
		if (popupEdge_ >= 0 && popupEdge_ < graph_.edgeCount()) {
			const GraphEdge& e = graph_.edges()[static_cast<size_t>(popupEdge_)];
			ImGui::TextDisabled("Edge %s%s%s", Graph::nodeName(e.from).c_str(),
			                    graph_.directed() ? " -> " : " - ", Graph::nodeName(e.to).c_str());
			int weight = static_cast<int>(e.weight);
			ImGui::SetNextItemWidth(120.f);
			if (ImGui::InputInt("Weight", &weight)) {
				graph_.setWeight(popupEdge_, std::clamp(weight, -99, 999));
				restartRun();
			}
			if (graph_.directed() && ImGui::MenuItem("Reverse direction")) {
				GraphEdge reversed{e.to, e.from, e.weight};
				graph_.removeEdge(popupEdge_);
				popupEdge_ = graph_.addEdge(reversed.from, reversed.to, reversed.weight);
				restartRun();
			}
			if (ImGui::MenuItem("Delete edge")) {
				graph_.removeEdge(popupEdge_);
				popupEdge_ = -1;
				ImGui::CloseCurrentPopup();
				restartRun();
			}
		}
		ImGui::EndPopup();
	}
}

void GraphMode::controls() {
	ImGui::SeparatorText("Algorithm");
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

	ImGui::SeparatorText("Graph");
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
	ImGui::SetNextItemWidth(-90.f);
	if (ImGui::SliderInt("Nodes", &nodeCount_, 2, Graph::MAX_NODES, "%d", ImGuiSliderFlags_AlwaysClamp)) {
		generate(false);
	}
	if (ImGui::Button("Generate (R)", ImVec2{140.f, 0.f})) {
		generate(true);
	}
	ImGui::SameLine();
	if (ImGui::Button("Clear", ImVec2{-1.f, 0.f})) {
		graph_ = Graph{};
		graph_.setDirected(false);
		restartRun();
	}
	bool directed = graph_.directed();
	if (ImGui::Checkbox("Directed", &directed)) {
		graph_.setDirected(directed);
		restartRun();
	}
	ImGui::SetItemTooltip("Edges go one way (arrows). The negative presets and the DAG are always directed.");

	ImGui::SeparatorText("Edit");
	ImGui::PushTextWrapPos(0.f);
	ImGui::TextDisabled("Click empty space: add a node. Drag a node: move it. Right-drag from one node to "
	                    "another: add an edge. Right-click a node: start / goal / delete. Click an edge: "
	                    "weight. Delete key: remove what is under the mouse.");
	ImGui::PopTextWrapPos();

	ImGui::SeparatorText("View");
	ImGui::Checkbox("Weights", &showWeights_);
	ImGui::SameLine();
	ImGui::Checkbox("Values", &showValues_);
	ImGui::SetItemTooltip("Distances, keys, indexes and labels next to the nodes");

	ImGui::SeparatorText("Colours");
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

std::string GraphMode::describe(const Event& event) const {
	std::string text;
	for (const CaptionPart& part : captionFor(&event)) {
		text += part.text;
	}
	return text;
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

void GraphMode::matrixTable() {
	const GraphState& state = player_.state();
	int n = state.matrixSize;
	if (n == 0) {
		return;
	}
	ImGui::SeparatorText("Distance matrix (row = from)");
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
	if (ImGui::BeginTable("matrix", n + 1, flags, ImVec2{0.f, std::max(80.f, height)})) {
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
				if (value >= INF_DISTANCE) {
					ImGui::TextDisabled("∞");
				} else {
					ImGui::Text("%lld", value);
				}
			}
		}
		ImGui::EndTable();
	}
}

void GraphMode::info() {
	const Entry& e = entry();
	ImGui::SeparatorText(std::string(e.name()).c_str());
	std::string_view description = e.path ? e.path->description : e.graph->description;
	ImGui::TextWrapped("%s", std::string(description).c_str());
	if (ImGui::BeginTable("complexity", 2, ImGuiTableFlags_Borders | ImGuiTableFlags_SizingStretchSame)) {
		ImGui::TableSetupColumn("Time");
		ImGui::TableSetupColumn("Space");
		ImGui::TableHeadersRow();
		ImGui::TableNextRow();
		ImGui::TableNextColumn();
		ImGui::TextUnformatted(std::string(e.path ? e.path->time : e.graph->time).c_str());
		ImGui::TableNextColumn();
		ImGui::TextUnformatted(std::string(e.path ? e.path->space : e.graph->space).c_str());
		ImGui::EndTable();
	}
	const ImVec4 warning{0.95f, 0.7f, 0.35f, 1.f};
	ImGui::PushTextWrapPos(0.f);
	if (e.path && runGraph_->hasNegativeWeight() && !e.path->negativeWeights) {
		ImGui::TextColored(warning,
		                   "This graph has negative weights: %s may give a wrong answer (Bellman-Ford "
		                   "handles them).",
		                   std::string(e.path->name).c_str());
	}
	if (e.graph && e.graph->kind == GraphKind::Directed && !runGraph_->directed()) {
		ImGui::TextColored(warning, "Needs a directed graph: tick Directed or pick the DAG preset.");
	}
	if (e.graph && e.graph->kind == GraphKind::Undirected && runGraph_->directed()) {
		ImGui::TextColored(warning, "Spanning trees ignore directions: the edges count as undirected.");
	}
	if (e.path && e.path->usesHeuristic) {
		ImGui::TextDisabled("h = straight-line distance x the smallest weight per length of any edge, so it "
		                    "never overestimates (0 with negative weights).");
	}
	ImGui::PopTextWrapPos();

	ImGui::SeparatorText("Counters");
	const GraphState& state = player_.state();
	if (e.path) {
		ImGui::Text("Visited: %lld    Reached: %lld", state.visited, state.reached);
	} else if (e.graph->usesMatrix) {
		ImGui::Text("Matrix updates: %lld", state.matrixWrites);
	} else if (e.graph->family == "Minimum spanning tree") {
		ImGui::Text("Edges kept: %lld", state.accepted);
	} else {
		ImGui::Text("Nodes done: %lld", state.visited);
	}

	ImGui::SeparatorText("Step");
	if (const Event* current = player_.current()) {
		ImGui::TextWrapped("%s", describe(*current).c_str());
	} else {
		ImGui::TextDisabled("Not started: press Play or Right.");
	}

	ImGui::SeparatorText("Pseudocode");
	int line = player_.current() ? player_.current()->line : -1;
	const auto& pseudocode = e.path ? e.path->pseudocode : e.graph->pseudocode;
	for (int i = 0; i < static_cast<int>(pseudocode.size()); i++) {
		ImGui::PushID(i);
		ImGui::Selectable(std::string(pseudocode[static_cast<size_t>(i)]).c_str(), i == line);
		ImGui::PopID();
	}
	matrixTable();
}

void GraphMode::playback() {
	playback::bar(player_);
}

void GraphMode::update(double seconds) {
	player_.update(seconds);
	player_.prefetch(playback::PREFETCH_PER_FRAME);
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
		sf::Vector2f offset = twin ? normal * 5.f : sf::Vector2f{};
		sf::Vector2f from = a + dir * NODE_RADIUS + offset;
		sf::Vector2f to = b - dir * (NODE_RADIUS + (graph_.directed() ? 2.f : 0.f)) + offset;
		float width = edgeWidth[static_cast<size_t>(e)];
		if (e == currentEdge) {
			addLine(shapes, from, to, width + 5.f, theme::CURRENT);
		} else if (e == hoverEdge_) {
			addLine(shapes, from, to, width + 3.f, sf::Color{255, 255, 255, 90});
		}
		addLine(shapes, from, to, width, edgeColor[static_cast<size_t>(e)]);
		if (graph_.directed()) {
			addArrowHead(shapes, to, dir, 13.f + width,
			             e == currentEdge ? theme::CURRENT : edgeColor[static_cast<size_t>(e)]);
		}
		if (showWeights_) {
			sf::Vector2f mid = (from + to) / 2.f + normal * (twin ? 13.f : 11.f);
			ImU32 color = edge.weight < 0 ? toU32(theme::GOAL) : toU32(sf::Color{215, 220, 232});
			weightLabels.push_back({{mid.x, mid.y}, std::to_string(edge.weight), color});
		}
	}
	// The edge being drawn with the right mouse button
	if (edgeFrom_ != -1) {
		addLine(shapes, positionOf(edgeFrom_, area), mouse_, 2.f, sf::Color{255, 255, 255, 140});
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
		sf::CircleShape circle(NODE_RADIUS);
		circle.setOrigin({NODE_RADIUS, NODE_RADIUS});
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
			circle.setOutlineThickness(4.f);
		} else if (endpoint && v == graph_.start()) {
			circle.setOutlineColor(theme::START);
			circle.setOutlineThickness(3.5f);
		} else if (entry().path && v == graph_.goal()) {
			circle.setOutlineColor(theme::GOAL);
			circle.setOutlineThickness(3.5f);
		} else if (v == hoverNode_) {
			circle.setOutlineColor(sf::Color{255, 255, 255, 150});
			circle.setOutlineThickness(2.f);
		}
		target.draw(circle);
		bool dark = fill == theme::PATH || fill == theme::FRONTIER || group >= 0;
		caption::label({p.x, p.y}, Graph::nodeName(v),
		               dark ? IM_COL32(20, 22, 28, 255) : IM_COL32(235, 238, 245, 255), fontSize * 1.05f,
		               false);
		if (showValues_) {
			std::string values = nodeValues(v);
			if (!values.empty()) {
				caption::label({p.x, p.y + NODE_RADIUS + 11.f}, values, toU32(sf::Color{225, 228, 238}),
				               fontSize * 0.85f);
			}
		}
	}
	for (const WeightLabel& label : weightLabels) {
		caption::label(label.at, label.text, label.color, fontSize * 0.85f);
	}
}
