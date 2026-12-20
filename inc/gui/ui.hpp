#pragma once

#include "core/code.hpp"
#include "gui/caption.hpp"
#include "gui/panel_layout.hpp"
#include "gui/sections.hpp"
#include "gui/toolbar.hpp"

#include <SFML/Graphics/Color.hpp>
#include <SFML/Window/Event.hpp>
#include <imgui.h>

#include <initializer_list>
#include <span>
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
	ImFont* section = nullptr; // semibold, small: section headers
	ImFont* strong = nullptr;  // semibold body text
};
void setFonts(const Fonts& fonts);
const Fonts& fonts();
// The ImGui size (the line height) of a font file whose em size is `em` pixels: CSS sizes the em,
// ImGui the line, so this makes both apps' text the same size (theme::tokens FONT_*)
float fontPixels(const char* path, float em);

// Text colours of the panels, from the active theme table (gui/theme.hpp; set by applyTheme)
struct Ink {
	ImVec4 accent, muted, warning, text, strong, danger, success, code, lineNumber, accent2;
};
extern Ink ink;
inline const ImVec4& ACCENT = ink.accent;
// The second accent: section titles, the status bar's pill
inline const ImVec4& ACCENT2 = ink.accent2;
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

// Motion ------------------------------------------------------------------------------------------
// Off with app.reduced_motion (the app passes it on every frame): every fade below ends at once
void setReducedMotion(bool reduced);
bool reducedMotion();
// The eased hover amount (0..1) of an item, fading in and out over theme::tokens::MOTION_FAST. Call it
// before drawing the item, then hoverDone() with what ImGui says after. Items not drawn for a frame
// are forgotten.
float hoverAmount(ImGuiID id);
void hoverDone(ImGuiID id, bool hovered);
// How far (0..1, eased) an opened part has faded in: 0 on the frame it appears, 1 after MOTION_BASE.
// `open` false resets it.
float appear(ImGuiID id, bool open);
// a + (b - a) * t per channel
ImVec4 mix(ImVec4 a, ImVec4 b, float t);

// Buttons -----------------------------------------------------------------------------------------
// Primary: the main action (Play); Secondary: every other button; Danger: closing, stopping a recording
enum class ButtonKind { Primary, Secondary, Danger };
// A button whose hover and press fade in; `tooltip` (may be null) shows on hover, in the body font
bool button(const char* label, ImVec2 size = {0.f, 0.f}, ButtonKind kind = ButtonKind::Secondary,
            const char* tooltip = nullptr);
// The colours of a button kind at rest and hovered (the web app's .primary / .danger buttons match)
ImVec4 buttonColour(ButtonKind kind, bool hovered);
// The playback buttons' icons, drawn in the button's text colour (the web app's app-media-icon), with an
// optional label beside the icon (Play); the label is left out when the button is too narrow for both
enum class MediaIcon { Start, UnitBack, Back, Play, Pause, Forward, UnitForward, End };
bool mediaButton(const char* id, MediaIcon icon, ImVec2 size, const char* label = nullptr,
                 ButtonKind kind = ButtonKind::Secondary);
// A checkbox and a radio button as the web app's (18 px, filled with the accent when on) instead of
// ImGui's, which are as tall as a button. Return true when clicked.
bool checkbox(const char* label, bool* on);
bool radioButton(const char* label, bool selected);
// Equal segments in a rounded track, the selected one filled (Animation | Race, Pseudocode | Python).
// `tooltips` may be empty or have one per label. Returns the clicked segment, -1 for none.
int segmented(const char* id, std::initializer_list<const char*> labels, int selected,
              std::initializer_list<const char*> tooltips = {}, float width = -1.f);
// A tooltip for the last item in the body font (the item may have pushed another font)
void tooltip(const char* text);
// Tabs as the web app's header: names on a rule, the selected one in the text colour and underlined in
// the accent colour, the others muted (their hover fades in). Returns the clicked tab, -1 for none.
int tabs(const char* id, const std::vector<const char*>& names, int selected);

// Icons drawn as lines (not font glyphs): a chevron, or two side by side (« »), pointing `angle`
// radians from the right (pi / 2: down), so a turn can follow a motion
enum class Icon { Chevron, DoubleChevron };
void drawIcon(ImDrawList* draw, ImVec2 centre, float size, Icon icon, float angle, ImU32 colour);
// A square icon button (28 px): filled and bordered, its hover and press fade in; the tooltip shows on hover
bool iconButton(const char* id, Icon icon, float angle, const char* tooltip);

// A section heading: small accent-coloured capitals with a thin line and space above (dialogs)
void section(const char* title);

// Sections of the side panels: bordered cards whose header folds them (minimise / maximise), the open
// state kept per tab in settings section.<tab>.<id> (gui/sections.hpp; the web app's <app-section>).
// The app loads and saves the store and names the tab and panel before drawing a panel.
sections::Store& sectionStore();
void setSectionScope(std::string_view tab, panel_layout::Side panel);
// A card titled `title` (its id: sections::slug(title) unless given). Draw its content only when this
// returns true, then call endSection(). Folding eases the content's height and alpha (at once with
// reduced motion); clicking the header, or Enter / Space on it, folds or unfolds it.
bool beginSection(const char* title, const char* id = nullptr);
void endSection();
// Unfolds a section of the current tab by id (a quiz question must be seen)
void openSection(const char* id);
// Collapse all / Expand all of a panel's sections (those drawn on the last frame): an icon button for the
// panel's header
bool anySectionOpen(panel_layout::Side panel);
void setAllSections(panel_layout::Side panel, bool open);
void foldAllButton(panel_layout::Side panel);
// A label in the label column of a card (as the web app's .field), the next item fills the rest of the
// row. Give the item a hidden label ("##size").
void field(const char* label);
// The algorithm's name in the heading font with its family as a small tag below
void title(std::string_view name, std::string_view tag);
// Wrapped text in the muted colour
void paragraph(std::string_view text);
// A hint (printf style): small muted text that wraps, as the web app's .hint
void hint(const char* format, ...) IM_FMTARGS(1);
// A tinted card with wrapped text (warnings, hints)
void note(std::string_view text, ImVec4 color = WARNING);
// Labelled tiles in one row, e.g. {"Best", "O(n)"}, {"Worst", "O(n^2)"}: the value above its label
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
// -1 for Ctrl+Z (undo), 1 for Ctrl+Y or Ctrl+Shift+Z (redo), 0 for any other key
int undoRedoKey(const sf::Event::KeyPressed& key);
// The toolbar item whose shortcut is this key (a letter without Ctrl, Alt or Cmd), nullptr for none
const toolbar::Item* toolbarKey(std::span<const toolbar::Item> items, const sf::Event::KeyPressed& key);

} // namespace ui
