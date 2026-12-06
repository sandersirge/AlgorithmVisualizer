// The graph tab's drawing: edges, nodes and their labels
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
		                  current->type == EventType::NodeLabel || current->type == EventType::NodeGroup ||
		                  current->type == EventType::Call || current->type == EventType::Return) &&
		                 current->a == v;
		// The node of the call stack row under the mouse
		bool hoveredCall = hoveredFrame_ >= 0 && static_cast<size_t>(hoveredFrame_) < state.frames.size() &&
		                   state.frames[static_cast<size_t>(hoveredFrame_)].args[0] == v;
		// A matrix update: the row (from) and column (to) nodes
		isCurrent |= current && current->type == EventType::MatrixSet && (current->a == v || current->b == v);
		bool endpoint = entry().path || (entry().graph && entry().graph->id == "prim");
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
