// The graph tab's side panels: controls, captions, the distance matrix and the info panel
#include "gui/graph_mode.hpp"

#include "graph_mode_shared.hpp"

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
	case EventType::Call:
	case EventType::Return:
		return callCaption(*event);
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
	if (name != "query") {
		return PlayerMode::setOption(name, value);
	}
	if (value.size() != 3 || value[1] != ',') {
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

// Quiz questions: which node is visited next, which edge joins or is dropped
std::string GraphMode::describe(const Event& event) const {
	if (event.type == EventType::Mark && (event.value == static_cast<long long>(NodeMark::Visited) ||
	                                      event.value == static_cast<long long>(NodeMark::VisitedB))) {
		return "visit " + Graph::nodeName(event.a);
	}
	if (event.type == EventType::EdgeMark && event.value == static_cast<long long>(EdgeMark::Tree)) {
		return "keep edge " + edgeName(event.a);
	}
	if (event.type == EventType::EdgeMark && event.value == static_cast<long long>(EdgeMark::Rejected)) {
		return "drop edge " + edgeName(event.a);
	}
	return {};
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
