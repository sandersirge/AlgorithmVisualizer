#include "gui/theme.hpp"

#include "core/settings.hpp"

#include <algorithm>
#include <charconv>
#include <cmath>
#include <iterator>
#include <numbers>
#include <utility>

namespace theme {
namespace {

// The standard palettes. Dark is deep indigo and slate, light a warm neutral; both have a tinted panel,
// a raised card surface, a periwinkle (dark) or indigo (light) accent with a teal second accent, and
// mark colours that keep their hues (darker where they sit on light surfaces). Text pairs reach WCAG AA
// (4.5:1) and control edges 3:1; tests/gui_logic_test.cpp checks them, and web/src/app/shared/theme.ts
// has the same tables (theme.spec.ts compares them with these).
constexpr Colors DARK{
    .background = hex(0x11131e),
    .canvas = hex(0x191c2b),
    .text = hex(0xe4e7f4),
    .muted = hex(0x9aa2c0),
    .ink = hex(0xffffff),
    .captionBg = hex(0x0d0f18),
    .bar = hex(0x6f84b6),
    .barDimmed = hex(0x3b4262),
    .compare = hex(0xf0c846),
    .swap = hex(0xeb5a50),
    .write = hex(0xf5963c),
    .pivot = hex(0xbe6eeb),
    .sorted = hex(0x5abe78),
    .aux = hex(0x5a96a0),
    .callHover = hex(0x8ea9ff),
    .cellOpen = hex(0x343a54),
    .cellHeavy = hex(0x966937),
    .cellWall = hex(0x0a0b12),
    .frontier = hex(0x3cafb9),
    .visited = hex(0x4669c8),
    .frontierB = hex(0xe69646),
    .visitedB = hex(0xaf5f3c),
    .scanned = hex(0x7d87af),
    .path = hex(0xfad750),
    .start = hex(0x50d26e),
    .goal = hex(0xeb4b55),
    .current = hex(0xffffff),
    .node = hex(0x434a6b),
    .edge = hex(0x6c718c),
    .rejected = hex(0x783e42),
    .edgeText = hex(0xd9ddee),
    .residual = hex(0xbec8e1),
    .redNode = hex(0xc83e3e),
    .blackNode = hex(0x222639),
    .emptySlot = hex(0x272c42),
    .lane = hex(0x1f2336),
    .laneDone = hex(0x1f3030),
    .gold = hex(0xf6c850),
    .panel = hex(0x161927),
    .panel2 = hex(0x1f2336),
    .frame = hex(0x252a40),
    .frameHover = hex(0x2f3552),
    .button = hex(0x2b314c),
    .header = hex(0x353f6b),
    .border = hex(0x323a58),
    .popup = hex(0x1e2235),
    .uiText = hex(0xe8eaf6),
    .uiMuted = hex(0xa0a8c8),
    .paragraph = hex(0xc9cee6),
    .accent = hex(0x8ea9ff),
    .accentDim = hex(0x3d4c8c),
    .tabSelected = hex(0x44549a),
    .warning = hex(0xf5b861),
    .danger = hex(0xa3343f),
    .success = hex(0x6fd394),
    .codeText = hex(0xced3ea),
    .lineNumber = hex(0x939bbb),
    .shell = hex(0x0e1019),
    .card = hex(0x1c2032),
    .borderStrong = hex(0x646f9c),
    .accent2 = hex(0x5fd4c4),
    .canvasEdge = hex(0x131523),
    .statusBar = hex(0x0e1019),
    .groups = {hex(0x5abe78), hex(0xe69646), hex(0x788ceb), hex(0xdc5a8c), hex(0x46b9c3), hex(0xc8be50),
               hex(0xaa6edc), hex(0x96c85a), hex(0xeb6e5a), hex(0x6eaaaa)},
    .series = {hex(0xeb6e5a), hex(0xf0c846), hex(0x5abe78), hex(0x46b9c3), hex(0x788ceb), hex(0xc878e6),
               hex(0xe69646), hex(0x96c85a), hex(0xdc5a8c), hex(0x6eaaaa)},
};
constexpr Colors LIGHT{
    .background = hex(0xede9e1),
    .canvas = hex(0xfdfcf9),
    .text = hex(0x211f1b),
    .muted = hex(0x5c574e),
    .ink = hex(0x14161c),
    .captionBg = hex(0xffffff),
    .bar = hex(0x96a2be),
    .barDimmed = hex(0xdcd7cc),
    .compare = hex(0xe2b014),
    .swap = hex(0xde483e),
    .write = hex(0xec8020),
    .pivot = hex(0xa050d7),
    .sorted = hex(0x2ea05a),
    .aux = hex(0x5a9aa4),
    .callHover = hex(0x3451c6),
    .cellOpen = hex(0xe6e1d6),
    .cellHeavy = hex(0xc4965f),
    .cellWall = hex(0x3d3a35),
    .frontier = hex(0x28aab4),
    .visited = hex(0x5073d7),
    .frontierB = hex(0xeb963c),
    .visitedB = hex(0xbe6941),
    .scanned = hex(0x969ec0),
    .path = hex(0xf0be14),
    .start = hex(0x28af55),
    .goal = hex(0xdc3746),
    .current = hex(0x14161c),
    .node = hex(0xd6d0c3),
    .edge = hex(0x9c9a9f),
    .rejected = hex(0xc88c91),
    .edgeText = hex(0x2c2925),
    .residual = hex(0x6e7896),
    .redNode = hex(0xd74646),
    .blackNode = hex(0x35322d),
    .emptySlot = hex(0xf1ede5),
    .lane = hex(0xece7de),
    .laneDone = hex(0xdef0e4),
    .gold = hex(0xb98a00),
    .panel = hex(0xf8f6f1),
    .panel2 = hex(0xeeeae2),
    .frame = hex(0xebe6dc),
    .frameHover = hex(0xe0d9cc),
    .button = hex(0xe6e0d4),
    .header = hex(0xd8dcf3),
    .border = hex(0xd9d2c4),
    .popup = hex(0xffffff),
    .uiText = hex(0x1d1b18),
    .uiMuted = hex(0x5c574f),
    .paragraph = hex(0x3a3631),
    .accent = hex(0x3451c6),
    .accentDim = hex(0xccd4f4),
    .tabSelected = hex(0xccd4f4),
    .warning = hex(0x985600),
    .danger = hex(0xf2c3c0),
    .success = hex(0x1d7a3a),
    .codeText = hex(0x2a2723),
    .lineNumber = hex(0x645e55),
    .shell = hex(0xfaf8f4),
    .card = hex(0xfffefb),
    .borderStrong = hex(0x8d8576),
    .accent2 = hex(0x0f7066),
    .canvasEdge = hex(0xf2eee6),
    .statusBar = hex(0xf4f1ea),
    .groups = {hex(0x2ea05a), hex(0xe6823c), hex(0x5a6ee6), hex(0xd2467d), hex(0x28a5b4), hex(0xb4aa32),
               hex(0x965ad2), hex(0x78b43c), hex(0xe65a46), hex(0x4b9696)},
    .series = {hex(0xdc5a46), hex(0xc89b00), hex(0x2ea05a), hex(0x1e9baa), hex(0x5a6ee6), hex(0xaa50d2),
               hex(0xe6823c), hex(0x6ea032), hex(0xd2467d), hex(0x4b9696)},
};

// The colour-blind palette: Okabe-Ito marks (Okabe & Ito 2008, "Color Universal Design"), the same in
// both looks. Marks shown together stay at least 10 CIEDE2000 apart under simulated protanopia,
// deuteranopia and tritanopia (tested). Marks that never meet share colours (write and the goal side's
// frontier, compare and path, ...); they also share their pattern.
constexpr Colors colourBlind(Colors c, bool dark) {
	c.compare = hex(0xf0e442);
	c.swap = hex(0xd55e00);
	c.write = hex(0xe69f00);
	c.pivot = hex(0xaa4499);
	c.sorted = hex(0x009e73);
	c.aux = hex(0x7f93a8);
	c.frontier = hex(0x56b4e9);
	c.visited = hex(0x0072b2);
	c.frontierB = hex(0xe69f00);
	c.visitedB = hex(0x8a4a12);
	c.scanned = hex(0xcc79a7);
	c.path = hex(0xf0e442);
	c.start = hex(0x009e73);
	c.goal = hex(0xd55e00);
	c.rejected = hex(0x994455);
	c.redNode = hex(0xd55e00);
	if (dark) {
		c.bar = hex(0x8c8c96); // neutral grey: the blue-grey bar is close to the pivot for protanopes
	}
	c.groups = {hex(0xe69f00), hex(0x56b4e9), hex(0x009e73), hex(0xf0e442), hex(0x0072b2),
	            hex(0xd55e00), hex(0xcc79a7), hex(0x999999), hex(0x44aa99), hex(0x882255)};
	c.series = c.groups;
	return c;
}

constexpr Colors DARK_COLOUR_BLIND = colourBlind(DARK, true);
constexpr Colors LIGHT_COLOUR_BLIND = colourBlind(LIGHT, false);

Look currentLook = Look::Dark;
Palette currentPalette = Palette::Standard;
bool patternsOn = false;
int currentTextSize = 100;
bool changed = false;

bool same(sf::Color a, sf::Color b) {
	return a.r == b.r && a.g == b.g && a.b == b.b;
}

// sRGB channel (0..255) to linear light
double linear(std::uint8_t channel) {
	double c = channel / 255.0;
	return c <= 0.04045 ? c / 12.92 : std::pow((c + 0.055) / 1.055, 2.4);
}

std::uint8_t encoded(double linearValue) {
	double c = std::clamp(linearValue, 0.0, 1.0);
	c = c <= 0.0031308 ? c * 12.92 : 1.055 * std::pow(c, 1.0 / 2.4) - 0.055;
	return static_cast<std::uint8_t>(std::lround(c * 255.0));
}

struct Lab {
	double l, a, b;
};

Lab toLab(sf::Color color) {
	double r = linear(color.r);
	double g = linear(color.g);
	double b = linear(color.b);
	// XYZ relative to the D65 white
	double x = (0.4124564 * r + 0.3575761 * g + 0.1804375 * b) / 0.95047;
	double y = 0.2126729 * r + 0.7151522 * g + 0.0721750 * b;
	double z = (0.0193339 * r + 0.1191920 * g + 0.9503041 * b) / 1.08883;
	auto f = [](double t) {
		return t > 216.0 / 24389.0 ? std::cbrt(t) : (24389.0 / 27.0 * t + 16.0) / 116.0;
	};
	return {116.0 * f(y) - 16.0, 500.0 * (f(x) - f(y)), 200.0 * (f(y) - f(z))};
}

} // namespace

Colors active = DARK;

const Colors& table(Look look, Palette palette) {
	if (look == Look::Dark) {
		return palette == Palette::Standard ? DARK : DARK_COLOUR_BLIND;
	}
	return palette == Palette::Standard ? LIGHT : LIGHT_COLOUR_BLIND;
}

Look look() {
	return currentLook;
}

Palette palette() {
	return currentPalette;
}

void set(Look look, Palette palette) {
	if (look != currentLook || palette != currentPalette) {
		changed = true;
	}
	currentLook = look;
	currentPalette = palette;
	active = table(look, palette);
}

bool patterns() {
	return patternsOn;
}

void setPatterns(bool on) {
	patternsOn = on;
}

int textSize() {
	return currentTextSize;
}

void setTextSize(int percent) {
	int size = std::clamp(percent, TEXT_SIZES[0], TEXT_SIZES[std::size(TEXT_SIZES) - 1]);
	if (size != currentTextSize) {
		changed = true;
	}
	currentTextSize = size;
}

bool takeChange() {
	return std::exchange(changed, false);
}

std::string_view lookId(Look look) {
	return look == Look::Light ? "light" : "dark";
}

bool lookFromId(std::string_view id, Look& out) {
	if (id == "dark" || id == "light") {
		out = id == "light" ? Look::Light : Look::Dark;
		return true;
	}
	return false;
}

std::string_view paletteId(Palette palette) {
	return palette == Palette::ColourBlind ? "colour-blind" : "standard";
}

bool paletteFromId(std::string_view id, Palette& out) {
	if (id == "standard" || id == "colour-blind") {
		out = id == "colour-blind" ? Palette::ColourBlind : Palette::Standard;
		return true;
	}
	return false;
}

void loadSettings(const Settings& settings) {
	Look look = Look::Dark;
	Palette palette = Palette::Standard;
	(void)lookFromId(settings.getString("app.theme", "dark"), look);
	(void)paletteFromId(settings.getString("app.palette", "standard"), palette);
	set(look, palette);
	setPatterns(settings.getBool("app.patterns", false));
	setTextSize(static_cast<int>(settings.getInt("app.text_size", 100, TEXT_SIZES[0], TEXT_SIZES[2])));
}

void saveSettings(Settings& settings) {
	settings.set("app.theme", lookId(currentLook));
	settings.set("app.palette", paletteId(currentPalette));
	settings.setBool("app.patterns", patternsOn);
	settings.setInt("app.text_size", currentTextSize);
}

bool isOption(std::string_view name) {
	return name == "theme" || name == "palette" || name == "patterns" || name == "text_size";
}

bool setOption(std::string_view name, std::string_view value) {
	if (name == "theme") {
		Look look = Look::Dark;
		if (!lookFromId(value, look)) {
			return false;
		}
		set(look, currentPalette);
		return true;
	}
	if (name == "palette") {
		Palette palette = Palette::Standard;
		if (!paletteFromId(value, palette)) {
			return false;
		}
		set(currentLook, palette);
		return true;
	}
	if (name == "patterns") {
		if (value != "on" && value != "off") {
			return false;
		}
		setPatterns(value == "on");
		return true;
	}
	if (name == "text_size") {
		int percent = 0;
		auto [end, error] = std::from_chars(value.data(), value.data() + value.size(), percent);
		if (error != std::errc{} || end != value.data() + value.size() ||
		    std::ranges::find(TEXT_SIZES, percent) == std::end(TEXT_SIZES)) {
			return false;
		}
		setTextSize(percent);
		return true;
	}
	return false;
}

Pattern patternOf(sf::Color mark) {
	if (!patternsOn) {
		return Pattern::None;
	}
	// One pattern per colour: in the colour-blind palette marks that share a colour share it too
	const Colors& c = active;
	const std::pair<sf::Color, Pattern> patterns[] = {
	    {c.compare, Pattern::Dots},     {c.path, Pattern::Dots},          {c.swap, Pattern::Cross},
	    {c.goal, Pattern::Cross},       {c.redNode, Pattern::Cross},      {c.write, Pattern::Hatch},
	    {c.frontierB, Pattern::Hatch},  {c.pivot, Pattern::Vertical},     {c.sorted, Pattern::Horizontal},
	    {c.start, Pattern::Horizontal}, {c.frontier, Pattern::BackHatch}, {c.visited, Pattern::Vertical},
	    {c.visitedB, Pattern::Grid},    {c.scanned, Pattern::Grid},
	};
	for (const auto& [colour, pattern] : patterns) {
		if (same(colour, mark)) {
			return pattern;
		}
	}
	return Pattern::None;
}

Stroke strokeOf(sf::Color mark) {
	if (!patternsOn) {
		return Stroke::Solid;
	}
	if (same(mark, active.frontier)) {
		return Stroke::Dashed;
	}
	return same(mark, active.rejected) ? Stroke::Dotted : Stroke::Solid;
}

double luminance(sf::Color color) {
	return 0.2126 * linear(color.r) + 0.7152 * linear(color.g) + 0.0722 * linear(color.b);
}

double contrast(sf::Color a, sf::Color b) {
	double la = luminance(a);
	double lb = luminance(b);
	return (std::max(la, lb) + 0.05) / (std::min(la, lb) + 0.05);
}

sf::Color readable(sf::Color text, sf::Color background, double ratio) {
	if (contrast(text, background) >= ratio) {
		return text;
	}
	// Towards black on a light background, towards white on a dark one: the smallest step that reaches
	// the ratio (bisection; contrast grows with the step)
	sf::Color end = luminance(background) > 0.18 ? sf::Color::Black : sf::Color::White;
	auto mixed = [&](double t) {
		auto channel = [t](std::uint8_t a, std::uint8_t b) {
			return static_cast<std::uint8_t>(std::lround(a + (b - a) * t));
		};
		return sf::Color{channel(text.r, end.r), channel(text.g, end.g), channel(text.b, end.b), text.a};
	};
	double lo = 0.0;
	double hi = 1.0;
	for (int i = 0; i < 20; i++) {
		double mid = (lo + hi) / 2.0;
		(contrast(mixed(mid), background) >= ratio ? hi : lo) = mid;
	}
	return mixed(hi);
}

sf::Color textOn(sf::Color fill) {
	return contrast(sf::Color::Black, fill) >= contrast(sf::Color::White, fill) ? sf::Color::Black
	                                                                            : sf::Color::White;
}

sf::Color captionColor(sf::Color color, sf::Color background, sf::Color plain) {
	if (same(color, DEFAULT_CAPTION)) {
		return plain;
	}
	return readable(color, background);
}

sf::Color simulate(sf::Color color, Vision vision) {
	// Machado, Oliveira & Fernandes (2009), severity 1.0, applied to linear RGB
	static constexpr double MATRICES[3][3][3] = {
	    {{0.152286, 1.052583, -0.204868}, {0.114503, 0.786281, 0.099216}, {-0.003882, -0.048116, 1.051998}},
	    {{0.367322, 0.860646, -0.227968}, {0.280085, 0.672501, 0.047413}, {-0.011820, 0.042940, 0.968881}},
	    {{1.255528, -0.076749, -0.178779}, {-0.078411, 0.930809, 0.147602}, {0.004733, 0.691367, 0.303900}},
	};
	if (vision == Vision::Normal) {
		return color;
	}
	const auto& m = MATRICES[static_cast<int>(vision) - 1];
	double rgb[3] = {linear(color.r), linear(color.g), linear(color.b)};
	std::uint8_t out[3];
	for (int i = 0; i < 3; i++) {
		out[i] = encoded(m[i][0] * rgb[0] + m[i][1] * rgb[1] + m[i][2] * rgb[2]);
	}
	return {out[0], out[1], out[2], color.a};
}

double deltaE2000(sf::Color first, sf::Color second) {
	// Sharma, Wu & Dalal (2005), "The CIEDE2000 color-difference formula"
	using std::numbers::pi;
	auto radians = [](double degrees) { return degrees * pi / 180.0; };
	auto degrees = [](double r) { return r * 180.0 / pi; };
	Lab x = toLab(first);
	Lab y = toLab(second);
	double c1 = std::hypot(x.a, x.b);
	double c2 = std::hypot(y.a, y.b);
	double cMean7 = std::pow((c1 + c2) / 2.0, 7.0);
	double g = 0.5 * (1.0 - std::sqrt(cMean7 / (cMean7 + std::pow(25.0, 7.0))));
	double a1 = (1.0 + g) * x.a;
	double a2 = (1.0 + g) * y.a;
	double cp1 = std::hypot(a1, x.b);
	double cp2 = std::hypot(a2, y.b);
	auto hue = [&](double b, double a) {
		double h = degrees(std::atan2(b, a));
		return h < 0.0 ? h + 360.0 : h;
	};
	double h1 = cp1 == 0.0 ? 0.0 : hue(x.b, a1);
	double h2 = cp2 == 0.0 ? 0.0 : hue(y.b, a2);
	double dL = y.l - x.l;
	double dC = cp2 - cp1;
	double dh = 0.0;
	if (cp1 * cp2 != 0.0) {
		dh = h2 - h1;
		dh += dh > 180.0 ? -360.0 : dh < -180.0 ? 360.0 : 0.0;
	}
	double dH = 2.0 * std::sqrt(cp1 * cp2) * std::sin(radians(dh / 2.0));
	double lMean = (x.l + y.l) / 2.0;
	double cMean = (cp1 + cp2) / 2.0;
	double hMean = h1 + h2;
	if (cp1 * cp2 != 0.0) {
		hMean = std::abs(h1 - h2) <= 180.0 ? (h1 + h2) / 2.0
		        : h1 + h2 < 360.0          ? (h1 + h2 + 360.0) / 2.0
		                                   : (h1 + h2 - 360.0) / 2.0;
	}
	double t = 1.0 - 0.17 * std::cos(radians(hMean - 30.0)) + 0.24 * std::cos(radians(2.0 * hMean)) +
	           0.32 * std::cos(radians(3.0 * hMean + 6.0)) - 0.20 * std::cos(radians(4.0 * hMean - 63.0));
	double theta = 30.0 * std::exp(-std::pow((hMean - 275.0) / 25.0, 2.0));
	double cMean7p = std::pow(cMean, 7.0);
	double rc = 2.0 * std::sqrt(cMean7p / (cMean7p + std::pow(25.0, 7.0)));
	double sl =
	    1.0 + 0.015 * (lMean - 50.0) * (lMean - 50.0) / std::sqrt(20.0 + (lMean - 50.0) * (lMean - 50.0));
	double sc = 1.0 + 0.045 * cMean;
	double sh = 1.0 + 0.015 * cMean * t;
	double rt = -std::sin(radians(2.0 * theta)) * rc;
	double l = dL / sl;
	double c = dC / sc;
	double h = dH / sh;
	return std::sqrt(l * l + c * c + h * h + rt * c * h);
}

float tokens::easeOut(float t) {
	t = std::clamp(t, 0.f, 1.f);
	// The cubic Bezier from (0, 0) to (1, 1) through the two control points, as CSS draws it: find the
	// curve parameter whose x is t (Newton, then bisection), and return its y
	auto bezier = [](float a, float b, float u) {
		float v = 1.f - u;
		return 3.f * v * v * u * a + 3.f * v * u * u * b + u * u * u;
	};
	auto slope = [](float a, float b, float u) {
		float v = 1.f - u;
		return 3.f * v * v * a + 6.f * v * u * (b - a) + 3.f * u * u * (1.f - b);
	};
	const float x1 = EASE_OUT[0], y1 = EASE_OUT[1], x2 = EASE_OUT[2], y2 = EASE_OUT[3];
	float u = t;
	for (int i = 0; i < 8; i++) {
		float error = bezier(x1, x2, u) - t;
		float d = slope(x1, x2, u);
		if (std::abs(error) < 1e-5f) {
			return bezier(y1, y2, u);
		}
		if (std::abs(d) < 1e-6f) {
			break;
		}
		u = std::clamp(u - error / d, 0.f, 1.f);
	}
	float lo = 0.f, hi = 1.f;
	u = t;
	for (int i = 0; i < 30; i++) {
		if (bezier(x1, x2, u) < t) {
			lo = u;
		} else {
			hi = u;
		}
		u = (lo + hi) / 2.f;
	}
	return bezier(y1, y2, u);
}

} // namespace theme
