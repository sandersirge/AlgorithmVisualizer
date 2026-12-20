#pragma once

#include <imgui.h>

#include <string>
#include <string_view>

// The small buttons of the toolbar, the drawing's corner, the panel headers and the dialogs, with their
// icons drawn as lines, and the key caps of the shortcut list and the search palette
namespace bar {

// Unscaled sizes: the buttons (as ui::iconButton) and their icons
inline constexpr float BUTTON = 28.f;
inline constexpr float ICON = 16.f;

// Icons not in a table of gui/toolbar.hpp, in the same notation (web: shared/focus.ts)
inline constexpr std::string_view FOCUS_ICON = "M-6 -2 L-6 -6 L-2 -6 M2 -6 L6 -6 L6 -2 M6 2 L6 6 L2 6 "
                                               "M-2 6 L-6 6 L-6 2";
inline constexpr std::string_view LEAVE_FOCUS_ICON = "M-6 -2 L-2 -2 L-2 -6 M2 -6 L2 -2 L6 -2 M6 2 L2 2 L2 6 "
                                                     "M-2 6 L-2 2 L-6 2";
inline constexpr std::string_view SEARCH_ICON = "O-1 -1 4.5 M2.3 2.3 L6 6";
inline constexpr std::string_view CLOSE_ICON = "M-4 -4 L4 4 M4 -4 L-4 4";

// How a bar button looks: a tool (active or not), an action, text instead of an icon
struct Face {
	std::string_view icon;
	std::string text; // beside the icon, or alone
	bool active = false;
	bool enabled = true;
	bool raised = false; // with a fill and an edge at rest (the "?" over the drawing)
	bool soft = false;   // and a fainter edge, as the panel headers' ui::iconButton
};

// An icon (toolbar::Item::icon) in a `size` box around `centre`
void drawLines(ImDrawList* draw, ImVec2 centre, float size, std::string_view icon, ImU32 colour);
float faceWidth(const Face& face);
// A button's height: a little more with large text
float buttonHeight();
// Flat until pointed at; the active tool filled and edged in the accent colour. Hover fades in.
bool button(std::string_view id, const Face& face, const std::string& tip);
// Shortcuts separated by spaces ("Ctrl+K", "\u2190 \u2192") as key caps from p, in the current font; returns
// where they end. The caps are capHeight() high.
float keyCaps(ImVec2 p, std::string_view keys);
float capHeight();
// Their width without drawing them
float capsWidth(std::string_view keys);

} // namespace bar
