#pragma once

#include "gui/scale.hpp"

#include <SFML/Graphics/Color.hpp>
#include <SFML/Graphics/Rect.hpp>
#include <imgui.h>

#include <string>
#include <vector>

// The sentence at the top of the drawing area that says in plain words what the current step does,
// with the real values, e.g. "Compare a[3] = 42 with a[4] = 17 → 42 > 17". Parts can have a colour
// (the colour of the bars or cells they refer to).
struct CaptionPart {
	std::string text;
	sf::Color color = sf::Color{225, 228, 238};
};
using Caption = std::vector<CaptionPart>;

namespace caption {

// Space the caption takes at the top of the drawing area
inline float height() {
	return scale::px(44.f);
}

// A larger font for captions (set once by the app after loading fonts; nullptr = the default font)
void setFont(ImFont* font);
ImFont* font();
// Room the caption leaves free at each side of the area (the "?" button in its corner)
void setSideRoom(float pixels);

// Draws the caption centred at the top of area (with ImGui, on top of the SFML drawing)
void draw(sf::FloatRect area, const Caption& parts);

// Text drawn centred on a point, with a dark rounded background so it reads on any colour
void label(ImVec2 center, const std::string& text, ImU32 color, float size, bool background = true);

} // namespace caption
