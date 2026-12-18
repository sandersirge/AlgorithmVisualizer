#pragma once

#include <SFML/Graphics/Color.hpp>

#include <array>
#include <cstdint>
#include <string_view>

class Settings;

// Colours of the drawing area and the panels: one table per look (dark, light) and palette (standard,
// colour-blind safe), switched at run time (settings app.theme and app.palette). The drawing code reads
// the active table through the names below (theme::COMPARE, ...) or colors().
namespace theme {

enum class Look { Dark, Light };
// ColourBlind: Okabe-Ito based marks that stay apart under protanopia, deuteranopia and tritanopia
enum class Palette { Standard, ColourBlind };

struct Colors {
	// The drawing area: window background, the canvas, labels on the canvas, the colour of highlights
	// and overlays (white on dark, near black on light) and the rounded boxes behind labels
	sf::Color background, canvas, text, muted, ink, captionBg;
	// Sorting
	sf::Color bar, barDimmed, compare, swap, write, pivot, sorted, aux, callHover;
	// Grid and graph
	sf::Color cellOpen, cellHeavy, cellWall, frontier, visited, frontierB, visitedB, scanned, path, start,
	    goal, current, node, edge, rejected, edgeText, residual;
	// Data structures
	sf::Color redNode, blackNode, emptySlot;
	// Races
	sf::Color lane, laneDone, gold;
	// Panels (ImGui): backgrounds, widgets, text
	sf::Color panel, panel2, frame, frameHover, button, header, border, popup, uiText, uiMuted, paragraph,
	    accent, accentDim, tabSelected, warning, danger, success, codeText, lineNumber, shell;
	// Components, sets and trees of a forest; the benchmark's curves
	std::array<sf::Color, 10> groups, series;
};

// A colour from 0xRRGGBB
constexpr sf::Color hex(std::uint32_t rgb) {
	return {static_cast<std::uint8_t>(rgb >> 16), static_cast<std::uint8_t>(rgb >> 8),
	        static_cast<std::uint8_t>(rgb)};
}

// The table of a look and palette, and the active one
const Colors& table(Look look, Palette palette);
extern Colors active;
inline const Colors& colors() {
	return active;
}
Look look();
Palette palette();
void set(Look look, Palette palette);

// Patterns as well as colours (setting app.patterns, off by default): marks get a fill pattern (bars,
// cells, nodes) and edges a dash style, so they differ without colour
bool patterns();
void setPatterns(bool on);
// Text size in percent of the interface scale (setting app.text_size): 100, 125 or 150
inline constexpr int TEXT_SIZES[] = {100, 125, 150};
int textSize();
void setTextSize(int percent);
inline float textScale() {
	return static_cast<float>(textSize()) / 100.f;
}
// True once after the look, palette or text size changed (the app then rebuilds styles and fonts)
bool takeChange();

// For settings and the command line (--option theme=light, palette=colour-blind)
std::string_view lookId(Look look);
bool lookFromId(std::string_view id, Look& out);
std::string_view paletteId(Palette palette);
bool paletteFromId(std::string_view id, Palette& out);
void loadSettings(const Settings& settings);
void saveSettings(Settings& settings);
// --option theme=..., palette=..., patterns=on|off, text_size=125. Returns false for a bad value.
bool isOption(std::string_view name);
bool setOption(std::string_view name, std::string_view value);

// The fill pattern of a mark colour (None for other colours, or when patterns are off). Marks that share
// a colour in a palette share their pattern.
enum class Pattern { None, Dots, Hatch, BackHatch, Cross, Horizontal, Vertical, Grid };
Pattern patternOf(sf::Color mark);
// How an edge of this colour is drawn: candidates dashed, rejected edges dotted (with patterns on)
enum class Stroke { Solid, Dashed, Dotted };
Stroke strokeOf(sf::Color mark);

// WCAG relative luminance (0..1) and contrast ratio (1..21)
double luminance(sf::Color color);
double contrast(sf::Color a, sf::Color b);
// The colour moved towards black or white just far enough to reach `ratio` against the background
// (unchanged when it does already): mark colours used as text
sf::Color readable(sf::Color text, sf::Color background, double ratio = 4.5);
// Black or white text, whichever reads better on a fill
sf::Color textOn(sf::Color fill);
// Caption text on a background: the default caption colour becomes `plain`, others are made readable
sf::Color captionColor(sf::Color color, sf::Color background, sf::Color plain);
inline constexpr sf::Color DEFAULT_CAPTION{225, 228, 238}; // CaptionPart's default colour

// Colour vision for the palette tests: how a colour looks with a dichromacy (Machado et al. 2009,
// severity 1), and the CIEDE2000 difference of two colours
enum class Vision { Normal, Protanopia, Deuteranopia, Tritanopia };
sf::Color simulate(sf::Color color, Vision vision);
double deltaE2000(sf::Color a, sf::Color b);

// The active table's colours by their old names
inline const sf::Color& BACKGROUND = active.background;
inline const sf::Color& CANVAS = active.canvas;
inline const sf::Color& BAR = active.bar;
inline const sf::Color& BAR_DIMMED = active.barDimmed;
inline const sf::Color& COMPARE = active.compare;
inline const sf::Color& SWAP = active.swap;
inline const sf::Color& WRITE = active.write;
inline const sf::Color& PIVOT = active.pivot;
inline const sf::Color& SORTED = active.sorted;
inline const sf::Color& AUX = active.aux;
// What the call stack row under the mouse works on (the panels' accent colour)
inline const sf::Color& CALL_HOVER = active.callHover;
inline const sf::Color& CELL_OPEN = active.cellOpen;
inline const sf::Color& CELL_HEAVY = active.cellHeavy; // weight 9; lighter weights are mixed with CELL_OPEN
inline const sf::Color& CELL_WALL = active.cellWall;
inline const sf::Color& FRONTIER = active.frontier;
inline const sf::Color& VISITED = active.visited;
inline const sf::Color& FRONTIER_B = active.frontierB;
inline const sf::Color& VISITED_B = active.visitedB;
inline const sf::Color& SCANNED = active.scanned;
inline const sf::Color& PATH = active.path;
inline const sf::Color& START = active.start;
inline const sf::Color& GOAL = active.goal;
inline const sf::Color& CURRENT = active.current;
inline const sf::Color& TEXT = active.text;
inline const sf::Color& MUTED = active.muted;

// The ink colour (white on dark, near black on light) with an alpha: overlays, hover outlines
inline sf::Color ink(std::uint8_t alpha) {
	sf::Color c = active.ink;
	c.a = alpha;
	return c;
}

// Sizes of the panels around the drawing area, in pixels
inline constexpr float LEFT_PANEL_WIDTH = 330.f;
inline constexpr float RIGHT_PANEL_WIDTH = 420.f;
inline constexpr float PLAYBACK_HEIGHT = 112.f;
inline constexpr float CANVAS_MARGIN = 16.f;
inline constexpr float COLLAPSED_WIDTH = 62.f; // a hidden side panel leaves a strip of buttons

} // namespace theme
