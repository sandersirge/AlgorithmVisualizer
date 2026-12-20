// The graph tab's side panels: controls, captions, the distance matrix and the info panel
#include "gui/graph_mode.hpp"

#include "graph_mode_shared.hpp"

#include "core/edge_list.hpp"
#include "core/random.hpp"
#include "core/settings.hpp"
#include "gui/file_dialog.hpp"
#include "gui/playback.hpp"
#include "gui/scale.hpp"
#include "gui/theme.hpp"
#include "gui/ui.hpp"

#include <SFML/Graphics/CircleShape.hpp>
#include <SFML/Graphics/VertexArray.hpp>
#include <imgui.h>

#include <algorithm>
#include <chrono>
#include <cmath>
#include <filesystem>
#include <format>
#include <fstream>
#include <sstream>

using namespace graph_view;

namespace {

// A caption around a coloured node or edge: before + it + after
struct Wording {
	std::string_view before = {};
	std::string_view after = {};
	bool set() const { return !before.empty() || !after.empty(); }
};

// What the generic events mean in an algorithm (key = its id) or a family (key = the family), where
// the default wording does not fit. Unset = the default. In the group wordings {} is the group + 1.
// The web version has the same table (web/src/app/graph/graph-captions.ts).
struct CaptionWords {
	std::string_view key = {};
	Wording group = {};        // NodeGroup (with groupOther set: group 0 only)
	Wording groupOther = {};   // NodeGroup, groups 1 and up, when they mean something else (two sides)
	Wording candidate = {};    // EdgeMark Candidate
	Wording tree = {};         // EdgeMark Tree
	Wording rejected = {};     // EdgeMark Rejected
	Wording released = {};     // EdgeMark None
	Wording releasedTree = {}; // EdgeMark None, from Tree
	Wording path = {};         // Mark Path
	Wording pathDirected = {}; // Mark Path on a directed graph
};

constexpr Wording COMPONENT_NUMBER{"", " belongs to component {}"};
constexpr Wording COLOUR_NUMBER{"", " gets colour {}"};
constexpr Wording ON_TOUR{"Edge ", " is on the tour"};
constexpr Wording LEAVES_TOUR{"Edge ", " leaves the tour"};

const CaptionWords CAPTION_WORDS[] = {
    {.key = "topological", .tree = {"Remove edge ", ""}},
    {.key = "tarjan", .group = COMPONENT_NUMBER},
    {.key = "kosaraju", .group = COMPONENT_NUMBER, .tree = {"Follow ", " backwards"}},
    {.key = "articulation",
     .candidate = {"Go down edge ", ""},
     .tree = {"Edge ", " is a bridge"},
     .released = {"Edge ", " is not a bridge"},
     .path = {"", " is a cut vertex"}},
    {.key = "hierholzer",
     .candidate = {"Walk along edge ", ""},
     .tree = {"Edge ", " goes into the tour"},
     .path = {"", " has an odd degree"},
     .pathDirected = {"", " has out-degree != in-degree"}},
    {.key = "greedy_colouring",
     .group = COLOUR_NUMBER,
     .candidate = {"Edge ", " leads to a coloured neighbour"},
     .released = {"Done with edge ", ""}},
    {.key = "dsatur", .group = COLOUR_NUMBER},
    {.key = "bipartite",
     .group = {"", " goes on side {}"},
     .rejected = {"Edge ", " is on the odd cycle"},
     .path = {"", " is on the odd cycle"}},
    {.key = "tsp_nearest", .tree = ON_TOUR, .releasedTree = LEAVES_TOUR},
    {.key = "tsp_2opt", .tree = ON_TOUR, .releasedTree = LEAVES_TOUR},
    {.key = "hopcroft_karp",
     .group = {"", " is on the left side"},
     .groupOther = {"", " is on the right side"},
     .tree = {"Edge ", " joins the matching"},
     .rejected = {"Edge ", " joins two nodes of the same side"},
     .releasedTree = {"Edge ", " leaves the matching"}},
    {.key = "Flow and matching",
     .group = {"", " is on the source side"},
     .groupOther = {"", " is on the sink side"}},
    // D* Lite: group 1 is the agent, 0 the nodes it walked
    {.key = "dstar_lite", .group = {"", " has been walked"}, .groupOther = {"The agent is at ", ""}},
};

// The row of the algorithm, else of its family, else an empty row (all defaults)
const CaptionWords& captionWords(std::string_view id, std::string_view family) {
	static const CaptionWords none{};
	for (std::string_view key : {id, family}) {
		for (const CaptionWords& words : CAPTION_WORDS) {
			if (words.key == key) {
				return words;
			}
		}
	}
	return none;
}

Caption worded(const Wording& wording, const std::string& subject, sf::Color colour, long long group = 0) {
	auto fill = [group](std::string_view text) {
		std::string s(text);
		if (auto at = s.find("{}"); at != std::string::npos) {
			s.replace(at, 2, std::to_string(group + 1));
		}
		return s;
	};
	Caption c;
	if (!wording.before.empty()) {
		c.push_back({fill(wording.before)});
	}
	c.push_back({subject, colour});
	if (!wording.after.empty()) {
		c.push_back({fill(wording.after)});
	}
	return c;
}

constexpr const char* UNDIRECTED_NOTE = "This algorithm ignores directions: the edges count as undirected.";
constexpr const char* EULER_HINT =
    "Try the Euler preset: a random closed walk, so every degree is even (in = out when directed).";

// The number of different groups (colours, sides)
int colourCount(const GraphState& state) {
	std::vector<int> seen;
	for (int g : state.group) {
		if (g >= 0 && std::ranges::find(seen, g) == seen.end()) {
			seen.push_back(g);
		}
	}
	return static_cast<int>(seen.size());
}

// A multi-line text box that edits a std::string (grows it as needed)
bool inputText(const char* label, std::string& text, ImVec2 size) {
	auto resize = [](ImGuiInputTextCallbackData* data) {
		if (data->EventFlag == ImGuiInputTextFlags_CallbackResize) {
			auto* string = static_cast<std::string*>(data->UserData);
			string->resize(static_cast<std::size_t>(data->BufTextLen));
			data->Buf = string->data();
		}
		return 0;
	};
	return ImGui::InputTextMultiline(label, text.data(), text.capacity() + 1, size,
	                                 ImGuiInputTextFlags_CallbackResize, resize, &text);
}

bool inputLine(const char* label, const char* hint, std::string& text) {
	auto resize = [](ImGuiInputTextCallbackData* data) {
		if (data->EventFlag == ImGuiInputTextFlags_CallbackResize) {
			auto* string = static_cast<std::string*>(data->UserData);
			string->resize(static_cast<std::size_t>(data->BufTextLen));
			data->Buf = string->data();
		}
		return 0;
	};
	return ImGui::InputTextWithHint(label, hint, text.data(), text.capacity() + 1,
	                                ImGuiInputTextFlags_CallbackResize, resize, &text);
}

// Shortest distances between all nodes with the edges both ways (for the TSP tour cost)
std::vector<long long> undirectedDistances(const Graph& g) {
	int n = g.nodeCount();
	std::vector<long long> d(static_cast<size_t>(n) * static_cast<size_t>(n), INF_DISTANCE);
	auto at = [&](int i, int j) -> long long& { return d[static_cast<size_t>(i * n + j)]; };
	for (int i = 0; i < n; i++) {
		at(i, i) = 0;
	}
	for (const GraphEdge& edge : g.edges()) {
		at(edge.from, edge.to) = std::min(at(edge.from, edge.to), edge.weight);
		at(edge.to, edge.from) = std::min(at(edge.to, edge.from), edge.weight);
	}
	for (int k = 0; k < n; k++) {
		for (int i = 0; i < n; i++) {
			for (int j = 0; j < n; j++) {
				if (at(i, k) < INF_DISTANCE && at(k, j) < INF_DISTANCE) {
					at(i, j) = std::min(at(i, j), at(i, k) + at(k, j));
				}
			}
		}
	}
	return d;
}

// The TSP runs' tour: the nodes in the order of their position (distance), each leg a shortest path
// (d from undirectedDistances). Closed once every node has a position. Returns the cost and whether
// closed.
std::pair<long long, bool> tourCost(const Graph& g, const std::vector<long long>& d,
                                    const GraphState& state) {
	int n = g.nodeCount();
	auto at = [&](int i, int j) { return d[static_cast<size_t>(i * n + j)]; };
	std::vector<int> order;
	for (int v = 0; v < n; v++) {
		if (state.distance[static_cast<size_t>(v)] < INF_DISTANCE) {
			order.push_back(v);
		}
	}
	std::ranges::stable_sort(order, {}, [&](int v) { return state.distance[static_cast<size_t>(v)]; });
	bool closed = n > 1 && static_cast<int>(order.size()) == n;
	long long cost = 0;
	for (size_t i = 0; i + 1 < order.size() + (closed ? 1 : 0); i++) {
		long long leg = at(order[i], order[(i + 1) % order.size()]);
		cost = leg >= INF_DISTANCE || cost >= INF_DISTANCE ? INF_DISTANCE : cost + leg;
	}
	return {cost, closed};
}

} // namespace

void GraphMode::controls() {
	if (ui::beginSection("Algorithm")) {
		ImGui::SetNextItemWidth(-1.f);
		if (ImGui::BeginCombo("##algorithm", std::string(entry().name()).c_str(),
		                      ImGuiComboFlags_HeightLarge)) {
			for (int i = 0; i < static_cast<int>(entries_.size()); i++) {
				const Entry& e = entries_[static_cast<size_t>(i)];
				if (i == 0 || e.family() != entries_[static_cast<size_t>(i) - 1].family()) {
					ImGui::SeparatorText(std::string(e.family()).c_str());
				}
				if (ImGui::Selectable(std::string(e.name()).c_str(), i == entryIndex_)) {
					selectAlgorithm(e.id());
				}
			}
			ImGui::EndCombo();
		}
		ui::endSection();
	}

	if (ui::beginSection("Graph")) {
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
		ui::field("Nodes");
		if (ImGui::SliderInt("##nodes", &nodeCount_, 2, Graph::MAX_NODES, "%d",
		                     ImGuiSliderFlags_AlwaysClamp)) {
			generate(false);
		}
		if (ALL_PRESETS[presetIndex_] == GraphPreset::LargeRandom && nodeCount_ < LARGE_RANDOM_NODES) {
			ui::hint("This preset has at least %d nodes.", LARGE_RANDOM_NODES);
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
		if (ui::checkbox("Directed", &directed)) {
			graph_.setDirected(directed);
			restartRun();
		}
		ImGui::SetItemTooltip(
		    "Edges go one way (arrows). The negative presets and the DAG are always directed.");
		ImGui::SameLine();
		ui::hint("%d nodes, %d edges", graph_.nodeCount(), graph_.edgeCount());
		ui::endSection();
	}

	importExportPanel();

	if (ui::beginSection("View")) {
		ui::checkbox("Weights", &showWeights_);
		ImGui::SameLine();
		ui::checkbox("Values", &showValues_);
		ImGui::SetItemTooltip("Distances, keys, indexes and labels next to the nodes");
		motionCheckbox();
		ui::endSection();
	}

	if (!ui::beginSection("Colours")) {
		return;
	}
	if (entry().path) {
		legend(theme::FRONTIER, "frontier (in the queue)");
		legend(theme::VISITED, "visited");
		legend(theme::PATH, "path");
		if (entry().path->walks) {
			// D* Lite: node groups 1 and 0 are the agent and the nodes it walked
			legend(groupColor(1), "agent (where it stands)");
			legend(groupColor(0), "walked");
		}
	} else if (entry().graph->family == "Minimum spanning tree") {
		legend(theme::FRONTIER, "candidate edge");
		legend(theme::SORTED, "tree edge");
		legend(REJECTED, "dropped edge (closes a cycle)");
		ui::hint("Node colours: components");
	} else if (entry().graph->id == "tarjan") {
		legend(theme::FRONTIER, "on the stack");
		ui::hint("Node colours: components");
	} else if (entry().graph->id == "hopcroft_karp") {
		legend(theme::FRONTIER, "in the search, free edge on the path");
		legend(theme::SORTED, "matched edge");
		legend(theme::SCANNED, "dead end (this phase)");
		ui::hint("Node colours: the two sides");
	} else if (entry().graph->family == "Flow and matching") {
		legend(theme::FRONTIER, "reached by the search");
		legend(theme::PATH, "augmenting path");
		legend(theme::VISITED, "edge with flow (label: flow/capacity)");
		legend(theme::WRITE, "full edge");
		legend(theme::colors().residual, "faint arrow: flow that can be pushed back");
		legend(theme::GOAL, "minimum cut (at the end)");
		if (entry().graph->id == "dinic") {
			legend(theme::SCANNED, "dead end (this phase)");
		}
		ui::hint("Node colours at the end: source side | sink side");
	} else if (entry().graph->id == "topological") {
		legend(theme::FRONTIER, "in-degree 0, waiting");
		legend(theme::VISITED, "placed in the order");
		legend(theme::SORTED, "edge removed");
	} else if (entry().graph->usesMatrix) {
		legend(theme::FRONTIER, "current k (paths may go through it)");
		legend(theme::VISITED, "done as k");
	} else {
		// As the web version's list
		legend(theme::FRONTIER, "waiting / considered");
		legend(theme::VISITED, "done");
		legend(theme::SORTED, "tree edge");
		legend(REJECTED, "dropped edge");
		legend(theme::PATH, "path");
		if (entry().graph->id == "bipartite") {
			legend(theme::PATH, "ring: on the odd cycle");
		}
	}
	bool flow = entry().graph && entry().graph->kind == GraphKind::Directed &&
	            entry().graph->family == "Flow and matching";
	if (entry().path || entry().graph->id == "prim") {
		legend(theme::START, "start");
	}
	if (entry().path) {
		legend(theme::GOAL, "goal");
	}
	if (flow) {
		legend(theme::START, "source (start)");
		legend(theme::GOAL, "sink (goal)");
	}
	ui::endSection();
}

void GraphMode::loadEdgeFile() {
	std::ifstream in{file_dialog::pathFromUtf8(importPath_)};
	std::stringstream text;
	text << in.rdbuf();
	if (in) {
		importText_ = text.str();
		importErrors_.clear();
	} else {
		importErrors_ = {std::format("Could not read {}", importPath_)};
	}
}

void GraphMode::importExportPanel() {
	if (auto file = importDialog_.take()) {
		importPath_ = file_dialog::pathToUtf8(*file);
		loadEdgeFile();
	}
	if (!ui::beginSection("Edge list")) {
		return;
	}
	ui::hint("\"A B 4\" or \"1 2 4\" per line: from, to, weight");
	inputText("##edges", importText_, ImVec2{-1.f, ImGui::GetTextLineHeight() * 6.f});
	if (ImGui::Button("Import", ImVec2{px(100.f), 0.f})) {
		importEdgeList();
	}
	ImGui::SetItemTooltip("Replaces the graph (undo brings it back). Also: '#' comments, \"directed\", "
	                      "\"start A\", \"goal B\", a lone node \"K\".");
	ImGui::SameLine();
	ui::checkbox("Directed##import", &importDirected_);
	if (file_dialog::available()) {
		ImGui::BeginDisabled(file_dialog::busy());
		if (ui::button("Browse…", ImVec2{-1.f, 0.f}, ui::ButtonKind::Secondary,
		               "Chooses a text file and reads it into the box above")) {
			importDialog_.open({.title = "Open an edge list",
			                    .kind = "Edge lists",
			                    .extensions = {"txt", "csv", "tsv", "edges"}});
		}
		ImGui::EndDisabled();
	}
	ImGui::SetNextItemWidth(-px(70.f));
	inputLine("##path", "or a file to load", importPath_);
	ImGui::SameLine();
	if (ImGui::Button("Load", ImVec2{-1.f, 0.f})) {
		loadEdgeFile();
	}
	if (ImGui::Button("Copy this graph", ImVec2{px(140.f), 0.f})) {
		std::string list = formatEdgeList(graph_);
		ImGui::SetClipboardText(list.c_str());
		importText_ = list;
		exportNote_ = "Copied (and put in the box above).";
	}
	ImGui::SameLine();
	if (ImGui::Button("Save", ImVec2{-1.f, 0.f})) {
		auto now = std::chrono::floor<std::chrono::seconds>(std::chrono::system_clock::now());
		std::filesystem::path folder = defaultExportFolder();
		std::error_code error;
		std::filesystem::create_directories(folder, error);
		std::filesystem::path file = folder / std::format("algoviz-graph-{:%Y%m%d-%H%M%S}.txt", now);
		std::ofstream out(file, std::ios::binary);
		out << formatEdgeList(graph_);
		exportNote_ = out.good() ? std::format("Saved to {}", file.string())
		                         : std::format("Could not write {}", file.string());
	}
	ImGui::PushTextWrapPos(0.f);
	if (!exportNote_.empty()) {
		ui::hint("%s", exportNote_.c_str());
	}
	constexpr std::size_t SHOWN = 6;
	for (std::size_t i = 0; i < importErrors_.size() && i < SHOWN; i++) {
		ImGui::TextColored(ui::WARNING, "%s", importErrors_[i].c_str());
	}
	if (importErrors_.size() > SHOWN) {
		ImGui::TextColored(ui::WARNING, "... and %zu more", importErrors_.size() - SHOWN);
	}
	ImGui::PopTextWrapPos();
	ui::endSection();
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
		        {std::format("   ·   {}", toolbar::graphHint(tool_)), MUTED}};
	}
	const GraphState& state = player_.state();
	const CaptionWords& words = captionWords(entry().id(), entry().family());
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
		if (static_cast<NodeMark>(event->flags >> 4) == NodeMark::Unseen) {
			return {{"Next round: "}, {node(event->a)}, {" forgets its mark", MUTED}};
		}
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
			if (runGraph_->directed() && words.pathDirected.set()) {
				return worded(words.pathDirected, node(event->a), theme::PATH);
			}
			return worded(words.path.set() ? words.path : Wording{"Path goes through ", ""}, node(event->a),
			              theme::PATH);
		case NodeMark::Scanned:
			return {{node(event->a), theme::SCANNED}, {" is a dead end: step back and skip it this phase"}};
		default:
			return {{"Mark "}, {node(event->a)}};
		}
	case EventType::EdgeMark:
		switch (static_cast<EdgeMark>(event->value)) {
		case EdgeMark::Candidate:
			return worded(words.candidate.set() ? words.candidate : Wording{"Consider edge ", ""},
			              edgeName(event->a), theme::FRONTIER);
		case EdgeMark::Tree:
			return worded(words.tree.set() ? words.tree : Wording{"Edge ", " joins the tree"},
			              edgeName(event->a), theme::SORTED);
		case EdgeMark::Rejected:
			return worded(words.rejected.set() ? words.rejected
			                                   : Wording{"Drop edge ", ": its ends are already connected"},
			              edgeName(event->a), REJECTED);
		case EdgeMark::Cut:
			return {{"Edge "}, {edgeName(event->a), theme::GOAL}, {" crosses the minimum cut (it is full)"}};
		default:
			if (words.releasedTree.set() && static_cast<EdgeMark>(event->old) == EdgeMark::Tree) {
				return worded(words.releasedTree, edgeName(event->a), CaptionPart{}.color);
			}
			if (words.released.set()) {
				return worded(words.released, edgeName(event->a), CaptionPart{}.color);
			}
			return {{"Edge "}, {edgeName(event->a)}, {" is released", MUTED}};
		}
	case EventType::MatrixSet:
		return {{std::format("dist[{}][{}] = ", node(event->a), node(event->b))},
		        {number(event->value), theme::WRITE},
		        {std::format("  (was {})", number(event->old)), MUTED}};
	case EventType::NodeLabel:
		return {{std::format("{}[{}] = ", labelName.empty() ? "label" : labelName, node(event->a))},
		        {number(event->value), theme::WRITE},
		        {std::format("  (was {})", number(event->old)), MUTED}};
	case EventType::EdgeLabel: {
		const GraphEdge& edge = runGraph_->edges()[static_cast<size_t>(event->a)];
		Caption c{{std::format("flow {}{}{} = ", node(edge.from), "→", node(edge.to))},
		          {std::format("{}/{}", event->value, edge.weight), theme::WRITE}};
		if (event->old != NO_LABEL) {
			long long change = event->value - event->old;
			c.push_back(
			    {std::format("  ({}{}{})", change >= 0 ? "+" : "", change, change < 0 ? ": pushed back" : ""),
			     MUTED});
		}
		return c;
	}
	case EventType::NodeGroup: {
		sf::Color colour = groupColor(static_cast<int>(event->value));
		if (event->value > 0 && words.groupOther.set()) {
			return worded(words.groupOther, node(event->a), colour, event->value);
		}
		if (words.group.set()) {
			return worded(words.group, node(event->a), colour, event->value);
		}
		return {{node(event->a), colour},
		        {std::format(" joins the component of {}", node(static_cast<int>(event->value)))}};
	}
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
	// query=B,AD: the distance matrix entry from B to AD
	if (name == "query") {
		std::size_t comma = value.find(',');
		int from = Graph::nodeIndex(value.substr(0, comma));
		int to = comma == std::string_view::npos ? -1 : Graph::nodeIndex(value.substr(comma + 1));
		if (from < 0 || to < 0) {
			return false;
		}
		queryFrom_ = from;
		queryTo_ = to;
		return true;
	}
	// tool=edge: the toolbar's tool
	if (name == "tool") {
		return toolbar::graphToolFromId(value, tool_);
	}
	// menu=B, menu=B-C or menu=empty: the open menu of a node, an edge or empty space
	if (name == "menu") {
		std::size_t dash = value.find('-');
		int from = Graph::nodeIndex(value.substr(0, dash));
		int to = dash == std::string_view::npos ? -1 : Graph::nodeIndex(value.substr(dash + 1));
		bool exists = dash == std::string_view::npos ? from >= 0 && from < graph_.nodeCount()
		                                             : from >= 0 && to >= 0 && graph_.findEdge(from, to) >= 0;
		if (value != "empty" && !exists) {
			return false;
		}
		menuOption_ = value;
		return true;
	}
	// zoom=2: zoom around the middle of the view
	if (name == "zoom") {
		std::string text(value);
		char* end = nullptr;
		double factor = std::strtod(text.c_str(), &end);
		if (text.empty() || end != text.c_str() + text.size() ||
		    !(factor >= MIN_ZOOM && factor <= MAX_ZOOM)) {
			return false;
		}
		zoom_ = static_cast<float>(factor); // around the middle: pan_ stays
		return true;
	}
	// layout=on: the force-directed layout (no animation)
	if (name == "layout" && value == "on") {
		layoutGraph();
		layoutFrom_.clear();
		return true;
	}
	// import=FILE: the edge list in the file
	if (name == "import") {
		std::ifstream in{std::filesystem::path(std::string(value))};
		std::stringstream text;
		text << in.rdbuf();
		if (!in) {
			return false;
		}
		importText_ = text.str();
		importEdgeList();
		return importErrors_.empty();
	}
	return PlayerMode::setOption(name, value);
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
		ui::hint("Click an entry to see its path on the graph.");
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
		ui::hint("Its next hops are in rows that are not filled in yet.");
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
		ImGui::TextColored(ui::markText(theme::PATH), "%s", route.c_str());
		ImGui::SameLine();
		ImGui::TextColored(ui::MUTED, "cost %lld", cost);
		if (cost != distance) {
			ui::hint("The next hops of this round are still being updated: the route settles "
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
	if (!ui::beginSection("Distance matrix")) {
		return;
	}
	ui::hint("Row = from, column = to.");
	queryText();
	const Event* current = player_.current();
	int k = -1;
	for (int v = 0; v < n; v++) {
		if (state.marks[static_cast<size_t>(v)] == NodeMark::Frontier) {
			k = v;
		}
	}
	if (n > MATRIX_SHOWN) {
		// Hundreds of rows and columns would make the panel slow and unreadable; the caption and the
		// step log still name every entry
		ImGui::PushTextWrapPos(0.f);
		ImGui::TextColored(ui::MUTED, "%d nodes: showing the first %d rows and columns (A to %s).", n,
		                   MATRIX_SHOWN, Graph::nodeName(MATRIX_SHOWN - 1).c_str());
		ImGui::PopTextWrapPos();
		n = MATRIX_SHOWN;
	}
	ImGuiTableFlags flags = ImGuiTableFlags_Borders | ImGuiTableFlags_ScrollX | ImGuiTableFlags_ScrollY |
	                        ImGuiTableFlags_SizingFixedFit;
	// The whole table when it fits in half the panel, else it scrolls inside
	float height =
	    std::min(ImGui::GetWindowHeight() / 2.f, ImGui::GetFrameHeight() * static_cast<float>(n + 2));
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
				ImGui::PushStyleColor(ImGuiCol_Text, value >= INF_DISTANCE
				                                         ? ui::MUTED
				                                         : ImGui::GetStyleColorVec4(ImGuiCol_Text));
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
	ui::endSection();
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
	// Warnings and what to try stay in sight, not in the folded Complexity card
	if (e.path && runGraph_->hasNegativeWeight() && !e.path->negativeWeights) {
		ui::note(std::format(
		    "This graph has negative weights: {} may give a wrong answer. Bellman-Ford handles them.",
		    e.path->name));
	}
	if (e.graph && e.graph->kind == GraphKind::Directed && !runGraph_->directed()) {
		ui::note("Needs a directed graph: tick Directed or pick the DAG preset.");
	}
	if (e.graph && e.graph->kind == GraphKind::Undirected && runGraph_->directed()) {
		ui::note(UNDIRECTED_NOTE, ui::ACCENT);
	}
	if (e.graph && e.graph->family == "Flow and matching") {
		ui::hint("%s", e.graph->id == "hopcroft_karp"
		                   ? "Try the Bipartite preset. The sides are found by colouring the graph."
		                   : "Weights are capacities. The source is the start node, the sink the goal node: "
		                     "try the Flow network preset.");
	}
	if (e.graph && e.graph->id == "hierholzer" && ALL_PRESETS[presetIndex_] != GraphPreset::Euler) {
		ui::hint("%s", EULER_HINT);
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
	} else if (e.graph->family == "Colouring") {
		counters = {{"colours used", std::to_string(colourCount(state))},
		            {"nodes done", std::to_string(state.visited)}};
	} else if (e.graph->id == "articulation") {
		counters = {{"cut vertices", std::to_string(std::ranges::count(state.marks, NodeMark::Path))},
		            {"bridges", std::to_string(std::ranges::count(state.edgeMarks, EdgeMark::Tree))}};
	} else if (e.graph->id.starts_with("tsp_")) {
		if (tourDistances_.empty()) {
			tourDistances_ = undirectedDistances(*runGraph_);
		}
		auto [cost, closed] = tourCost(*runGraph_, tourDistances_, state);
		counters = {{closed ? "tour cost" : "cost so far", number(cost)}};
	} else if (e.graph->id == "hopcroft_karp") {
		auto matched = std::ranges::count(state.edgeMarks, EdgeMark::Tree);
		counters = {{"matching size", std::to_string(matched)},
		            {"nodes done", std::to_string(state.visited)}};
	} else if (e.graph->family == "Flow and matching") {
		// The flow out of the source (the edge labels)
		long long flow = 0;
		int full = 0;
		for (int i = 0; i < runGraph_->edgeCount(); i++) {
			const GraphEdge& edge = runGraph_->edges()[static_cast<size_t>(i)];
			long long f = state.edgeLabel[static_cast<size_t>(i)];
			if (f == NO_LABEL) {
				continue;
			}
			flow += (edge.from == runGraph_->start() ? f : 0) - (edge.to == runGraph_->start() ? f : 0);
			full += f > 0 && f >= edge.weight;
		}
		counters = {{player_.atEnd() ? "maximum flow" : "flow", std::to_string(flow)},
		            {"full edges", std::to_string(full)},
		            {"nodes done", std::to_string(state.visited)}};
	} else {
		counters = {{"nodes done", std::to_string(state.visited)}};
	}
	progressSections(std::move(counters));
	matrixTable();
	quizSection();
	if (ui::beginSection("Complexity")) {
		ui::chips({{"Time", std::string(e.path ? e.path->time : e.graph->time)},
		           {"Memory", std::string(e.path ? e.path->space : e.graph->space)}});
		if (e.path && e.path->usesHeuristic) {
			ui::paragraph(
			    "h = straight-line distance \u00D7 the smallest weight per length of any edge, so it never "
			    "overestimates (0 with negative weights).");
		}
		ui::endSection();
	}
}
