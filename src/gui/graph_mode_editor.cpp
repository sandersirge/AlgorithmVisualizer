// The graph tab's editor: hit testing, mouse editing and the menus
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
#include <utility>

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
		if (dragNode_ != -1 || edgeFrom_ != -1 || rightPress_.active() ||
		    (draft_.active() && !draft_.waiting())) {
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
				openMenu(mouse, -1, *edge);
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
			if (area.contains(mouse)) {
				rightPress(mouse, area);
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
		if (rightPress_.active() && rightPress_.far(mouse.x, mouse.y, px(context_menu::SLOP))) {
			rightPress_.cancel(); // a drag: an edge, or nothing
		}
	} else if (const auto* released = event.getIf<sf::Event::MouseButtonReleased>()) {
		if (released->button == sf::Mouse::Button::Left && dragNode_ != -1) {
			if (dragged_) {
				restartRun(); // positions change the A* heuristic
			} else {
				openMenu(mouse, dragNode_, -1); // a click: the node's menu, as a click on an edge
			}
			dragNode_ = -1;
		} else if (released->button == sf::Mouse::Button::Left && draft_.active()) {
			int from = draft_.from();
			if (int to = draft_.release(nodeAt(mouse, area).value_or(-1)); to >= 0) {
				draft_.cancel();
				connect(from, to);
			}
		} else if (released->button == sf::Mouse::Button::Right) {
			auto node = nodeAt(mouse, area);
			int from = std::exchange(edgeFrom_, -1);
			if (rightPress_.up()) {
				openMenu(mouse, from, from >= 0 ? -1 : edgeAt(mouse, area).value_or(-1));
			} else if (from >= 0 && node && *node != from) {
				connect(from, *node);
			}
		}
	} else if (event.is<sf::Event::FocusLost>()) {
		// The release may never come: end what the mouse was doing
		if (dragNode_ != -1 && dragged_) {
			restartRun();
		}
		dragNode_ = edgeFrom_ = -1;
		draft_.cancel();
		rightPress_.cancel();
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

void GraphMode::rightPress(sf::Vector2f point, sf::FloatRect area) {
	draft_.cancel();
	rightPress_.down(point.x, point.y);
	edgeFrom_ = nodeAt(point, area).value_or(-1);
}

void GraphMode::openMenu(sf::Vector2f point, int node, int edge, bool byKey) {
	using context_menu::Target;
	menuNode_ = node;
	menuEdge_ = node >= 0 ? -1 : edge;
	menuAt_ = toGraph(point, lastArea_);
	menu_.open(node >= 0 ? Target::Node : edge >= 0 ? Target::Edge : Target::Empty, point, byKey);
}

context_menu::State GraphMode::menuState() const {
	context_menu::State state;
	state.isStart = menuNode_ >= 0 && menuNode_ == graph_.start();
	state.isGoal = menuNode_ >= 0 && menuNode_ == graph_.goal();
	state.canUndo = toolbarLook("undo").enabled;
	state.canRedo = toolbarLook("redo").enabled;
	state.directed = graph_.directed();
	state.inside = menuAt_.x >= 0.f && menuAt_.x <= 1.f && menuAt_.y >= 0.f && menuAt_.y <= 1.f;
	state.full = graph_.nodeCount() >= Graph::MAX_NODES;
	state.nodes = graph_.nodeCount();
	return state;
}

void GraphMode::menuAction(std::string_view id, int value) {
	if (!context_menu::enabled(id, menuState())) {
		return;
	}
	if (id == "undo" || id == "redo" || id == "layout" || id == "fit") {
		toolbarAction(id);
	} else if (id == "add_node") {
		graph_.addNode(menuAt_.x, menuAt_.y);
		restartRun();
	} else if (id == "delete_node" || id == "delete_edge") {
		(void)removeAt(menuNode_, menuEdge_);
	} else if (menuNode_ >= 0 && menuNode_ < graph_.nodeCount()) {
		if (id == "edge") {
			// As the Add edge tool with this node clicked: the next click ends the edge
			toolbarAction("edge");
			draft_.press(menuNode_);
			(void)draft_.release(menuNode_);
		} else if (id == "start" || id == "goal") {
			if (id == "start") {
				graph_.setStart(menuNode_);
			} else {
				graph_.setGoal(menuNode_);
			}
			restartRun();
		}
	} else if (menuEdge_ >= 0 && menuEdge_ < graph_.edgeCount()) {
		if (id == "weight") {
			graph_.setWeight(menuEdge_, std::clamp(value, -99, 999));
			restartRun();
		} else if (id == "reverse") {
			GraphEdge e = graph_.edges()[static_cast<size_t>(menuEdge_)];
			graph_.removeEdge(menuEdge_);
			forgetPointers(); // the edges after the removed one moved down
			graph_.addEdge(e.to, e.from, e.weight);
			restartRun();
		}
	}
}

void GraphMode::drawMenu() {
	if (!menuOption_.empty()) {
		std::string text = std::exchange(menuOption_, {});
		std::size_t dash = text.find('-');
		int from = text == "empty" ? -1 : Graph::nodeIndex(text.substr(0, dash));
		int to = dash == std::string::npos ? -1 : Graph::nodeIndex(text.substr(dash + 1));
		sf::Vector2f at = graphArea(lastArea_).getCenter();
		if (from >= 0) {
			at = positionOf(from, lastArea_);
		}
		if (to >= 0) {
			at = (at + positionOf(to, lastArea_)) / 2.f;
		}
		openMenu(at, to >= 0 ? -1 : from, to >= 0 ? graph_.findEdge(from, to) : -1);
	}
	using context_menu::Target;
	std::string name;
	long long weight = 0;
	if (menu_.target() == Target::Node) {
		if (menuNode_ >= 0 && menuNode_ < graph_.nodeCount()) {
			name = Graph::nodeName(menuNode_);
		} else {
			menu_.close(); // the node is gone (undo, generate)
		}
	} else if (menu_.target() == Target::Edge) {
		if (menuEdge_ >= 0 && menuEdge_ < graph_.edgeCount()) {
			const GraphEdge& e = graph_.edges()[static_cast<size_t>(menuEdge_)];
			name = std::format("{} {} {}", Graph::nodeName(e.from), graph_.directed() ? "→" : "–",
			                   Graph::nodeName(e.to));
			weight = e.weight;
		} else {
			menu_.close();
		}
	}
	if (auto pick = menu_.draw(menuState(), name, weight)) {
		menuAction(pick->id, pick->value);
	}
	// A right press beside the open menu closed it; it also begins the next click or edge
	if (auto at = menu_.takePressBeside(); at && lastArea_.contains(*at)) {
		rightPress(*at, lastArea_);
		if (!sf::Mouse::isButtonPressed(sf::Mouse::Button::Right)) {
			mouseEvent(sf::Event::MouseButtonReleased{sf::Mouse::Button::Right, sf::Vector2i(*at)}, *at,
			           lastArea_);
		}
	}
}
