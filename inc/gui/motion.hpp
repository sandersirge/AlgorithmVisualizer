#pragma once

// Small helpers for the step animations of the drawings (see StepClock in core/step_clock.hpp):
// easing curves, colour mixing and shapes added to a batched sf::VertexArray of triangles.
#include <SFML/Graphics/Color.hpp>
#include <SFML/Graphics/Rect.hpp>
#include <SFML/Graphics/VertexArray.hpp>

#include <algorithm>
#include <cmath>
#include <cstdint>
#include <numbers>

namespace motion {

// Easing for t in 0..1: slow at both ends, or fast at the start and settling
inline float easeInOut(float t) {
	t = std::clamp(t, 0.f, 1.f);
	return t * t * (3.f - 2.f * t);
}
inline float easeOut(float t) {
	t = std::clamp(t, 0.f, 1.f);
	return 1.f - (1.f - t) * (1.f - t) * (1.f - t);
}

// a when t = 0, b when t = 1 (alpha too)
inline sf::Color mix(sf::Color a, sf::Color b, float t) {
	auto lerp = [t](std::uint8_t x, std::uint8_t y) {
		return static_cast<std::uint8_t>(
		    std::lround(static_cast<float>(x) + (static_cast<float>(y) - x) * t));
	};
	return {lerp(a.r, b.r), lerp(a.g, b.g), lerp(a.b, b.b), lerp(a.a, b.a)};
}

// The colour with its alpha scaled by `alpha` (0..1)
inline sf::Color faded(sf::Color color, float alpha) {
	color.a =
	    static_cast<std::uint8_t>(std::lround(static_cast<float>(color.a) * std::clamp(alpha, 0.f, 1.f)));
	return color;
}

// Two triangles for one rectangle
inline void addRect(sf::VertexArray& vertices, sf::FloatRect rect, sf::Color color) {
	sf::Vector2f topLeft = rect.position;
	sf::Vector2f topRight{rect.position.x + rect.size.x, rect.position.y};
	sf::Vector2f bottomLeft{rect.position.x, rect.position.y + rect.size.y};
	sf::Vector2f bottomRight = rect.position + rect.size;
	for (sf::Vector2f corner : {topLeft, topRight, bottomRight, topLeft, bottomRight, bottomLeft}) {
		vertices.append(sf::Vertex{corner, color});
	}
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

// A filled circle as a fan of triangles
inline void addDisc(sf::VertexArray& vertices, sf::Vector2f center, float radius, sf::Color color,
                    int segments = 24) {
	for (int i = 0; i < segments; i++) {
		float a0 = 2.f * std::numbers::pi_v<float> * static_cast<float>(i) / static_cast<float>(segments);
		float a1 = 2.f * std::numbers::pi_v<float> * static_cast<float>(i + 1) / static_cast<float>(segments);
		vertices.append(sf::Vertex{center, color});
		vertices.append(sf::Vertex{center + sf::Vector2f{std::cos(a0), std::sin(a0)} * radius, color});
		vertices.append(sf::Vertex{center + sf::Vector2f{std::cos(a1), std::sin(a1)} * radius, color});
	}
}

// A circle outline of the given thickness (centred on radius)
inline void addRing(sf::VertexArray& vertices, sf::Vector2f center, float radius, float thickness,
                    sf::Color color, int segments = 32) {
	float inner = std::max(0.f, radius - thickness / 2.f);
	float outer = radius + thickness / 2.f;
	for (int i = 0; i < segments; i++) {
		float a0 = 2.f * std::numbers::pi_v<float> * static_cast<float>(i) / static_cast<float>(segments);
		float a1 = 2.f * std::numbers::pi_v<float> * static_cast<float>(i + 1) / static_cast<float>(segments);
		sf::Vector2f d0{std::cos(a0), std::sin(a0)};
		sf::Vector2f d1{std::cos(a1), std::sin(a1)};
		for (sf::Vector2f corner : {d0 * inner, d0 * outer, d1 * outer, d0 * inner, d1 * outer, d1 * inner}) {
			vertices.append(sf::Vertex{center + corner, color});
		}
	}
}

// A square outline of the given thickness inside rect
inline void addFrame(sf::VertexArray& vertices, sf::FloatRect rect, float thickness, sf::Color color) {
	float t = std::min({thickness, rect.size.x / 2.f, rect.size.y / 2.f});
	sf::Vector2f p = rect.position;
	sf::Vector2f s = rect.size;
	addRect(vertices, {p, {s.x, t}}, color);
	addRect(vertices, {{p.x, p.y + s.y - t}, {s.x, t}}, color);
	addRect(vertices, {{p.x, p.y + t}, {t, s.y - 2 * t}}, color);
	addRect(vertices, {{p.x + s.x - t, p.y + t}, {t, s.y - 2 * t}}, color);
}

// Dashes along the segment a-b that march with `offset` (pixels; grows over time): dash, then gap.
// `start` is how far along the whole polyline this segment begins, so dashes run on across joints.
inline void addDashes(sf::VertexArray& vertices, sf::Vector2f a, sf::Vector2f b, float start, float dash,
                      float gap, float offset, float thickness, sf::Color color) {
	sf::Vector2f d = b - a;
	float length = std::hypot(d.x, d.y);
	float period = dash + gap;
	if (length <= 0.f || period <= 0.f) {
		return;
	}
	sf::Vector2f dir = d / length;
	// Position of the first dash start at or before this segment
	float phase = std::fmod(start - offset, period);
	if (phase < 0.f) {
		phase += period;
	}
	for (float s = -phase; s < length; s += period) {
		float from = std::max(0.f, s);
		float to = std::min(length, s + dash);
		if (to > from) {
			addLine(vertices, a + dir * from, a + dir * to, thickness, color);
		}
	}
}

} // namespace motion
