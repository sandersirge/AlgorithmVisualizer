#pragma once

#include "core/code.hpp"
#include "gui/caption.hpp"

#include <SFML/Graphics/Color.hpp>
#include <SFML/Window/Event.hpp>
#include <imgui.h>

#include <initializer_list>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

// Look and building blocks of the side panels, shared by all tabs
namespace ui {

struct Fonts {
	ImFont* body = nullptr;
	ImFont* heading = nullptr; // semibold, larger: algorithm names, numbers in stat tiles
	ImFont* mono = nullptr;    // pseudocode
	ImFont* small = nullptr;   // labels, hints
};
void setFonts(const Fonts& fonts);
const Fonts& fonts();

// Text colours of the panels, from the active theme table (gui/theme.hpp; set by applyTheme)
struct Ink {
	ImVec4 accent, muted, warning, text, strong, danger, success, code, lineNumber;
};
extern Ink ink;
inline const ImVec4& ACCENT = ink.accent;
inline const ImVec4& MUTED = ink.muted;
inline const ImVec4& WARNING = ink.warning;
// The brightest text (the current line, a selected button's label): white on dark, black on light
inline const ImVec4& STRONG = ink.strong;
inline const ImVec4& DANGER = ink.danger; // a red button (quit, a wrong quiz answer)
inline const ImVec4& SUCCESS = ink.success;

// Colours and spacing of all ImGui widgets, at the current interface scale (gui/scale.hpp) and theme
void applyTheme();
// The View section of the About dialog: theme, palette, patterns and text size (applied by the app
// before the next frame, see theme::takeChange)
void viewSettings();
// A mark colour (sf::Color) as text on the panels: readable against the panel background
ImVec4 markText(sf::Color color);

// A section heading: small accent-coloured capitals with a thin line and space above
void section(const char* title);
// The algorithm's name in the heading font with its family as a small tag below
void title(std::string_view name, std::string_view tag);
// Wrapped text in the muted colour
void paragraph(std::string_view text);
// A tinted card with wrapped text (warnings, hints)
void note(std::string_view text, ImVec4 color = WARNING);
// Small labelled tiles in one row, e.g. {"Best", "O(n)"}, {"Worst", "O(n^2)"}
void chips(std::initializer_list<std::pair<std::string_view, std::string>> items);
// Big numbers with a label under each, two per row
void stats(const std::vector<std::pair<std::string, std::string>>& items);
// Multicolour text that wraps at word boundaries (the step caption, inside a card)
void richText(const Caption& parts);
// The caption of the current step in a card
void stepCard(const Caption& parts);
// Pseudocode with line numbers; the current line is highlighted. With breakpoints, clicking a line
// toggles its entry (a red dot on the number). Returns true when a breakpoint changed.
bool pseudocode(const std::vector<std::string_view>& lines, int current,
                std::vector<bool>* breakpoints = nullptr);
// What the info panel's code box shows: the pseudocode or a Python implementation (setting
// app.code_view, option code=pseudocode|python). Shared by all tabs.
enum class CodeView { Pseudocode, Python };
CodeView codeView();
void setCodeView(CodeView view);
// For settings and the command line: "pseudocode", "python"
std::string_view codeViewId(CodeView view);
bool codeViewFromId(std::string_view id, CodeView& out);
// "Pseudocode | Python" buttons; returns true when the view changed
bool codeViewToggle();
// A Python snippet (core/code.hpp) with line numbers and syntax colours; the lines that carry out
// pseudocode line `current` are highlighted and scrolled into view. Long snippets scroll inside the
// box; long lines wrap. With breakpoints, clicking a line toggles the breakpoint of the first
// pseudocode line it carries out (a red dot marks lines whose pseudocode line has one). Returns true
// when a breakpoint changed.
bool pythonCode(const CodeSnippet& snippet, int current, std::vector<bool>* breakpoints = nullptr);
// The call stack of a recursive algorithm: one row per active call ("mergeSort(0, 14)", outermost
// first in `frames`), drawn innermost on top like a debugger, with the depth in front. Long stacks show
// their innermost rows and a count of the rest. Returns the index (into frames) of the hovered row, -1
// for none.
int callStack(const std::vector<std::string>& frames);
// A colour square and a label; two per row when `sameLine` is set for the second
void legend(sf::Color color, const char* label);
// Key caps followed by an explanation, e.g. keys("Space", "play / pause")
void keys(const char* keys, const char* what);

// Undo and Redo buttons side by side (disabled when there is nothing to undo or redo).
// Returns -1 when Undo was clicked, 1 for Redo, 0 otherwise.
int undoRedoButtons(bool canUndo, bool canRedo);
// -1 for Ctrl+Z (undo), 1 for Ctrl+Y or Ctrl+Shift+Z (redo), 0 for any other key
int undoRedoKey(const sf::Event::KeyPressed& key);

} // namespace ui
