#pragma once

#include <SFML/Graphics/Color.hpp>

// Colours of the drawing area (the ImGui panels use ImGui's dark style)
namespace theme {

inline const sf::Color BACKGROUND{24, 26, 32};
inline const sf::Color CANVAS{32, 35, 43};
inline const sf::Color BAR{110, 130, 170};
inline const sf::Color BAR_DIMMED{62, 70, 90};
inline const sf::Color COMPARE{240, 200, 70};
inline const sf::Color SWAP{235, 90, 80};
inline const sf::Color WRITE{245, 150, 60};
inline const sf::Color PIVOT{190, 110, 235};
inline const sf::Color SORTED{90, 190, 120};
inline const sf::Color AUX{90, 150, 160};

// Sizes of the panels around the drawing area, in pixels
inline constexpr float LEFT_PANEL_WIDTH = 310.f;
inline constexpr float RIGHT_PANEL_WIDTH = 400.f;
inline constexpr float PLAYBACK_HEIGHT = 112.f;
inline constexpr float CANVAS_MARGIN = 16.f;

} // namespace theme
