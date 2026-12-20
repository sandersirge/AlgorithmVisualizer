// The data structures tab's drawing: trees (search trees, the heap, the union-find forest) laid out
// by depth and in-order position, arrays as rows of cells, hash buckets as rows of chains. Nodes
// glide to their new places when a step moves them (rotations, rehashing, path compression).
#include "gui/structures_mode.hpp"

#include "gui/motion.hpp"
#include "gui/patterns.hpp"
#include "gui/scale.hpp"
#include "gui/theme.hpp"

#include <SFML/Graphics/CircleShape.hpp>
#include <SFML/Graphics/RenderTarget.hpp>
#include <SFML/Graphics/VertexArray.hpp>
#include <imgui.h>

#include <algorithm>
#include <cmath>
#include <format>
#include <map>
#include <set>

using scale::px;

namespace {

// Colours of the active theme (labels on nodes and cells use theme::textOn of their fill)
const sf::Color& NODE = theme::active.node;
const sf::Color& EDGE = theme::active.edge;
const sf::Color& RED_NODE = theme::active.redNode;
const sf::Color& BLACK_NODE = theme::active.blackNode;
const sf::Color& CELL = theme::active.cellOpen;
const sf::Color& MUTED = theme::active.muted;

// How far (unscaled) the halo around the node being worked on reaches out of the node
constexpr float HALO = 8.f;

ImU32 u32(sf::Color color) {
	return IM_COL32(color.r, color.g, color.b, color.a);
}

sf::Vector2f lerp(sf::Vector2f a, sf::Vector2f b, float t) {
	return a + (b - a) * t;
}

sf::Color markColour(StructMarkKind mark) {
	switch (mark) {
	case StructMarkKind::Path:
		return theme::COMPARE;
	case StructMarkKind::Found:
		return theme::SORTED;
	case StructMarkKind::Focus:
		return theme::FRONTIER;
	case StructMarkKind::Pivot:
		return theme::PIVOT;
	default:
		return sf::Color::Transparent;
	}
}

// The node (b < 0) or cell of array `array` that an event works on, -1 = none
int targetNode(const Event* e) {
	if (!e) {
		return -1;
	}
	switch (e->type) {
	case EventType::StructCompare:
	case EventType::StructMark:
		return e->b < 0 ? e->a : -1;
	case EventType::StructNew:
	case EventType::StructInfo:
	case EventType::StructKey:
	case EventType::StructLink:
		return e->a;
	default:
		return -1;
	}
}

int targetCell(const Event* e, int array) {
	if (!e || e->b != array) {
		return -1;
	}
	bool cellEvent = e->type == EventType::StructCell || e->type == EventType::StructCompare ||
	                 e->type == EventType::StructMark;
	return cellEvent ? e->a : -1;
}

struct Placed {
	sf::Vector2f at;
	float radius = 0;
};

// Where each tree item (node id or cell index) goes for a state, in the area
std::map<int, Placed> treePositions(const StructureState& s, StructureKind kind, sf::FloatRect area) {
	std::vector<TreeSpot> spots = kind == StructureKind::Heap        ? heapLayout(s)
	                              : kind == StructureKind::UnionFind ? forestLayout(s)
	                                                                 : binaryTreeLayout(s);
	std::map<int, Placed> placed;
	if (spots.empty()) {
		return placed;
	}
	double width = 1;
	int depth = 1;
	for (const TreeSpot& spot : spots) {
		width = std::max(width, spot.x + 1);
		depth = std::max(depth, spot.depth + 1);
	}
	float slot = area.size.x / static_cast<float>(width);
	float level = std::min(area.size.y / static_cast<float>(depth), px(78.f));
	float radius = std::clamp(std::min(slot, level) * 0.42f, px(8.f), px(19.f));
	for (const TreeSpot& spot : spots) {
		placed[spot.id] = {{area.position.x + (static_cast<float>(spot.x) + 0.5f) * slot,
		                    area.position.y + (static_cast<float>(spot.depth) + 0.5f) * level},
		                   radius};
	}
	return placed;
}

// Chained nodes: one row per bucket, the bucket's box at the left
std::map<int, Placed> chainPositions(const StructureState& s, sf::FloatRect area, float& rowHeight,
                                     float& boxWidth) {
	int m = std::max(1, s.arraySize(0));
	rowHeight = std::min(area.size.y / static_cast<float>(m), px(46.f));
	boxWidth = px(58.f);
	float radius = std::clamp(rowHeight * 0.4f, px(7.f), px(17.f));
	float spacing = std::max(radius * 3.2f, px(30.f));
	std::map<int, Placed> placed;
	for (int b = 0; b < s.arraySize(0); b++) {
		float y = area.position.y + (static_cast<float>(b) + 0.5f) * rowHeight;
		int k = 0;
		std::set<long long> seen;
		for (long long x = s.cell(0, b); x >= 0 && seen.insert(x).second;
		     x = s.node(static_cast<int>(x)).link[0]) {
			placed[static_cast<int>(x)] = {
			    {area.position.x + boxWidth + spacing * (static_cast<float>(k) + 0.75f), y}, radius};
			k++;
		}
	}
	// Nodes taken out of the table during a rehash wait in a column at the right
	int waiting = 0;
	for (std::size_t id = 0; id < s.nodes.size(); id++) {
		if (s.nodes[id].alive && !placed.contains(static_cast<int>(id))) {
			placed[static_cast<int>(id)] = {
			    {area.position.x + area.size.x - radius * 1.5f,
			     area.position.y + radius * 1.5f + static_cast<float>(waiting) * radius * 2.6f},
			    radius};
			waiting++;
		}
	}
	return placed;
}

// Positions for an animated step: before and after, gliding; items only on one side fade
struct Blend {
	sf::Vector2f at;
	float radius;
	float alpha;
};

std::map<int, Blend> blend(const std::map<int, Placed>& now, const std::map<int, Placed>* before, float t) {
	std::map<int, Blend> result;
	for (const auto& [id, p] : now) {
		if (before && before->contains(id)) {
			const Placed& b = before->at(id);
			result[id] = {lerp(b.at, p.at, t), b.radius + (p.radius - b.radius) * t, 1.f};
		} else {
			result[id] = {p.at, p.radius * (before ? motion::easeOut(t) : 1.f), before ? t : 1.f};
		}
	}
	if (before) {
		for (const auto& [id, b] : *before) {
			if (!now.contains(id)) {
				result[id] = {b.at, b.radius, 1.f - t};
			}
		}
	}
	return result;
}

void drawDisc(sf::RenderTarget& target, sf::Vector2f at, float radius, sf::Color fill, sf::Color ring,
              float ringWidth) {
	sf::CircleShape circle(radius, 32);
	circle.setOrigin({radius, radius});
	circle.setPosition(at);
	circle.setFillColor(fill);
	circle.setOutlineColor(ring);
	circle.setOutlineThickness(ringWidth);
	target.draw(circle);
	// With patterns on, the ring's mark also shows as its pattern inside the node (else the fill's: a
	// red node of a red-black tree)
	if (theme::patterns()) {
		sf::VertexArray pattern(sf::PrimitiveType::Triangles);
		sf::Color mark = theme::patternOf(ring) != theme::Pattern::None ? ring : fill;
		patterns::addCircle(pattern, at, radius, mark, fill);
		target.draw(pattern);
	}
}

// Black or white text on a fill, with the fill's alpha
ImU32 labelOn(sf::Color fill) {
	sf::Color ink = theme::textOn(fill);
	return IM_COL32(ink.r, ink.g, ink.b, fill.a);
}

} // namespace

void StructuresMode::draw(sf::RenderTarget& target, sf::FloatRect area) {
	target_ = &target;
	caption::draw(area, captionFor(player_.current()));
	area.position.y += caption::height();
	area.size.y -= caption::height();
	float margin = px(24.f);
	area = {{area.position.x + margin, area.position.y + px(6.f)},
	        {area.size.x - 2 * margin, area.size.y - margin - px(6.f)}};
	if (area.size.x <= 0 || area.size.y <= 0) {
		return;
	}
	syncMotion();
	const Event* moving = animatedEvent();
	float t = moving ? motion::easeInOut(static_cast<float>(motion_.progress())) : 1.f;
	StructureState before;
	if (moving) {
		before = player_.state();
		if (motion_.forward()) {
			undo(before, *moving);
		} else {
			apply(before, *moving);
		}
	}
	const StructureState* other = moving ? &before : nullptr;
	switch (kind()) {
	case StructureKind::Heap: {
		float split = area.size.y * 0.66f;
		drawTree({area.position, {area.size.x, split - px(10.f)}}, other, t);
		drawCells({{area.position.x, area.position.y + split}, {area.size.x, area.size.y - split}}, 0, "a",
		          t);
		break;
	}
	case StructureKind::UnionFind: {
		float split = area.size.y * 0.58f;
		float rest = area.size.y - split;
		drawTree({area.position, {area.size.x, split - px(10.f)}}, other, t);
		drawCells({{area.position.x, area.position.y + split}, {area.size.x, rest / 2.f}}, 0, "parent", t);
		drawCells({{area.position.x, area.position.y + split + rest / 2.f}, {area.size.x, rest / 2.f}}, 1,
		          "rank", t);
		break;
	}
	case StructureKind::HashChaining:
		drawChains(area, other, t);
		break;
	case StructureKind::HashProbing:
		drawSlots(area);
		break;
	default:
		drawTree(area, other, t);
		break;
	}
	target_ = nullptr;
}

void StructuresMode::drawTree(sf::FloatRect area, const StructureState* before, float t) {
	sf::RenderTarget& target = *target_;
	const StructureState& s = player_.state();
	const Event* current = player_.current();
	bool heap = kind() == StructureKind::Heap;
	bool sets = kind() == StructureKind::UnionFind;
	std::map<int, Placed> now = treePositions(s, kind(), area);
	std::map<int, Placed> then;
	if (before) {
		then = treePositions(*before, kind(), area);
	}
	std::map<int, Blend> items = blend(now, before ? &then : nullptr, t);
	if (items.empty()) {
		caption::label({area.position.x + area.size.x / 2.f, area.position.y + area.size.y / 2.f},
		               sets ? "No sets yet" : "Empty", u32(MUTED), ImGui::GetFontSize(), false);
		return;
	}
	// The parent of an item in a state (-1 = none); the edges of both states fade like their ends
	auto parentIn = [&](const StructureState& state, int id) -> int {
		if (heap) {
			return id == 0 ? -1 : (id - 1) / 2;
		}
		if (sets) {
			auto p = static_cast<int>(state.cell(0, id));
			return p == id ? -1 : p;
		}
		// Follow the child links (the parent link may lag behind in the middle of a rotation)
		for (std::size_t p = 0; p < state.nodes.size(); p++) {
			const StructNode& node = state.nodes[p];
			if (node.alive && (node.link[0] == id || node.link[1] == id)) {
				return static_cast<int>(p);
			}
		}
		return -1;
	};
	sf::VertexArray lines(sf::PrimitiveType::Triangles);
	for (const auto& [id, item] : items) {
		bool inNow = now.contains(id);
		const StructureState& state = inNow ? s : *before;
		int p = parentIn(state, id);
		if (p < 0 || !items.contains(p)) {
			continue;
		}
		sf::Color colour = motion::faded(EDGE, std::min(item.alpha, items.at(p).alpha));
		motion::addLine(lines, items.at(p).at, item.at, px(2.5f), colour);
	}
	target.draw(lines);

	float font = ImGui::GetFontSize();
	// A heap step that copies a key from another cell: the key travels from there
	int travelling = -1;
	sf::Vector2f travelFrom;
	if (heap && before && motion_.forward() && current && current->type == EventType::StructCell &&
	    current->c >= 0 && items.contains(current->c) && items.contains(current->a)) {
		travelling = current->a;
		travelFrom = items.at(current->c).at;
	}
	for (const auto& [id, item] : items) {
		bool inNow = now.contains(id);
		const StructureState& state = inNow ? s : *before;
		sf::Color fill = NODE;
		StructMarkKind mark = StructMarkKind::None;
		long long key = 0;
		if (heap) {
			mark = state.cellMarkOf(0, id);
			key = state.cell(0, id);
		} else if (sets) {
			mark = state.cellMarkOf(0, id);
			key = id;
		} else {
			const StructNode& node = state.node(id);
			mark = state.markOf(id);
			key = node.key;
			if (kind() == StructureKind::RedBlack) {
				fill = node.colour == RED ? RED_NODE : BLACK_NODE;
			}
		}
		if (mark == StructMarkKind::Found && kind() != StructureKind::RedBlack) {
			fill = motion::mix(fill, theme::SORTED, 0.75f);
		}
		bool isCurrent = inNow && ((heap || sets) ? targetCell(current, 0) == id : targetNode(current) == id);
		sf::Color ring = markColour(mark);
		float ringWidth = mark == StructMarkKind::None ? 0.f : px(3.f);
		if (isCurrent && current->type == EventType::StructCell) {
			fill = motion::mix(fill, theme::WRITE, 0.6f);
		}
		if (isCurrent && ring == sf::Color::Transparent) {
			ring = theme::CURRENT;
			ringWidth = px(2.5f);
		}
		drawDisc(target, item.at, item.radius, motion::faded(fill, item.alpha),
		         motion::faded(ring, item.alpha), ringWidth);
		if (isCurrent) {
			sf::VertexArray halo(sf::PrimitiveType::Triangles);
			motion::addRing(halo, item.at, item.radius + px(HALO - 1.f), px(2.f),
			                motion::faded(theme::CURRENT, 0.45f));
			target.draw(halo);
		}
		sf::Vector2f textAt = id == travelling ? lerp(travelFrom, item.at, t) : item.at;
		caption::label({textAt.x, textAt.y}, std::to_string(key), labelOn(motion::faded(fill, item.alpha)),
		               font * (item.radius < px(13.f) ? 0.8f : 1.f), false);
		// Under the node: the AVL height and balance, the heap index; above a root: its union-find rank
		std::string below;
		bool unbalanced = false;
		if (kind() == StructureKind::Avl) {
			const StructNode& node = state.node(id);
			auto height = [&](int child) { return child < 0 ? 0 : state.node(child).height; };
			int balance = height(node.link[0]) - height(node.link[1]);
			unbalanced = std::abs(balance) > 1;
			below = std::format("h{} {}{}", node.height, balance > 0 ? "+" : "", balance);
		} else if (heap) {
			below = std::format("[{}]", id);
		} else if (sets && state.cell(0, id) == id && state.cell(1, id) > 0) {
			below = std::format("rank {}", state.cell(1, id));
		}
		if (!below.empty()) {
			// Above a root there are no edges and no neighbours. Clear of the halo around the node being
			// worked on (always, so labels do not jump).
			float size = font * 0.72f;
			float clear = item.radius + px(HALO + 1.f) + size / 2.f;
			sf::Vector2f at{item.at.x, item.at.y + (sets ? -clear : clear)};
			caption::label({at.x, at.y}, below,
			               u32(motion::faded(unbalanced ? theme::SWAP : MUTED, item.alpha)), size, false);
		}
	}
}

void StructuresMode::drawCells(sf::FloatRect area, int array, const char* title, float t) {
	sf::RenderTarget& target = *target_;
	const StructureState& s = player_.state();
	const Event* current = player_.current();
	int n = s.arraySize(array);
	float font = ImGui::GetFontSize();
	float titleWidth = px(54.f);
	caption::label({area.position.x + titleWidth / 2.f, area.position.y + px(20.f)}, title, u32(MUTED),
	               font * 0.85f, false);
	if (n == 0) {
		return;
	}
	float width = area.size.x - titleWidth;
	float size = std::clamp(width / static_cast<float>(n), px(22.f), px(46.f));
	int perRow = std::max(1, static_cast<int>(width / size));
	std::vector<sf::Vector2f> centers(static_cast<size_t>(n));
	std::vector<sf::Color> fills(static_cast<size_t>(n));
	sf::VertexArray boxes(sf::PrimitiveType::Triangles);
	for (int i = 0; i < n; i++) {
		int row = i / perRow;
		int column = i % perRow;
		sf::Vector2f corner{area.position.x + titleWidth + static_cast<float>(column) * size,
		                    area.position.y + static_cast<float>(row) * (size + px(16.f))};
		centers[static_cast<size_t>(i)] = corner + sf::Vector2f{size / 2.f, size / 2.f};
		sf::Color fill = CELL;
		StructMarkKind mark = s.cellMarkOf(array, i);
		if (mark == StructMarkKind::Found) {
			fill = motion::mix(fill, theme::SORTED, 0.7f);
		}
		bool isCurrent = targetCell(current, array) == i;
		if (isCurrent && current->type == EventType::StructCell) {
			fill = motion::mix(fill, theme::WRITE, 0.7f);
		}
		sf::FloatRect inner{corner + sf::Vector2f{px(1.f), px(1.f)}, {size - px(2.f), size - px(2.f)}};
		motion::addRect(boxes, inner, fill);
		fills[static_cast<size_t>(i)] = fill;
		bool written = isCurrent && current->type == EventType::StructCell;
		patterns::addRect(boxes, inner, written ? theme::WRITE : markColour(mark), fill);
		sf::Color frame = markColour(mark);
		if (isCurrent && frame == sf::Color::Transparent) {
			frame = theme::CURRENT;
		}
		if (frame != sf::Color::Transparent) {
			motion::addFrame(boxes,
			                 {corner + sf::Vector2f{px(1.f), px(1.f)}, {size - px(2.f), size - px(2.f)}},
			                 px(2.5f), frame);
		}
	}
	target.draw(boxes);
	int travelling = -1;
	if (motion_.forward() && t < 1.f && current && current->type == EventType::StructCell &&
	    current->b == array && current->c >= 0 && current->c < n && current->a < n) {
		travelling = current->a;
	}
	for (int i = 0; i < n; i++) {
		long long v = s.cell(array, i);
		sf::Vector2f at = centers[static_cast<size_t>(i)];
		if (i == travelling) {
			at = lerp(centers[static_cast<size_t>(current->c)], at, t);
		}
		std::string text = v == EMPTY_CELL ? "" : v == TOMBSTONE ? "×" : std::to_string(v);
		caption::label({at.x, at.y}, text,
		               v == TOMBSTONE ? u32(MUTED) : labelOn(fills[static_cast<size_t>(i)]),
		               font * (size < px(30.f) ? 0.75f : 0.95f), false);
		sf::Vector2f c = centers[static_cast<size_t>(i)];
		caption::label({c.x, c.y + size / 2.f + px(7.f)}, std::to_string(i), u32(MUTED), font * 0.65f, false);
	}
}

void StructuresMode::drawChains(sf::FloatRect area, const StructureState* before, float t) {
	sf::RenderTarget& target = *target_;
	const StructureState& s = player_.state();
	const Event* current = player_.current();
	float rowHeight = 0;
	float boxWidth = 0;
	std::map<int, Placed> now = chainPositions(s, area, rowHeight, boxWidth);
	std::map<int, Placed> then;
	if (before) {
		float h = 0;
		float w = 0;
		then = chainPositions(*before, area, h, w);
	}
	std::map<int, Blend> items = blend(now, before ? &then : nullptr, t);
	float font = ImGui::GetFontSize();
	sf::VertexArray shapes(sf::PrimitiveType::Triangles);
	// Bucket boxes
	for (int b = 0; b < s.arraySize(0); b++) {
		sf::FloatRect box{{area.position.x, area.position.y + static_cast<float>(b) * rowHeight + px(2.f)},
		                  {boxWidth - px(8.f), rowHeight - px(4.f)}};
		sf::Color fill = CELL;
		if (current && current->b == 0 && current->a == b && current->type == EventType::StructCell) {
			fill = motion::mix(fill, theme::WRITE, 0.6f);
		}
		motion::addRect(shapes, box, fill);
		sf::Color frame = markColour(s.cellMarkOf(0, b));
		if (frame != sf::Color::Transparent) {
			motion::addFrame(shapes, box, px(2.5f), frame);
		}
		// The link from the bucket to its first node
		long long first = s.cell(0, b);
		if (first >= 0 && items.contains(static_cast<int>(first))) {
			const Blend& head = items.at(static_cast<int>(first));
			motion::addLine(shapes, {box.position.x + box.size.x, box.position.y + box.size.y / 2.f},
			                head.at - sf::Vector2f{head.radius, 0.f}, px(2.f), EDGE);
		}
	}
	// next links
	for (const auto& [id, item] : items) {
		const StructureState& state = now.contains(id) ? s : *before;
		int next = state.node(id).link[0];
		if (next >= 0 && items.contains(next) && state.node(next).alive) {
			const Blend& to = items.at(next);
			sf::Vector2f d = to.at - item.at;
			float length = std::hypot(d.x, d.y);
			if (length > item.radius + to.radius) {
				sf::Vector2f unit = d / length;
				sf::Vector2f tip = to.at - unit * to.radius;
				motion::addLine(shapes, item.at + unit * item.radius, tip, px(2.f),
				                motion::faded(EDGE, std::min(item.alpha, to.alpha)));
				sf::Vector2f normal{-unit.y, unit.x};
				sf::Vector2f back = tip - unit * px(7.f);
				for (sf::Vector2f corner : {tip, back + normal * px(4.f), back - normal * px(4.f)}) {
					shapes.append(sf::Vertex{corner, motion::faded(EDGE, std::min(item.alpha, to.alpha))});
				}
			}
		}
	}
	target.draw(shapes);
	for (int b = 0; b < s.arraySize(0); b++) {
		caption::label({area.position.x + (boxWidth - px(8.f)) / 2.f,
		                area.position.y + (static_cast<float>(b) + 0.5f) * rowHeight},
		               std::to_string(b), u32(MUTED), font * std::min(0.85f, rowHeight / px(30.f)), false);
	}
	for (const auto& [id, item] : items) {
		const StructureState& state = now.contains(id) ? s : *before;
		StructMarkKind mark = state.markOf(id);
		sf::Color fill = mark == StructMarkKind::Found ? motion::mix(NODE, theme::SORTED, 0.75f) : NODE;
		bool isCurrent = targetNode(current) == id;
		sf::Color ring = markColour(mark);
		float ringWidth = mark == StructMarkKind::None ? 0.f : px(3.f);
		if (isCurrent && ring == sf::Color::Transparent) {
			ring = theme::CURRENT;
			ringWidth = px(2.5f);
		}
		drawDisc(target, item.at, item.radius, motion::faded(fill, item.alpha),
		         motion::faded(ring, item.alpha), ringWidth);
		caption::label({item.at.x, item.at.y}, std::to_string(state.node(id).key),
		               labelOn(motion::faded(fill, item.alpha)),
		               font * (item.radius < px(12.f) ? 0.75f : 0.95f), false);
	}
}

void StructuresMode::drawSlots(sf::FloatRect area) {
	sf::RenderTarget& target = *target_;
	const StructureState& s = player_.state();
	const Event* current = player_.current();
	int m = s.arraySize(0);
	if (m == 0) {
		return;
	}
	float font = ImGui::GetFontSize();
	float size = std::clamp(area.size.x / static_cast<float>(m), px(40.f), px(56.f));
	int perRow = std::max(1, static_cast<int>(area.size.x / size));
	int rows = (m + perRow - 1) / perRow;
	float rowHeight = size + px(22.f);
	float top = area.position.y + std::max(0.f, (area.size.y - static_cast<float>(rows) * rowHeight) / 3.f);
	sf::VertexArray boxes(sf::PrimitiveType::Triangles);
	std::vector<sf::Vector2f> centers;
	std::vector<sf::Color> fills;
	for (int i = 0; i < m; i++) {
		sf::Vector2f corner{area.position.x + static_cast<float>(i % perRow) * size,
		                    top + static_cast<float>(i / perRow) * rowHeight};
		sf::FloatRect box{corner + sf::Vector2f{px(1.f), px(1.f)}, {size - px(2.f), size - px(2.f)}};
		centers.push_back(corner + sf::Vector2f{size / 2.f, size / 2.f});
		long long v = s.cell(0, i);
		StructMarkKind mark = s.cellMarkOf(0, i);
		sf::Color fill = v == TOMBSTONE    ? theme::BAR_DIMMED
		                 : v == EMPTY_CELL ? theme::colors().emptySlot
		                                   : CELL;
		if (mark == StructMarkKind::Found) {
			fill = motion::mix(fill, theme::SORTED, 0.7f);
		}
		bool isCurrent = targetCell(current, 0) == i;
		if (isCurrent && current->type == EventType::StructCell) {
			fill = motion::mix(fill, theme::WRITE, 0.7f);
		}
		motion::addRect(boxes, box, fill);
		fills.push_back(fill);
		bool written = isCurrent && current->type == EventType::StructCell;
		patterns::addRect(boxes, box, written ? theme::WRITE : markColour(mark), fill);
		sf::Color frame = markColour(mark);
		if (isCurrent && frame == sf::Color::Transparent) {
			frame = theme::CURRENT;
		}
		if (frame != sf::Color::Transparent) {
			motion::addFrame(boxes, box, px(3.f), frame);
		}
	}
	target.draw(boxes);
	for (int i = 0; i < m; i++) {
		long long v = s.cell(0, i);
		sf::Vector2f c = centers[static_cast<size_t>(i)];
		std::string text = v == EMPTY_CELL ? "" : v == TOMBSTONE ? "×" : std::to_string(v);
		caption::label({c.x, c.y}, text, v == TOMBSTONE ? u32(MUTED) : labelOn(fills[static_cast<size_t>(i)]),
		               font, false);
		caption::label({c.x, c.y + size / 2.f + px(8.f)}, std::to_string(i), u32(MUTED), font * 0.65f, false);
	}
}
