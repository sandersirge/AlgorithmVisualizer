// The graph tab's editor: hit testing, mouse editing and the node and edge popups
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

sf::FloatRect GraphMode::graphArea(sf::FloatRect area) {
	float m = margin();
	return {{area.position.x + m, area.position.y + caption::height() + m / 2.f},
	        {area.size.x - 2 * m, area.size.y - caption::height() - 1.5f * m}};
}

sf::Vector2f GraphMode::positionOf(int node, sf::FloatRect area) const {
	sf::FloatRect box = graphArea(area);
	auto i = static_cast<size_t>(node);
	sf::Vector2f n{graph_.nodes()[i].x, graph_.nodes()[i].y};
	if (layoutFrom_.size() == graph_.nodes().size()) {
		auto t = static_cast<float>(std::clamp((clock_ - layoutStart_) / LAYOUT_SECONDS, 0.0, 1.0));
		t = t * t * (3.f - 2.f * t); // ease in and out
		n = sf::Vector2f{layoutFrom_[i].x, layoutFrom_[i].y} * (1.f - t) + n * t;
	}
	sf::Vector2f centre = box.getCenter();
	return {centre.x + (n.x - 0.5f) * box.size.x * zoom_ + pan_.x,
	        centre.y + (n.y - 0.5f) * box.size.y * zoom_ + pan_.y};
}

sf::Vector2f GraphMode::toGraph(sf::Vector2f point, sf::FloatRect area) const {
	sf::FloatRect box = graphArea(area);
	sf::Vector2f centre = box.getCenter();
	return {(point.x - centre.x - pan_.x) / (box.size.x * zoom_) + 0.5f,
	        (point.y - centre.y - pan_.y) / (box.size.y * zoom_) + 0.5f};
}

void GraphMode::zoomAt(sf::Vector2f point, float factor, sf::FloatRect area) {
	sf::Vector2f at = toGraph(point, area);
	zoom_ = std::clamp(zoom_ * factor, MIN_ZOOM, MAX_ZOOM);
	// The point under the mouse stays where it is
	sf::FloatRect box = graphArea(area);
	sf::Vector2f centre = box.getCenter();
	pan_ = {point.x - centre.x - (at.x - 0.5f) * box.size.x * zoom_,
	        point.y - centre.y - (at.y - 0.5f) * box.size.y * zoom_};
}

void GraphMode::fitView() {
	zoom_ = 1.f;
	pan_ = {};
	if (graph_.nodeCount() == 0) {
		return;
	}
	sf::FloatRect box = graphArea(lastArea_);
	float minX = 1.f;
	float maxX = 0.f;
	float minY = 1.f;
	float maxY = 0.f;
	for (const GraphNode& n : graph_.nodes()) {
		minX = std::min(minX, n.x);
		maxX = std::max(maxX, n.x);
		minY = std::min(minY, n.y);
		maxY = std::max(maxY, n.y);
	}
	// Room for the node circles: their radius in the unit square
	float padX = nodeRadius() / std::max(1.f, box.size.x);
	float padY = nodeRadius() / std::max(1.f, box.size.y);
	zoom_ = std::clamp(std::min(1.f / (maxX - minX + 2 * padX), 1.f / (maxY - minY + 2 * padY)), MIN_ZOOM,
	                   MAX_ZOOM);
	// The middle of the nodes in the middle of the view
	pan_ = {-((minX + maxX) / 2.f - 0.5f) * box.size.x * zoom_,
	        -((minY + maxY) / 2.f - 0.5f) * box.size.y * zoom_};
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
	if (const auto* wheel = event.getIf<sf::Event::MouseWheelScrolled>()) {
		if (wheel->wheel == sf::Mouse::Wheel::Vertical && area.contains(mouse)) {
			zoomAt(mouse, std::pow(1.15f, wheel->delta), area);
		}
		return;
	}
	if (const auto* pressed = event.getIf<sf::Event::MouseButtonPressed>();
	    pressed && pressed->button == sf::Mouse::Button::Middle) {
		panning_ = true;
		panFrom_ = mouse - pan_;
		return;
	}
	if (const auto* released = event.getIf<sf::Event::MouseButtonReleased>();
	    released && released->button == sf::Mouse::Button::Middle) {
		panning_ = false;
		return;
	}
	if (panning_ && event.is<sf::Event::MouseMoved>()) {
		pan_ = mouse - panFrom_;
	}
	if (const auto* pressed = event.getIf<sf::Event::MouseButtonPressed>()) {
		if (dragNode_ != -1 || edgeFrom_ != -1 || (draft_.active() && !draft_.waiting())) {
			return; // one thing at a time
		}
		auto node = nodeAt(mouse, area);
		if (pressed->button == sf::Mouse::Button::Left) {
			auto edge = node ? std::nullopt : edgeAt(mouse, area);
			sf::Vector2f at = toGraph(mouse, area);
			bool inside =
			    graphArea(area).contains(mouse) && at.x >= 0.f && at.x <= 1.f && at.y >= 0.f && at.y <= 1.f;
			using toolbar::Press;
			switch (toolbar::pressAction(tool_, node.has_value(), edge.has_value(), inside)) {
			case Press::DragNode:
				dragNode_ = *node;
				dragged_ = false;
				break;
			case Press::EditEdge:
				popupEdge_ = *edge;
				openEdgePopup_ = true;
				break;
			case Press::AddNode:
				graph_.addNode(at.x, at.y);
				restartRun();
				break;
			case Press::DraftEdge:
				draft_.press(node.value_or(-1));
				break;
			case Press::DeleteNode:
			case Press::DeleteEdge:
				(void)removeAt(node.value_or(-1), edge.value_or(-1));
				break;
			case Press::SetStart:
				graph_.setStart(*node);
				restartRun();
				break;
			case Press::SetGoal:
				graph_.setGoal(*node);
				restartRun();
				break;
			case Press::None:
				break;
			}
		} else if (pressed->button == sf::Mouse::Button::Right) {
			draft_.cancel();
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
			sf::Vector2f at = toGraph(mouse, area);
			graph_.moveNode(dragNode_, at.x, at.y);
			dragged_ = true;
		}
	} else if (const auto* released = event.getIf<sf::Event::MouseButtonReleased>()) {
		if (released->button == sf::Mouse::Button::Left && dragNode_ != -1) {
			if (dragged_) {
				restartRun(); // positions change the A* heuristic
			} else {
				popupNode_ = dragNode_; // a click: the node's menu, as a click on an edge
				openNodePopup_ = true;
			}
			dragNode_ = -1;
		} else if (released->button == sf::Mouse::Button::Left && draft_.active()) {
			int from = draft_.from();
			if (int to = draft_.release(nodeAt(mouse, area).value_or(-1)); to >= 0) {
				draft_.cancel();
				connect(from, to);
			}
		} else if (released->button == sf::Mouse::Button::Right && edgeFrom_ != -1) {
			auto node = nodeAt(mouse, area);
			if (node && *node != edgeFrom_) {
				connect(edgeFrom_, *node);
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
		draft_.cancel();
		panning_ = false;
	}
}

void GraphMode::connect(int from, int to) {
	long long weight = std::max<long long>(1, std::llround(graph_.length(from, to) / 4.0));
	graph_.addEdge(from, to, weight);
	restartRun();
}

bool GraphMode::removeAt(int node, int edge) {
	if (node >= 0 && node < graph_.nodeCount()) {
		graph_.removeNode(node);
	} else if (edge >= 0 && edge < graph_.edgeCount()) {
		graph_.removeEdge(edge);
	} else {
		return false;
	}
	forgetPointers();
	restartRun();
	return true;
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
			ui::hint("Node %s", Graph::nodeName(popupNode_).c_str());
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
			ui::hint("Edge %s%s%s", Graph::nodeName(e.from).c_str(), graph_.directed() ? " -> " : " - ",
			         Graph::nodeName(e.to).c_str());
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
