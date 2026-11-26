#pragma once

#include <SFML/Window/WindowBase.hpp>

// Gives the window the app's icon: on Windows from the .exe's resources (sharp at every size the
// system asks for), on Linux from the PNG compiled into the program. macOS takes the icon from the
// app bundle, so nothing happens there.
void setWindowIcon(sf::WindowBase& window);
