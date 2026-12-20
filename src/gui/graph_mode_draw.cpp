// The graph tab's drawing: edges, nodes and their labels, and the step animations
#include "gui/graph_mode.hpp"

#include "graph_mode_shared.hpp"

#include "core/random.hpp"
#include "gui/motion.hpp"
#include "gui/patterns.hpp"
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
#include <numbers>
#include <utility>

using namespace graph_view;

namespace {

// How long a node or edge takes to change colour (seconds, at slow speeds)
constexpr double FADE = 0.3;

// The fill of a node with a mark and a group (-1 = none)
sf::Color nodeFill(NodeMark mark, int group) {
	sf::Color fill = NODE;
	switch (mark) {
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
	case NodeMark::Scanned:
		fill = theme::SCANNED;
		break;
	default:
		break;
	}
	// The group shows unless the mark says more than "seen" (as in the web version). A node on the path
	// keeps its group colour and gets a ring in the path colour (pathRing).
	if (group >= 0 && (mark == NodeMark::Unseen || mark == NodeMark::Visited || mark == NodeMark::Path)) {
		fill = groupColor(group);
	}
	return fill;
}

sf::Color edgeMarkColor(EdgeMark mark) {
	switch (mark) {
	case EdgeMark::Candidate:
		return theme::FRONTIER;
	case EdgeMark::Tree:
		return theme::SORTED;
	case EdgeMark::Rejected:
		return REJECTED;
	case EdgeMark::Cut:
		return theme::GOAL;
	case EdgeMark::None:
		break;
	}
	return EDGE;
}

// An edge with flow: blue, wider with more flow, orange when full
sf::Color flowColor(long long flow, long long capacity) {
	if (flow <= 0) {
		return EDGE;
	}
	return flow >= capacity ? theme::WRITE : theme::VISITED;
}

float flowWidth(long long flow, long long capacity) {
	return flow <= 0 || capacity <= 0 ? 2.f
	                                  : 2.5f + 4.f * static_cast<float>(flow) / static_cast<float>(capacity);
}

} // namespace

void GraphMode::draw(sf::RenderTarget& target, sf::FloatRect area) {
	lastArea_ = area;
	drawMenu();
	// While an edge waits for its second node the caption says so
	Caption shown = captionFor(player_.current());
	if (draft_.waiting()) {
		shown = {{std::string(toolbar::graphHint(tool_, true)), theme::TEXT}};
	}
	caption::draw(area, shown);
	const GraphState& state = player_.state();
	const Event* current = player_.current();
	bool sameShape =
	    runGraph_->nodeCount() == graph_.nodeCount() && runGraph_->edgeCount() == graph_.edgeCount();
	if (!sameShape) {
		return; // a restart is pending
	}
	// Zoomed in, nodes may lie outside the drawing area: shapes and labels are clipped to it (below the
	// caption)
	float top = caption::height();
	sf::FloatRect clip{{area.position.x, area.position.y + top},
	                   {area.size.x, std::max(1.f, area.size.y - top)}};
	sf::View previousView = target.getView();
	sf::View clipped(clip);
	sf::Vector2f targetSize(target.getSize());
	clipped.setViewport({{clip.position.x / targetSize.x, clip.position.y / targetSize.y},
	                     {clip.size.x / targetSize.x, clip.size.y / targetSize.y}});
	target.setView(clipped);
	ImDrawList* labels = ImGui::GetBackgroundDrawList();
	labels->PushClipRect({clip.position.x, clip.position.y},
	                     {clip.position.x + clip.size.x, clip.position.y + clip.size.y}, true);
	syncMotion();
	double now = motion_.time();
	bool lively = motion_.enabled(); // glows and marching dashes (not when smooth motion is off)
	// Pulses and marching dashes: for a while after each change (see StepClock::liveliness())
	auto live = static_cast<float>(motion_.liveliness());
	double liveTime = motion_.liveTime();
	const Event* moving = animatedEvent();

	// Edge colours: the algorithm's edge marks, or for path searches the parent links and the path
	int n = graph_.nodeCount();
	auto m = static_cast<std::size_t>(graph_.edgeCount());
	std::vector<sf::Color> edgeColor(m, EDGE);
	std::vector<float> edgeWidth(m, 2.f);
	for (std::size_t e = 0; e < m; e++) {
		EdgeMark mark = state.edgeMarks[e];
		edgeColor[e] = edgeMarkColor(mark);
		edgeWidth[e] = mark == EdgeMark::Candidate                       ? 3.f
		               : mark == EdgeMark::Tree || mark == EdgeMark::Cut ? 5.f
		                                                                 : 2.f;
		// Flow algorithms: an edge without a mark shows how much flows through it
		long long flow = state.edgeLabel[e];
		if (mark == EdgeMark::None && flow != NO_LABEL) {
			long long capacity = std::max(0LL, graph_.edges()[e].weight);
			edgeColor[e] = flowColor(flow, capacity);
			edgeWidth[e] = flowWidth(flow, capacity);
		}
	}
	// The path's edges, each from the end nearer the start: they glow, and dashes march along them
	std::vector<std::pair<int, int>> glowing;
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
			if (onPath) {
				glowing.emplace_back(p, v);
			}
		}
	}
	// The clicked matrix entry's path, in the path colour
	std::vector<int> query = queryPath();
	for (std::size_t i = 1; i < query.size(); i++) {
		int e = runGraph_->findEdge(query[i - 1], query[i]);
		if (e >= 0) {
			edgeColor[static_cast<size_t>(e)] = theme::PATH;
			edgeWidth[static_cast<size_t>(e)] = 7.f;
			glowing.emplace_back(query[i - 1], query[i]);
		}
	}
	int currentEdge = -1;
	if (current && (current->type == EventType::EdgeMark || current->type == EventType::EdgeLabel)) {
		currentEdge = current->a;
	} else if (current && current->type == EventType::Reach && current->b >= 0) {
		currentEdge = edgeBetween(current->b, current->a);
	}

	// Node colours
	std::vector<sf::Color> nodeColor(static_cast<size_t>(n));
	for (int v = 0; v < n; v++) {
		nodeColor[static_cast<size_t>(v)] =
		    nodeFill(state.marks[static_cast<size_t>(v)], state.group[static_cast<size_t>(v)]);
	}

	// Nodes and edges whose colour a step changed fade from the colour they had; a jump puts all at rest
	auto fadeT = [&](double start) { return fadeLength_ > 0.0 ? (now - start) / fadeLength_ : 1.0; };
	auto shownColor = [&](sf::Color from, double start, sf::Color to) {
		double t = fadeT(start);
		return t < 1.0 && from.a > 0
		           ? motion::mix(from, to, motion::easeInOut(static_cast<float>(std::max(0.0, t))))
		           : to;
	};
	auto nn = static_cast<std::size_t>(n);
	if (nodeTarget_.size() != nn || edgeTarget_.size() != m || fadeEpoch_ != motion_.epoch()) {
		nodeTarget_ = nodeColor;
		nodeFadeFrom_.assign(nn, sf::Color::Transparent);
		nodeFadeStart_.assign(nn, -1e9);
		edgeTarget_ = edgeColor;
		edgeFadeFrom_.assign(m, sf::Color::Transparent);
		edgeFadeStart_.assign(m, -1e9);
		fadeEpoch_ = motion_.epoch();
		// A screenshot of a step half-way: the node or edge of the step is caught mid-fade
		if (motion_.holding() && current && current->a >= 0) {
			double start = now - motion_.progress() * FADE;
			fadeLength_ = FADE;
			auto a = static_cast<std::size_t>(current->a);
			if (a < nn && (current->type == EventType::Mark || current->type == EventType::Reach ||
			               current->type == EventType::NodeGroup)) {
				NodeMark mark = current->type == EventType::Mark ? static_cast<NodeMark>(current->old)
				                : current->type == EventType::Reach
				                    ? static_cast<NodeMark>(current->flags & 0x0F)
				                    : state.marks[a];
				int group =
				    current->type == EventType::NodeGroup ? static_cast<int>(current->old) : state.group[a];
				nodeFadeFrom_[a] = nodeFill(mark, group);
				nodeFadeStart_[a] = start;
			} else if (a < m && current->type == EventType::EdgeMark) {
				edgeFadeFrom_[a] = edgeMarkColor(static_cast<EdgeMark>(current->old));
				edgeFadeStart_[a] = start;
			} else if (a < m && current->type == EventType::EdgeLabel && current->old != NO_LABEL) {
				edgeFadeFrom_[a] = flowColor(current->old, std::max(0LL, graph_.edges()[a].weight));
				edgeFadeStart_[a] = start;
			}
		}
	} else {
		for (std::size_t v = 0; v < nn; v++) {
			if (nodeColor[v] != nodeTarget_[v]) {
				nodeFadeFrom_[v] = shownColor(nodeFadeFrom_[v], nodeFadeStart_[v], nodeTarget_[v]);
				nodeFadeStart_[v] = now;
				nodeTarget_[v] = nodeColor[v];
			}
		}
		for (std::size_t e = 0; e < m; e++) {
			if (edgeColor[e] != edgeTarget_[e]) {
				edgeFadeFrom_[e] = shownColor(edgeFadeFrom_[e], edgeFadeStart_[e], edgeTarget_[e]);
				edgeFadeStart_[e] = now;
				edgeTarget_[e] = edgeColor[e];
			}
		}
		if (motion_.animating()) {
			fadeLength_ = FADE * motion_.strength();
		}
	}

	// Where an edge is drawn: between the rims of its nodes; two directed edges between the same
	// nodes side by side
	struct EdgeLine {
		sf::Vector2f from, to, normal;
		bool twin = false;
		bool ok = false;
	};
	auto lineOf = [&](int e) {
		EdgeLine line;
		const GraphEdge& edge = graph_.edges()[static_cast<size_t>(e)];
		sf::Vector2f a = positionOf(edge.from, area);
		sf::Vector2f b = positionOf(edge.to, area);
		sf::Vector2f d = b - a;
		float length = std::hypot(d.x, d.y);
		if (length < 1.f) {
			return line;
		}
		sf::Vector2f dir = d / length;
		line.normal = {-dir.y, dir.x};
		int back = graph_.findEdge(edge.to, edge.from);
		line.twin =
		    graph_.directed() && back != -1 && graph_.edges()[static_cast<size_t>(back)].from == edge.to;
		sf::Vector2f offset = line.twin ? line.normal * px(5.f) : sf::Vector2f{};
		line.from = a + dir * nodeRadius() + offset;
		line.to = b - dir * (nodeRadius() + (graph_.directed() ? px(2.f) : 0.f)) + offset;
		line.ok = true;
		return line;
	};
	// The segment from node u to node v along their edge (either direction), or nothing
	auto segmentOf = [&](int u, int v) -> std::optional<std::pair<sf::Vector2f, sf::Vector2f>> {
		int e = edgeBetween(u, v);
		if (e < 0) {
			return std::nullopt;
		}
		EdgeLine line = lineOf(e);
		if (!line.ok) {
			return std::nullopt;
		}
		bool reversed = graph_.edges()[static_cast<size_t>(e)].from != u;
		return reversed ? std::pair{line.to, line.from} : std::pair{line.from, line.to};
	};

	sf::VertexArray shapes(sf::PrimitiveType::Triangles);
	// Zoomed or moved: a faint frame where nodes can go (the unit square)
	if (zoom_ != 1.f || pan_ != sf::Vector2f{}) {
		sf::FloatRect box = graphArea(area);
		sf::Vector2f centre = box.getCenter();
		sf::Vector2f half = box.size * (zoom_ / 2.f);
		sf::Vector2f corners[] = {centre - half + pan_,
		                          {centre.x + half.x + pan_.x, centre.y - half.y + pan_.y},
		                          centre + half + pan_,
		                          {centre.x - half.x + pan_.x, centre.y + half.y + pan_.y}};
		for (int i = 0; i < 4; i++) {
			addLine(shapes, corners[i], corners[(i + 1) % 4], px(1.f), theme::ink(28));
		}
	}
	// The path glows under its edges
	if (lively) {
		for (auto [u, v] : glowing) {
			if (auto segment = segmentOf(u, v)) {
				motion::addLine(shapes, segment->first, segment->second, px(18.f),
				                motion::faded(theme::PATH, 0.12f));
				motion::addLine(shapes, segment->first, segment->second, px(12.f),
				                motion::faded(theme::PATH, 0.2f));
			}
		}
	}
	float fontSize = ImGui::GetFontSize();
	struct WeightLabel {
		ImVec2 at;
		std::string text;
		ImU32 color;
	};
	std::vector<WeightLabel> weightLabels;
	bool matching = entry().graph && entry().graph->id == "hopcroft_karp"; // weights mean nothing there
	for (int e = 0; e < graph_.edgeCount(); e++) {
		const GraphEdge& edge = graph_.edges()[static_cast<size_t>(e)];
		EdgeLine line = lineOf(e);
		if (!line.ok) {
			continue;
		}
		auto i = static_cast<std::size_t>(e);
		sf::Color color = shownColor(edgeFadeFrom_[i], edgeFadeStart_[i], edgeColor[i]);
		float width = px(edgeWidth[i]);
		if (e == currentEdge) {
			addLine(shapes, line.from, line.to, width + px(5.f), theme::CURRENT);
		} else if (e == hoverEdge_) {
			addLine(shapes, line.from, line.to, width + px(3.f), theme::ink(90));
		}
		// With patterns on, candidate edges are dashed and rejected ones dotted
		switch (theme::strokeOf(color)) {
		case theme::Stroke::Solid:
			addLine(shapes, line.from, line.to, width, color);
			break;
		case theme::Stroke::Dashed:
			motion::addDashes(shapes, line.from, line.to, 0.f, px(9.f), px(6.f), 0.f, width, color);
			break;
		case theme::Stroke::Dotted:
			motion::addDashes(shapes, line.from, line.to, 0.f, std::max(width, px(3.f)), px(5.f), 0.f,
			                  std::max(width, px(3.f)), color);
			break;
		}
		if (graph_.directed()) {
			sf::Vector2f dir = sf::Vector2f{line.normal.y, -line.normal.x};
			addArrowHead(shapes, line.to, dir, px(13.f) + width, e == currentEdge ? theme::CURRENT : color);
		}
		long long flow = state.edgeLabel[i];
		sf::Vector2f mid = (line.from + line.to) / 2.f + line.normal * px(line.twin ? 13.f : 11.f);
		if (flow != NO_LABEL) {
			// Flow algorithms: flow / capacity, orange when full
			long long capacity = std::max(0LL, edge.weight);
			ImU32 labelColor =
			    flow >= capacity && capacity > 0 ? toU32(theme::WRITE) : toU32(theme::colors().edgeText);
			weightLabels.push_back({{mid.x, mid.y}, std::format("{}/{}", flow, edge.weight), labelColor});
		} else if (showWeights_ && !matching) {
			ImU32 labelColor = edge.weight < 0 ? toU32(theme::GOAL) : toU32(theme::colors().edgeText);
			weightLabels.push_back({{mid.x, mid.y}, std::to_string(edge.weight), labelColor});
		}
		// The residual graph during a flow run: an edge with flow can take it back, a faint arrow the
		// other way with that room
		if (flow != NO_LABEL && flow > 0 && !player_.atEnd()) {
			sf::Vector2f side = -line.normal * px(line.twin ? 4.f : 7.f);
			sf::Vector2f dir = sf::Vector2f{-line.normal.y, line.normal.x};
			sf::Color faint = motion::faded(theme::colors().residual, 95.f / 255.f);
			sf::Vector2f tip = line.from + side;
			addLine(shapes, line.to + side, tip - dir * px(7.f), px(1.5f), faint);
			addArrowHead(shapes, tip, dir, px(9.f), faint);
			sf::Vector2f at = (line.from + line.to) / 2.f + side * 2.6f;
			weightLabels.push_back({{at.x, at.y}, std::to_string(flow), toU32(MUTED)});
		}
	}
	// At the end, dashes march along the path from its start to its end
	if (lively && player_.atEnd()) {
		auto offset = static_cast<float>(liveTime * px(33.f));
		for (auto [u, v] : glowing) {
			if (auto segment = segmentOf(u, v)) {
				motion::addDashes(shapes, segment->first, segment->second, 0.f, px(8.f), px(12.f), offset,
				                  px(2.f), theme::ink(200));
			}
		}
	}
	// The edge being drawn with the right mouse button or the Add edge tool
	int drawnFrom = edgeFrom_ != -1 ? edgeFrom_ : draft_.from();
	if (drawnFrom != -1) {
		addLine(shapes, positionOf(drawnFrom, area), mouse_, px(2.f), theme::ink(140));
	}
	// A particle runs along the edge the step considers (reached through, or marked)
	if (moving && motion_.forward()) {
		int from = -1;
		int to = -1;
		if (moving->type == EventType::Reach && moving->b >= 0) {
			from = moving->b;
			to = moving->a;
		} else if ((moving->type == EventType::EdgeMark || moving->type == EventType::EdgeLabel) &&
		           moving->a >= 0 && static_cast<std::size_t>(moving->a) < m) {
			from = graph_.edges()[static_cast<size_t>(moving->a)].from;
			to = graph_.edges()[static_cast<size_t>(moving->a)].to;
			// Flow pushed back runs against the edge; setting the first flow (0) moves nothing
			if (moving->type == EventType::EdgeLabel && moving->old == NO_LABEL) {
				from = to = -1;
			} else if (moving->type == EventType::EdgeLabel && moving->value < moving->old) {
				std::swap(from, to);
			}
		}
		if (from >= 0 && to >= 0 && from < n && to < n) {
			if (auto segment = segmentOf(from, to)) {
				float t = motion::easeInOut(static_cast<float>(motion_.progress()));
				sf::Vector2f at = segment->first + (segment->second - segment->first) * t;
				sf::Color color = theme::FRONTIER;
				if (moving->type == EventType::EdgeMark) {
					color = edgeMarkColor(static_cast<EdgeMark>(moving->value));
				} else if (moving->type == EventType::EdgeLabel) {
					color = theme::WRITE;
				}
				motion::addDisc(shapes, at, px(15.f), motion::faded(color, 0.3f), 20);
				motion::addDisc(shapes, at, px(7.f), theme::ink(255), 16);
				motion::addDisc(shapes, at, px(4.5f), color, 12);
			}
		}
	}
	target.draw(shapes);

	// Nodes: a node whose colour changed pops and sends out a ring
	sf::VertexArray rings(sf::PrimitiveType::Triangles);
	for (int v = 0; v < n; v++) {
		auto i = static_cast<std::size_t>(v);
		double t = fadeT(nodeFadeStart_[i]);
		if (t < 1.0 && nodeFadeFrom_[i].a > 0) {
			auto tf = static_cast<float>(std::max(0.0, t));
			motion::addRing(rings, positionOf(v, area), nodeRadius() + px(4.f) + px(16.f) * tf, px(3.f),
			                motion::faded(nodeColor[i], 0.7f * (1.f - tf)));
		}
	}
	target.draw(rings);
	for (int v = 0; v < n; v++) {
		auto i = static_cast<std::size_t>(v);
		sf::Vector2f p = positionOf(v, area);
		sf::Color fill = shownColor(nodeFadeFrom_[i], nodeFadeStart_[i], nodeColor[i]);
		int group = state.group[i];
		float radius = nodeRadius();
		if (double t = fadeT(nodeFadeStart_[i]); t < 1.0 && nodeFadeFrom_[i].a > 0) {
			radius *=
			    1.f + 0.18f * std::sin(std::numbers::pi_v<float> * static_cast<float>(std::max(0.0, t)));
		}
		sf::CircleShape circle(radius);
		circle.setOrigin({radius, radius});
		circle.setPosition(p);
		circle.setFillColor(fill);
		bool isCurrent = current &&
		                 (current->type == EventType::Reach || current->type == EventType::Mark ||
		                  current->type == EventType::NodeLabel || current->type == EventType::NodeGroup ||
		                  current->type == EventType::Call || current->type == EventType::Return) &&
		                 current->a == v;
		// The node of the call stack row under the mouse
		bool hoveredCall = hoveredFrame_ >= 0 && static_cast<size_t>(hoveredFrame_) < state.frames.size() &&
		                   state.frames[static_cast<size_t>(hoveredFrame_)].args[0] == v;
		// A matrix update: the row (from) and column (to) nodes
		isCurrent |= current && current->type == EventType::MatrixSet && (current->a == v || current->b == v);
		bool flow = entry().graph && entry().graph->kind == GraphKind::Directed &&
		            entry().graph->family == "Flow and matching"; // the source and the sink
		bool endpoint = entry().path || flow || (entry().graph && entry().graph->id == "prim");
		if (hoveredCall) {
			circle.setOutlineColor(theme::CALL_HOVER);
			circle.setOutlineThickness(px(5.f));
		} else if (isCurrent) {
			circle.setOutlineColor(theme::CURRENT);
			circle.setOutlineThickness(px(4.f));
		} else if (std::ranges::find(query, v) != query.end()) {
			circle.setOutlineColor(theme::PATH);
			circle.setOutlineThickness(px(3.5f));
		} else if (endpoint && v == graph_.start()) {
			circle.setOutlineColor(theme::START);
			circle.setOutlineThickness(px(3.5f));
		} else if ((entry().path || flow) && v == graph_.goal()) {
			circle.setOutlineColor(theme::GOAL);
			circle.setOutlineThickness(px(3.5f));
		} else if (v == hoverNode_ || v == drawnFrom) {
			circle.setOutlineColor(theme::ink(150));
			circle.setOutlineThickness(px(2.f));
		}
		target.draw(circle);
		// With patterns on: the mark's pattern inside the node (not for group colours, which are no marks)
		NodeMark mark = state.marks[i];
		bool grouped =
		    group >= 0 && (mark == NodeMark::Unseen || mark == NodeMark::Visited || mark == NodeMark::Path);
		if (!grouped && theme::patterns()) {
			sf::VertexArray pattern(sf::PrimitiveType::Triangles);
			patterns::addCircle(pattern, p, radius, nodeFill(mark, -1), fill);
			target.draw(pattern);
		}
		// A node with a group on the path (a bipartite check's odd cycle, D* Lite's walk): the fill
		// shows the group, this ring the path
		if (group >= 0 && state.marks[i] == NodeMark::Path) {
			sf::VertexArray ring(sf::PrimitiveType::Triangles);
			motion::addRing(ring, p, radius + px(6.f), px(3.f), theme::PATH);
			target.draw(ring);
		}
		// The node of the current step pulses
		if (isCurrent && !hoveredCall && lively) {
			// 0..1, resting at 1
			float pulse = 1.f - live * static_cast<float>(0.5 - 0.5 * std::sin(liveTime / 0.13));
			sf::VertexArray ring(sf::PrimitiveType::Triangles);
			motion::addRing(ring, p, radius + px(9.f) + px(3.f) * (1.f - pulse), px(2.f),
			                motion::faded(theme::CURRENT, 0.5f + 0.5f * pulse));
			target.draw(ring);
		}
		caption::label({p.x, p.y}, Graph::nodeName(v), toU32(theme::textOn(fill)), fontSize * 1.05f, false);
		if (showValues_) {
			std::string values = nodeValues(v);
			if (!values.empty()) {
				caption::label({p.x, p.y + nodeRadius() + px(11.f)}, values, toU32(theme::TEXT),
				               fontSize * 0.85f);
			}
		}
	}
	for (const WeightLabel& label : weightLabels) {
		caption::label(label.at, label.text, label.color, fontSize * 0.85f);
	}
	labels->PopClipRect();
	target.setView(previousView);
}
