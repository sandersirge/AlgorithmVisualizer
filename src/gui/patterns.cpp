#include "gui/patterns.hpp"

#include "gui/motion.hpp"
#include "gui/scale.hpp"

#include <algorithm>
#include <cmath>
#include <numbers>
#include <optional>

namespace patterns {
namespace {

using theme::Pattern;

// The directions of a pattern's lines (none for dots)
std::vector<sf::Vector2f> directions(Pattern pattern) {
	const float d = std::numbers::sqrt2_v<float> / 2.f;
	switch (pattern) {
	case Pattern::Hatch:
		return {{d, -d}};
	case Pattern::BackHatch:
		return {{d, d}};
	case Pattern::Cross:
		return {{d, -d}, {d, d}};
	case Pattern::Horizontal:
		return {{1.f, 0.f}};
	case Pattern::Vertical:
		return {{0.f, 1.f}};
	case Pattern::Grid:
		return {{1.f, 0.f}, {0.f, 1.f}};
	case Pattern::Dots:
	case Pattern::None:
		break;
	}
	return {};
}

// Parallel lines `spacing` apart (anchored at the origin) across a box, each clipped by `clip`
template <typename Clip>
void addLines(Shapes& shapes, Pattern pattern, sf::FloatRect box, float spacing, Clip clip) {
	for (sf::Vector2f dir : directions(pattern)) {
		sf::Vector2f normal{-dir.y, dir.x};
		// The range of offsets (along the normal) the box covers
		float lo = 1e30f;
		float hi = -1e30f;
		for (sf::Vector2f corner : {box.position, box.position + sf::Vector2f{box.size.x, 0.f},
		                            box.position + sf::Vector2f{0.f, box.size.y}, box.position + box.size}) {
			float offset = corner.x * normal.x + corner.y * normal.y;
			lo = std::min(lo, offset);
			hi = std::max(hi, offset);
		}
		for (float k = std::ceil(lo / spacing); k * spacing <= hi; k += 1.f) {
			sf::Vector2f point = normal * (k * spacing);
			if (auto segment = clip(point, dir)) {
				shapes.lines.push_back(*segment);
			}
		}
	}
}

using Segment = std::optional<std::pair<sf::Vector2f, sf::Vector2f>>;

// The part of the line point + t * dir inside the rectangle (Liang-Barsky)
Segment clipToRect(sf::Vector2f point, sf::Vector2f dir, sf::FloatRect rect) {
	float t0 = -1e30f;
	float t1 = 1e30f;
	auto edge = [&](float p, float q) {
		if (std::abs(p) < 1e-6f) {
			return q >= 0.f;
		}
		float t = q / p;
		(p < 0.f ? t0 : t1) = p < 0.f ? std::max(t0, t) : std::min(t1, t);
		return true;
	};
	sf::Vector2f max = rect.position + rect.size;
	if (!edge(-dir.x, point.x - rect.position.x) || !edge(dir.x, max.x - point.x) ||
	    !edge(-dir.y, point.y - rect.position.y) || !edge(dir.y, max.y - point.y) || t1 - t0 < 1.f) {
		return std::nullopt;
	}
	return std::pair{point + dir * t0, point + dir * t1};
}

Segment clipToCircle(sf::Vector2f point, sf::Vector2f dir, sf::Vector2f center, float radius) {
	sf::Vector2f p = point - center;
	float b = p.x * dir.x + p.y * dir.y;
	float c = p.x * p.x + p.y * p.y - radius * radius;
	float disc = b * b - c;
	if (disc <= 1.f) {
		return std::nullopt;
	}
	float root = std::sqrt(disc);
	return std::pair{point + dir * (-b - root), point + dir * (-b + root)};
}

void addShapes(sf::VertexArray& triangles, const Shapes& shapes, float thickness, sf::Color ink) {
	for (const auto& [a, b] : shapes.lines) {
		motion::addLine(triangles, a, b, thickness, ink);
	}
	for (sf::Vector2f dot : shapes.dots) {
		motion::addDisc(triangles, dot, thickness * 0.9f, ink, 8);
	}
}

float spacingFor(float size) {
	return std::clamp(size / 3.f, scale::px(4.f), scale::px(7.f));
}

} // namespace

Shapes inRect(Pattern pattern, sf::FloatRect rect, float spacing) {
	Shapes shapes;
	if (pattern == Pattern::Dots) {
		// A staggered grid of dots anchored at the origin, kept off the edges
		float inset = spacing * 0.3f;
		for (float y = std::ceil((rect.position.y + inset) / spacing) * spacing;
		     y <= rect.position.y + rect.size.y - inset; y += spacing) {
			float shift = std::fmod(std::abs(y / spacing), 2.f) >= 1.f ? spacing / 2.f : 0.f;
			for (float x = std::ceil((rect.position.x + inset - shift) / spacing) * spacing + shift;
			     x <= rect.position.x + rect.size.x - inset; x += spacing) {
				shapes.dots.emplace_back(x, y);
			}
		}
		return shapes;
	}
	addLines(shapes, pattern, rect, spacing,
	         [&](sf::Vector2f p, sf::Vector2f d) { return clipToRect(p, d, rect); });
	return shapes;
}

Shapes inCircle(Pattern pattern, sf::Vector2f center, float radius, float spacing) {
	sf::FloatRect box{center - sf::Vector2f{radius, radius}, {2.f * radius, 2.f * radius}};
	if (pattern == Pattern::Dots) {
		Shapes square = inRect(pattern, box, spacing);
		std::erase_if(square.dots, [&](sf::Vector2f p) {
			return std::hypot(p.x - center.x, p.y - center.y) > radius - spacing * 0.3f;
		});
		return square;
	}
	Shapes shapes;
	addLines(shapes, pattern, box, spacing,
	         [&](sf::Vector2f p, sf::Vector2f d) { return clipToCircle(p, d, center, radius); });
	return shapes;
}

sf::Color inkOn(sf::Color fill, float alpha) {
	sf::Color ink = theme::textOn(fill);
	ink.a = static_cast<std::uint8_t>(static_cast<float>(fill.a) * alpha);
	return ink;
}

void addRect(sf::VertexArray& triangles, sf::FloatRect rect, sf::Color mark, sf::Color fill) {
	Pattern pattern = theme::patternOf(mark);
	float size = std::min(rect.size.x, rect.size.y);
	if (pattern == Pattern::None || size < scale::px(5.f)) {
		return;
	}
	float spacing = spacingFor(std::max(size, scale::px(12.f)));
	addShapes(triangles, inRect(pattern, rect, spacing), std::max(1.f, scale::px(1.2f)), inkOn(fill));
}

void addCircle(sf::VertexArray& triangles, sf::Vector2f center, float radius, sf::Color mark,
               sf::Color fill) {
	Pattern pattern = theme::patternOf(mark);
	if (pattern == Pattern::None || radius < scale::px(4.f)) {
		return;
	}
	// Fainter than in bars and cells: the node's label is drawn over it
	addShapes(triangles, inCircle(pattern, center, radius, spacingFor(radius * 2.f)),
	          std::max(1.f, scale::px(1.2f)), inkOn(fill, 0.35f));
}

void drawRect(ImDrawList* draw, ImVec2 min, ImVec2 max, sf::Color mark, sf::Color fill) {
	Pattern pattern = theme::patternOf(mark);
	if (pattern == Pattern::None) {
		return;
	}
	sf::Color ink = theme::textOn(fill);
	ImU32 colour = IM_COL32(ink.r, ink.g, ink.b, 170);
	float thickness = std::max(1.f, scale::px(1.2f));
	Shapes shapes = inRect(pattern, {{min.x, min.y}, {max.x - min.x, max.y - min.y}}, scale::px(4.f));
	for (const auto& [a, b] : shapes.lines) {
		draw->AddLine({a.x, a.y}, {b.x, b.y}, colour, thickness);
	}
	for (sf::Vector2f dot : shapes.dots) {
		draw->AddCircleFilled({dot.x, dot.y}, thickness * 0.9f, colour, 8);
	}
}

} // namespace patterns
