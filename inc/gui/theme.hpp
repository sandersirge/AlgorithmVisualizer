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
// What the call stack row under the mouse works on (the panels' accent colour)
inline const sf::Color CALL_HOVER{120, 163, 255};

// Grid and graph views
inline const sf::Color CELL_OPEN{58, 63, 78};
inline const sf::Color CELL_HEAVY{150, 105, 55}; // weight 9; lighter weights are mixed with CELL_OPEN
inline const sf::Color CELL_WALL{14, 15, 19};
inline const sf::Color FRONTIER{60, 175, 185};
inline const sf::Color VISITED{70, 105, 200};
inline const sf::Color FRONTIER_B{230, 150, 70};
inline const sf::Color VISITED_B{175, 95, 60};
inline const sf::Color SCANNED{125, 135, 175};
inline const sf::Color PATH{250, 215, 80};
inline const sf::Color START{80, 210, 110};
inline const sf::Color GOAL{235, 75, 85};
inline const sf::Color CURRENT{255, 255, 255};

// Sizes of the panels around the drawing area, in pixels
inline constexpr float LEFT_PANEL_WIDTH = 330.f;
inline constexpr float RIGHT_PANEL_WIDTH = 420.f;
inline constexpr float PLAYBACK_HEIGHT = 112.f;
inline constexpr float CANVAS_MARGIN = 16.f;
inline constexpr float COLLAPSED_WIDTH = 62.f; // a hidden side panel leaves a strip of buttons

} // namespace theme
