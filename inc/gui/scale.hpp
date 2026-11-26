#pragma once

#include <SFML/Window/WindowHandle.hpp>

// Interface scale for high-DPI screens: 1 = the sizes the app was designed for (96 DPI). Every size in
// pixels (fonts, panels, paddings, node radius, line widths, ...) goes through px().
namespace scale {

// Scales the user can pick (the auto-detected one is shown separately)
inline constexpr float CHOICES[] = {1.f, 1.25f, 1.5f, 1.75f, 2.f, 2.5f, 3.f};
inline constexpr float MIN = 0.75f;
inline constexpr float MAX = 3.f;

float factor();
void setFactor(float factor);
inline float px(float pixels) {
	return pixels * factor();
}

// The scale the system asks for: the window's monitor DPI / 96 on Windows, GDK_SCALE * GDK_DPI_SCALE
// or QT_SCALE_FACTOR on Linux, 1 on macOS (which scales the whole window itself). Rounded to
// quarter steps and clamped to [MIN, MAX].
float detect(sf::WindowHandle window);

} // namespace scale
