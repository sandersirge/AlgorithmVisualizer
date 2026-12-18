#pragma once

// The fill patterns of theme::patternOf (setting app.patterns): hatching, dots and grids inside bars,
// cells and nodes, so marks differ without colour. Lines are anchored to the window, so the hatching of
// neighbouring cells lines up.
#include "gui/theme.hpp"

#include <SFML/Graphics/Rect.hpp>
#include <SFML/Graphics/VertexArray.hpp>
#include <imgui.h>

#include <utility>
#include <vector>

namespace patterns {

struct Shapes {
	std::vector<std::pair<sf::Vector2f, sf::Vector2f>> lines;
	std::vector<sf::Vector2f> dots;
};

// The lines and dot centres of a pattern `spacing` pixels apart, inside a rectangle or a circle
Shapes inRect(theme::Pattern pattern, sf::FloatRect rect, float spacing);
Shapes inCircle(theme::Pattern pattern, sf::Vector2f center, float radius, float spacing);

// The colour of the pattern over a fill: dark on light fills, light on dark ones, `alpha` opaque
sf::Color inkOn(sf::Color fill, float alpha = 0.5f);

// Adds the pattern of `mark` (none when patterns are off or the colour has none) over a rectangle or
// circle filled with `fill`, as triangles. Rectangles narrower than a few pixels get none.
void addRect(sf::VertexArray& triangles, sf::FloatRect rect, sf::Color mark, sf::Color fill);
void addCircle(sf::VertexArray& triangles, sf::Vector2f center, float radius, sf::Color mark, sf::Color fill);
// The same with ImGui (legend swatches)
void drawRect(ImDrawList* draw, ImVec2 min, ImVec2 max, sf::Color mark, sf::Color fill);

} // namespace patterns
