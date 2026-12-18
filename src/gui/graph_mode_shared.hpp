#pragma once

// Helpers shared by the graph tab's source files (graph_mode*.cpp): sizes, colours and drawing
// primitives. Not part of the public headers.
#include "core/graph_state.hpp"
#include "gui/scale.hpp"
#include "gui/ui.hpp"

#include <SFML/Graphics/Color.hpp>
#include <SFML/Graphics/VertexArray.hpp>
#include <imgui.h>

#include <algorithm>
#include <cmath>
#include <cstdint>
#include <iterator>
#include <string>

namespace graph_view {

using scale::px;

// Sizes in pixels at scale 1
inline float nodeRadius() {
	return px(17.f);
}
inline float margin() {
	return px(34.f);
}

// The view's zoom range, and how long a layout takes to move the nodes (seconds)
inline constexpr float MIN_ZOOM = 0.25f;
inline constexpr float MAX_ZOOM = 12.f;
inline constexpr double LAYOUT_SECONDS = 0.6;
// The distance matrix shows at most this many rows and columns (bigger graphs: the first ones)
inline constexpr int MATRIX_SHOWN = 30;

inline const sf::Color MUTED{150, 158, 180};
inline const sf::Color EDGE{105, 113, 135};
inline const sf::Color REJECTED{120, 62, 66};
inline const sf::Color NODE{70, 76, 95};

// Component colours (spanning-tree sets, strongly connected components)
inline const sf::Color GROUP_COLORS[] = {{90, 190, 120}, {230, 150, 70}, {120, 140, 235}, {220, 90, 140},
                                         {70, 185, 195}, {200, 190, 80}, {170, 110, 220}, {150, 200, 90},
                                         {235, 110, 90}, {110, 170, 170}};

inline sf::Color groupColor(int group) {
	return GROUP_COLORS[static_cast<size_t>(group) % std::size(GROUP_COLORS)];
}

inline ImU32 toU32(sf::Color color, std::uint8_t alpha = 255) {
	return IM_COL32(color.r, color.g, color.b, alpha);
}

inline void legend(sf::Color color, const char* label) {
	ui::legend(color, label);
}

inline std::string number(long long value) {
	return value >= INF_DISTANCE ? std::string("∞") : std::to_string(value);
}

// A thick line as two triangles
inline void addLine(sf::VertexArray& vertices, sf::Vector2f a, sf::Vector2f b, float thickness,
                    sf::Color color) {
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

inline void addArrowHead(sf::VertexArray& vertices, sf::Vector2f tip, sf::Vector2f direction, float size,
                         sf::Color color) {
	sf::Vector2f n{-direction.y, direction.x};
	sf::Vector2f back = tip - direction * size;
	for (sf::Vector2f corner : {tip, back + n * (size * 0.5f), back - n * (size * 0.5f)}) {
		vertices.append(sf::Vertex{corner, color});
	}
}

inline float distanceToSegment(sf::Vector2f p, sf::Vector2f a, sf::Vector2f b) {
	sf::Vector2f ab = b - a;
	float lengthSquared = ab.x * ab.x + ab.y * ab.y;
	float t = lengthSquared > 0.f
	              ? std::clamp(((p - a).x * ab.x + (p - a).y * ab.y) / lengthSquared, 0.f, 1.f)
	              : 0.f;
	sf::Vector2f closest = a + ab * t;
	return std::hypot(p.x - closest.x, p.y - closest.y);
}

} // namespace graph_view
