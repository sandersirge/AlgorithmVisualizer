#include "gui/ui.hpp"

#include "gui/patterns.hpp"
#include "gui/scale.hpp"
#include "gui/theme.hpp"

#include <algorithm>
#include <array>
#include <cctype>
#include <cmath>
#include <cstdarg>
#include <cstdint>
#include <format>
#include <fstream>
#include <unordered_map>

namespace ui {
using scale::px;
namespace tokens = theme::tokens;

namespace {

Fonts currentFonts;

ImU32 u32(ImVec4 color, float alpha = 1.f) {
	return ImGui::ColorConvertFloat4ToU32({color.x, color.y, color.z, color.w * alpha});
}

ImVec4 toVec4(sf::Color color) {
	return {color.r / 255.f, color.g / 255.f, color.b / 255.f, color.a / 255.f};
}

Ink inkOf(const theme::Colors& c) {
	return {.accent = toVec4(c.accent),
	        .muted = toVec4(c.uiMuted),
	        .warning = toVec4(c.warning),
	        .text = toVec4(c.uiText),
	        .strong = toVec4(theme::textOn(c.panel)),
	        .danger = toVec4(c.danger),
	        .success = toVec4(c.success),
	        .code = toVec4(c.codeText),
	        .lineNumber = toVec4(c.lineNumber),
	        .accent2 = toVec4(c.accent2)};
}

// Pushes a font when it was loaded
struct FontScope {
	explicit FontScope(ImFont* font) : pushed(font != nullptr) {
		if (pushed) {
			ImGui::PushFont(font);
		}
	}
	~FontScope() {
		if (pushed) {
			ImGui::PopFont();
		}
	}
	FontScope(const FontScope&) = delete;
	FontScope& operator=(const FontScope&) = delete;
	bool pushed;
};

// The padding inside cards (the web app's .card)
ImVec2 cardPadding() {
	return {px(tokens::SPACE_3), px(tokens::SPACE_2)};
}

// A rounded child window that grows with its content: a card (the second panel colour with a border,
// as the web app's step card and code boxes), or tinted for notes
bool beginCard(const char* id, const ImVec4* tint = nullptr) {
	if (tint) {
		ImGui::PushStyleColor(ImGuiCol_ChildBg, ImVec4{tint->x, tint->y, tint->z, 0.10f});
		ImGui::PushStyleColor(ImGuiCol_Border, ImVec4{tint->x, tint->y, tint->z, 0.35f});
	} else {
		ImGui::PushStyleColor(ImGuiCol_ChildBg, toVec4(theme::colors().panel2));
		ImGui::PushStyleColor(ImGuiCol_Border, toVec4(theme::colors().border));
	}
	ImGui::PushStyleVar(ImGuiStyleVar_ChildRounding, px(tokens::RADIUS_CARD));
	ImGui::PushStyleVar(ImGuiStyleVar_WindowPadding, cardPadding());
	return ImGui::BeginChild(id, ImVec2{0.f, 0.f},
	                         ImGuiChildFlags_AutoResizeY | ImGuiChildFlags_AlwaysUseWindowPadding |
	                             ImGuiChildFlags_Borders);
}

void endCard() {
	ImGui::EndChild();
	ImGui::PopStyleVar(2);
	ImGui::PopStyleColor(2);
}

// The motion state: eased fades per item, advanced once per frame
struct Fade {
	float t = 0.f;
	bool target = false;
	int seen = 0;
};
bool reduced = false;
std::unordered_map<ImGuiID, Fade> hovers;
std::unordered_map<ImGuiID, Fade> appearing;
int tickedFrame = -1;

void tick() {
	int frame = ImGui::GetFrameCount();
	if (frame == tickedFrame) {
		return;
	}
	tickedFrame = frame;
	float ms = ImGui::GetIO().DeltaTime * 1000.f;
	auto advance = [&](std::unordered_map<ImGuiID, Fade>& fades, float duration) {
		for (auto it = fades.begin(); it != fades.end();) {
			Fade& f = it->second;
			if (f.seen < frame - 1) {
				it = fades.erase(it); // not drawn last frame
				continue;
			}
			float step = reduced ? 1.f : ms / duration;
			f.t = f.target ? std::min(1.f, f.t + step) : std::max(0.f, f.t - step);
			++it;
		}
	};
	advance(hovers, tokens::MOTION_FAST);
	advance(appearing, tokens::MOTION_BASE);
}

// Big-endian numbers of a font file
std::uint32_t readBig(std::ifstream& in, std::streamoff offset, int bytes) {
	std::array<unsigned char, 4> b{};
	in.seekg(offset);
	in.read(reinterpret_cast<char*>(b.data()), bytes);
	std::uint32_t value = 0;
	for (int i = 0; i < bytes; i++) {
		value = value << 8 | b[static_cast<std::size_t>(i)];
	}
	return in ? value : 0;
}

} // namespace

float fontPixels(const char* path, float em) {
	// ImGui (stb_truetype) sizes a font by ascent - descent of its hhea table; CSS by its em
	std::ifstream in(path, std::ios::binary);
	std::streamoff font = 0;
	if (readBig(in, 0, 4) == 0x74746366) { // "ttcf": a collection, its first font
		font = readBig(in, 12, 4);
	}
	auto tables = static_cast<int>(readBig(in, font + 4, 2));
	std::uint32_t head = 0;
	std::uint32_t hhea = 0;
	for (int i = 0; i < tables && i < 64; i++) {
		std::streamoff record = font + 12 + 16 * i;
		std::uint32_t tag = readBig(in, record, 4);
		if (tag == 0x68656164) { // "head"
			head = readBig(in, record + 8, 4);
		} else if (tag == 0x68686561) { // "hhea"
			hhea = readBig(in, record + 8, 4);
		}
	}
	auto unitsPerEm = static_cast<float>(head ? readBig(in, head + 18, 2) : 0);
	auto ascent = static_cast<float>(static_cast<std::int16_t>(hhea ? readBig(in, hhea + 4, 2) : 0));
	auto descent = static_cast<float>(static_cast<std::int16_t>(hhea ? readBig(in, hhea + 6, 2) : 0));
	float ratio = unitsPerEm > 0.f && ascent - descent > 0.f ? (ascent - descent) / unitsPerEm : 0.f;
	// Unreadable: a typical UI font's ratio
	return em * (ratio > 0.5f && ratio < 3.f ? ratio : 1.3f);
}

void setReducedMotion(bool on) {
	reduced = on;
}

bool reducedMotion() {
	return reduced;
}

float hoverAmount(ImGuiID id) {
	tick();
	Fade& f = hovers[id];
	f.seen = ImGui::GetFrameCount();
	return theme::tokens::easeOut(f.t);
}

void hoverDone(ImGuiID id, bool hovered) {
	if (auto it = hovers.find(id); it != hovers.end()) {
		it->second.target = hovered;
	}
}

float appear(ImGuiID id, bool open) {
	tick();
	if (!open) {
		appearing.erase(id);
		return 0.f;
	}
	auto [it, added] = appearing.try_emplace(id);
	it->second.seen = ImGui::GetFrameCount();
	it->second.target = true;
	return reduced ? 1.f : theme::tokens::easeOut(it->second.t);
}

ImVec4 mix(ImVec4 a, ImVec4 b, float t) {
	return {a.x + (b.x - a.x) * t, a.y + (b.y - a.y) * t, a.z + (b.z - a.z) * t, a.w + (b.w - a.w) * t};
}

void setFonts(const Fonts& fonts) {
	currentFonts = fonts;
}

const Fonts& fonts() {
	return currentFonts;
}

Ink ink = inkOf(theme::colors());

ImVec4 markText(sf::Color color) {
	return toVec4(theme::readable(color, theme::colors().panel));
}

void applyTheme() {
	const theme::Colors& t = theme::colors();
	bool light = theme::look() == theme::Look::Light;
	ink = inkOf(t);
	ImGuiStyle& style = ImGui::GetStyle();
	style = ImGuiStyle{}; // from scratch: this runs again when the interface scale or the theme changes
	if (light) {
		ImGui::StyleColorsLight(&style);
	} else {
		ImGui::StyleColorsDark(&style);
	}
	// The design tokens (gui/theme.hpp), as the web app's styles.scss uses them
	using namespace theme::tokens;
	style.WindowPadding = ImVec2{SPACE_4, SPACE_3};
	// Controls are CONTROL_HEIGHT tall: the body font's line is about 4/3 of its em
	style.FramePadding = ImVec2{SPACE_3, std::round((CONTROL_HEIGHT - FONT_BODY * 4.f / 3.f) / 2.f)};
	style.ItemSpacing = ImVec2{SPACE_2, SPACE_2};
	style.ItemInnerSpacing = ImVec2{SPACE_2, SPACE_1};
	style.CellPadding = ImVec2{SPACE_2, SPACE_1};
	style.ScrollbarSize = 10.f;
	style.GrabMinSize = SPACE_3;
	style.WindowRounding = 0.f;
	style.ChildRounding = RADIUS_CARD;
	style.FrameRounding = RADIUS_CONTROL;
	style.PopupRounding = RADIUS_CARD;
	style.GrabRounding = RADIUS_CHIP;
	style.TabRounding = RADIUS_CONTROL;
	style.ScrollbarRounding = RADIUS_CONTROL;
	style.WindowBorderSize = 0.f;
	style.PopupBorderSize = BORDER;
	style.FrameBorderSize = BORDER; // buttons and fields have an edge, as on the web
	style.SeparatorTextBorderSize = BORDER;
	style.DisabledAlpha = 0.5f; // the web app's disabled opacity

	ImVec4* c = style.Colors;
	const ImVec4 frame = toVec4(t.frame);
	const ImVec4 frameHover = toVec4(t.frameHover);
	const ImVec4 accentDim = toVec4(t.accentDim);
	c[ImGuiCol_Text] = ink.text;
	c[ImGuiCol_TextDisabled] = MUTED;
	c[ImGuiCol_WindowBg] = toVec4(t.panel);
	c[ImGuiCol_ChildBg] = ImVec4{0.f, 0.f, 0.f, 0.f};
	c[ImGuiCol_PopupBg] = toVec4(t.popup);
	// Control edges reach 3:1 against the panels (fields, sliders, buttons; the web app's controls too)
	c[ImGuiCol_Border] = toVec4(t.borderStrong);
	c[ImGuiCol_FrameBg] = frame;
	// Hovered and pressed fields lean towards the accent
	c[ImGuiCol_FrameBgHovered] = mix(frameHover, ACCENT, 0.08f);
	c[ImGuiCol_FrameBgActive] = mix(frameHover, ACCENT, 0.16f);
	c[ImGuiCol_Button] = buttonColour(ButtonKind::Secondary, false);
	c[ImGuiCol_ButtonHovered] = buttonColour(ButtonKind::Secondary, true);
	c[ImGuiCol_ButtonActive] = toVec4(t.tabSelected);
	c[ImGuiCol_Header] = toVec4(t.header);
	c[ImGuiCol_HeaderHovered] = accentDim;
	c[ImGuiCol_HeaderActive] = accentDim;
	c[ImGuiCol_CheckMark] = ACCENT;
	// The slider's value is drawn over the grab: a half-transparent grab keeps the text readable in both
	// themes (light text on a solid light-blue grab was not)
	c[ImGuiCol_SliderGrab] = ImVec4{ACCENT.x, ACCENT.y, ACCENT.z, 0.5f};
	c[ImGuiCol_SliderGrabActive] = ImVec4{ACCENT.x, ACCENT.y, ACCENT.z, 0.7f};
	c[ImGuiCol_Separator] = toVec4(t.border);
	c[ImGuiCol_Tab] = frame;
	c[ImGuiCol_TabHovered] = accentDim;
	c[ImGuiCol_TabSelected] = toVec4(t.tabSelected);
	c[ImGuiCol_TabSelectedOverline] = ACCENT;
	c[ImGuiCol_TableHeaderBg] = frame;
	c[ImGuiCol_TableBorderStrong] = toVec4(t.border);
	c[ImGuiCol_TableBorderLight] = toVec4(t.frame);
	c[ImGuiCol_ScrollbarBg] = ImVec4{0.f, 0.f, 0.f, 0.f};
	c[ImGuiCol_ScrollbarGrab] = toVec4(t.borderStrong);
	c[ImGuiCol_ScrollbarGrabHovered] = ACCENT;
	c[ImGuiCol_ScrollbarGrabActive] = ACCENT;
	c[ImGuiCol_PlotHistogram] = accentDim; // progress bars
	c[ImGuiCol_NavCursor] = ACCENT;        // the keyboard focus frame
	c[ImGuiCol_ModalWindowDimBg] = light ? ImVec4{0.2f, 0.22f, 0.28f, 0.35f} : ImVec4{0.f, 0.f, 0.f, 0.55f};
	style.ScaleAllSizes(scale::factor());
}

ImVec4 buttonColour(ButtonKind kind, bool hovered) {
	const theme::Colors& t = theme::colors();
	switch (kind) {
	case ButtonKind::Primary:
		// Hovered: a little towards the strongest text colour (lighter on dark, darker on light)
		return hovered ? mix(toVec4(t.accent), toVec4(theme::textOn(t.panel)), 0.15f) : toVec4(t.accent);
	case ButtonKind::Danger:
		// Hovered: towards the panel, which keeps its text readable
		return hovered ? mix(toVec4(t.danger), toVec4(t.panel), 0.25f) : toVec4(t.danger);
	case ButtonKind::Secondary:
		break;
	}
	return hovered ? toVec4(t.accentDim) : toVec4(t.button);
}

void tooltip(const char* text) {
	if (ImGui::IsItemHovered(ImGuiHoveredFlags_ForTooltip)) {
		FontScope font(currentFonts.body);
		ImGui::SetTooltip("%s", text);
	}
}

bool button(const char* label, ImVec2 size, ButtonKind kind, const char* tip) {
	ImGuiID id = ImGui::GetID(label);
	ImVec4 colour = mix(buttonColour(kind, false), buttonColour(kind, true), hoverAmount(id));
	ImGui::PushStyleColor(ImGuiCol_Button, colour);
	ImGui::PushStyleColor(ImGuiCol_ButtonHovered, colour); // the fade replaces ImGui's instant change
	int pushed = 2;
	if (kind != ButtonKind::Secondary) {
		ImGui::PushStyleColor(ImGuiCol_ButtonActive, buttonColour(kind, true));
		const theme::Colors& t = theme::colors();
		ImGui::PushStyleColor(ImGuiCol_Text,
		                      toVec4(kind == ButtonKind::Primary ? theme::textOn(t.accent) : t.uiText));
		ImGui::PushStyleColor(ImGuiCol_Border, colour);
		pushed += 3;
	}
	bool clicked = ImGui::Button(label, size);
	hoverDone(id, ImGui::IsItemHovered());
	ImGui::PopStyleColor(pushed);
	if (tip) {
		tooltip(tip);
	}
	return clicked;
}

int tabs(const char* id, const std::vector<const char*>& names, int selected) {
	const theme::Colors& t = theme::colors();
	ImGui::PushID(id);
	ImDrawList* draw = ImGui::GetWindowDrawList();
	float avail = ImGui::GetContentRegionAvail().x;
	float text = 0.f;
	for (const char* name : names) {
		text += ImGui::CalcTextSize(name).x;
	}
	// The padding beside each name shrinks when the panel is narrow
	auto count = static_cast<float>(std::max<std::size_t>(1, names.size()));
	float pad = std::clamp((avail - text) / (2.f * count), px(tokens::SPACE_1), px(tokens::SPACE_3));
	float height = ImGui::GetFrameHeight() + px(tokens::SPACE_1);
	ImVec2 origin = ImGui::GetCursorScreenPos();
	float underline = px(tokens::FOCUS_RING);
	draw->AddLine({origin.x, origin.y + height - px(tokens::BORDER) / 2.f},
	              {origin.x + avail, origin.y + height - px(tokens::BORDER) / 2.f}, u32(toVec4(t.border)),
	              px(tokens::BORDER));
	int clicked = -1;
	float x = origin.x;
	for (int i = 0; i < static_cast<int>(names.size()); i++) {
		const char* name = names[static_cast<std::size_t>(i)];
		float width = ImGui::CalcTextSize(name).x + 2.f * pad;
		ImGui::SetCursorScreenPos({x, origin.y});
		if (ImGui::InvisibleButton(name, {width, height})) {
			clicked = i;
		}
		bool hovered = ImGui::IsItemHovered();
		float hover = hoverAmount(ImGui::GetItemID());
		hoverDone(ImGui::GetItemID(), hovered);
		bool on = i == selected;
		ImVec4 colour = on ? toVec4(t.uiText) : mix(MUTED, toVec4(t.uiText), hover);
		float textY = origin.y + (height - ImGui::GetTextLineHeight()) / 2.f;
		draw->AddText({x + pad, textY}, u32(colour), name);
		if (on) {
			draw->AddRectFilled({x, origin.y + height - underline}, {x + width, origin.y + height},
			                    u32(ACCENT));
		}
		x += width;
	}
	ImGui::SetCursorScreenPos(origin);
	ImGui::Dummy({avail, height});
	ImGui::PopID();
	return clicked;
}

int segmented(const char* id, std::initializer_list<const char*> labels, int selected,
              std::initializer_list<const char*> tooltips, float width) {
	const theme::Colors& t = theme::colors();
	ImGui::PushID(id);
	int clicked = -1;
	int n = std::max(1, static_cast<int>(labels.size()));
	float total = width > 0.f ? width : ImGui::GetContentRegionAvail().x;
	float height = ImGui::GetFrameHeight();
	float inset = px(tokens::SPACE_1) / 2.f;
	ImVec2 p = ImGui::GetCursorScreenPos();
	ImDrawList* draw = ImGui::GetWindowDrawList();
	draw->AddRectFilled(p, {p.x + total, p.y + height}, u32(toVec4(t.panel2)), px(tokens::RADIUS_CONTROL));
	draw->AddRect(p, {p.x + total, p.y + height}, u32(toVec4(t.border)), px(tokens::RADIUS_CONTROL), 0,
	              px(tokens::BORDER));
	float segment = (total - 2.f * inset) / static_cast<float>(n);
	ImGui::PushStyleVar(ImGuiStyleVar_FrameRounding, px(tokens::RADIUS_CHIP));
	ImGui::PushStyleVar(ImGuiStyleVar_FrameBorderSize, 0.f);
	ImGui::PushStyleVar(ImGuiStyleVar_FramePadding, ImVec2{px(tokens::SPACE_1), 0.f});
	int i = 0;
	for (const char* label : labels) {
		ImGui::SetCursorScreenPos({p.x + inset + segment * static_cast<float>(i), p.y + inset});
		ImGuiID item = ImGui::GetID(label);
		float hover = hoverAmount(item);
		bool on = i == selected;
		ImVec4 idle = toVec4(t.panel2);
		ImVec4 fill = on ? toVec4(t.tabSelected)
		                 : mix(ImVec4{idle.x, idle.y, idle.z, 0.f}, toVec4(t.frameHover), hover);
		ImGui::PushStyleColor(ImGuiCol_Button, fill);
		ImGui::PushStyleColor(ImGuiCol_ButtonHovered, fill);
		ImGui::PushStyleColor(ImGuiCol_ButtonActive, toVec4(t.tabSelected));
		ImGui::PushStyleColor(ImGuiCol_Text, on ? toVec4(t.uiText) : mix(MUTED, toVec4(t.uiText), hover));
		if (ImGui::Button(label, {segment, height - 2.f * inset})) {
			clicked = i;
		}
		hoverDone(item, ImGui::IsItemHovered());
		ImGui::PopStyleColor(4);
		if (static_cast<std::size_t>(i) < tooltips.size()) {
			tooltip(tooltips.begin()[i]);
		}
		i++;
	}
	ImGui::PopStyleVar(3);
	ImGui::SetCursorScreenPos(p);
	ImGui::Dummy({total, height});
	ImGui::PopID();
	return clicked;
}

void viewSettings() {
	auto choice = [](const char* id, const char* label, bool selected) {
		ImGui::SameLine();
		bool clicked = ui::radioButton(std::format("{}##{}", label, id).c_str(), selected);
		return clicked && !selected;
	};
	float labelWidth = px(110.f);
	ImGui::AlignTextToFramePadding();
	ImGui::TextUnformatted("Theme");
	ImGui::SameLine(labelWidth);
	ImGui::Dummy({0.f, 0.f});
	if (choice("theme", "Dark", theme::look() == theme::Look::Dark)) {
		theme::set(theme::Look::Dark, theme::palette());
	}
	if (choice("theme", "Light", theme::look() == theme::Look::Light)) {
		theme::set(theme::Look::Light, theme::palette());
	}
	ImGui::AlignTextToFramePadding();
	ImGui::TextUnformatted("Palette");
	ImGui::SameLine(labelWidth);
	ImGui::Dummy({0.f, 0.f});
	if (choice("palette", "Standard", theme::palette() == theme::Palette::Standard)) {
		theme::set(theme::look(), theme::Palette::Standard);
	}
	if (choice("palette", "Colour-blind safe", theme::palette() == theme::Palette::ColourBlind)) {
		theme::set(theme::look(), theme::Palette::ColourBlind);
	}
	ImGui::AlignTextToFramePadding();
	ImGui::TextUnformatted("Text size");
	ImGui::SameLine(labelWidth);
	ImGui::Dummy({0.f, 0.f});
	for (int size : theme::TEXT_SIZES) {
		if (choice("text", std::format("{}%", size).c_str(), theme::textSize() == size)) {
			theme::setTextSize(size);
		}
	}
	bool patterns = theme::patterns();
	if (ui::checkbox("Patterns as well as colours", &patterns)) {
		theme::setPatterns(patterns);
	}
	ImGui::SetItemTooltip("Hatching and dots inside marked bars, cells and nodes; dashed and dotted edges");
}

void section(const char* title) {
	// As the web app's section h3: SPACE_4 above, semibold capitals in the second accent spaced 0.08 em
	// apart, SPACE_1 down to a rule in the border colour, SPACE_2 below it
	ImGui::Dummy(ImVec2{0.f, px(tokens::SPACE_4) - 2.f * ImGui::GetStyle().ItemSpacing.y});
	FontScope font(currentFonts.section ? currentFonts.section : currentFonts.small);
	ImDrawList* draw = ImGui::GetWindowDrawList();
	ImVec2 p = ImGui::GetCursorScreenPos();
	float width = ImGui::GetContentRegionAvail().x;
	float tracking = 0.08f * px(tokens::FONT_SECTION) * theme::textScale();
	float x = p.x;
	for (const char* c = title; *c; c++) {
		char upper[2] = {static_cast<char>(std::toupper(static_cast<unsigned char>(*c))), 0};
		draw->AddText({x, p.y}, u32(ACCENT2), upper);
		x += ImGui::CalcTextSize(upper).x + tracking;
	}
	float line = p.y + ImGui::GetTextLineHeight() + px(tokens::SPACE_1);
	draw->AddLine({p.x, line}, {p.x + width, line}, u32(toVec4(theme::colors().border)), px(tokens::BORDER));
	ImGui::Dummy(ImVec2{width, line - p.y + px(tokens::BORDER)});
}

void title(std::string_view name, std::string_view tag) {
	{
		FontScope font(currentFonts.heading);
		ImGui::TextUnformatted(name.data(), name.data() + name.size());
	}
	if (!tag.empty()) {
		// A chip, as the web app's .chip
		FontScope font(currentFonts.small);
		std::string text(tag);
		ImVec2 size = ImGui::CalcTextSize(text.c_str());
		ImVec2 p = ImGui::GetCursorScreenPos();
		ImVec2 pad{px(tokens::SPACE_2), px(tokens::SPACE_1) / 2.f};
		ImGui::GetWindowDrawList()->AddRectFilled(p, {p.x + size.x + 2.f * pad.x, p.y + size.y + 2.f * pad.y},
		                                          u32(toVec4(theme::colors().accentDim)),
		                                          px(tokens::RADIUS_CHIP));
		ImGui::SetCursorScreenPos({p.x + pad.x, p.y + pad.y});
		ImGui::TextUnformatted(text.c_str());
		ImGui::SetCursorScreenPos({p.x, p.y + size.y + 2.f * pad.y + px(tokens::SPACE_1)});
		ImGui::Dummy(ImVec2{0.f, 0.f});
	}
}

void paragraph(std::string_view text) {
	ImGui::PushStyleColor(ImGuiCol_Text, toVec4(theme::colors().paragraph));
	ImGui::PushTextWrapPos(0.f);
	ImGui::TextUnformatted(text.data(), text.data() + text.size());
	ImGui::PopTextWrapPos();
	ImGui::PopStyleColor();
}

void hint(const char* format, ...) {
	FontScope font(currentFonts.small);
	ImGui::PushStyleColor(ImGuiCol_Text, MUTED);
	ImGui::PushTextWrapPos(0.f);
	va_list args;
	va_start(args, format);
	ImGui::TextV(format, args);
	va_end(args);
	ImGui::PopTextWrapPos();
	ImGui::PopStyleColor();
}

void note(std::string_view text, ImVec4 color) {
	ImGui::PushID(text.data(), text.data() + text.size());
	if (beginCard("note", &color)) {
		ImGui::PushStyleColor(ImGuiCol_Text, color);
		ImGui::PushTextWrapPos(0.f);
		ImGui::TextUnformatted(text.data(), text.data() + text.size());
		ImGui::PopTextWrapPos();
		ImGui::PopStyleColor();
	}
	endCard();
	ImGui::PopID();
}

namespace {

// Tiles with a value above its label, `columns` per row (the web app's app-stats): the second panel
// colour, the value in the title font (the body's semibold when it does not fit), the label muted
void tiles(const std::vector<std::pair<std::string_view, std::string_view>>& items, int columns) {
	if (items.empty()) {
		return;
	}
	const theme::Colors& t = theme::colors();
	ImDrawList* draw = ImGui::GetWindowDrawList();
	float gap = px(tokens::SPACE_2);
	ImVec2 pad{px(tokens::SPACE_3), px(tokens::SPACE_2)};
	float avail = ImGui::GetContentRegionAvail().x;
	float width = (avail - gap * static_cast<float>(columns - 1)) / static_cast<float>(columns);
	ImFont* big = currentFonts.heading ? currentFonts.heading : ImGui::GetFont();
	ImFont* fallback = currentFonts.strong ? currentFonts.strong : ImGui::GetFont();
	ImFont* small = currentFonts.small ? currentFonts.small : ImGui::GetFont();
	float height = 2.f * pad.y + big->FontSize + small->FontSize;
	ImVec2 origin = ImGui::GetCursorScreenPos();
	int i = 0;
	for (const auto& [label, value] : items) {
		float x = origin.x + static_cast<float>(i % columns) * (width + gap);
		float y = origin.y + static_cast<float>(i / columns) * (height + gap);
		// Inset into the card: the panel colour with an edge (panel2 is too close to the card to show)
		draw->AddRectFilled({x, y}, {x + width, y + height}, u32(toVec4(t.panel)),
		                    px(tokens::RADIUS_CONTROL));
		draw->AddRect({x, y}, {x + width, y + height}, u32(toVec4(t.border)), px(tokens::RADIUS_CONTROL), 0,
		              px(tokens::BORDER));
		ImFont* font = big;
		if (big->CalcTextSizeA(big->FontSize, FLT_MAX, 0.f, value.data(), value.data() + value.size()).x >
		    width - 2.f * pad.x) {
			font = fallback;
		}
		ImVec4 clip{x, y, x + width - pad.x / 2.f, y + height};
		float valueTop = y + pad.y + (big->FontSize - font->FontSize) / 2.f;
		draw->AddText(font, font->FontSize, {x + pad.x, valueTop}, u32(toVec4(t.uiText)), value.data(),
		              value.data() + value.size(), 0.f, &clip);
		draw->AddText(small, small->FontSize, {x + pad.x, y + pad.y + big->FontSize}, u32(MUTED),
		              label.data(), label.data() + label.size(), 0.f, &clip);
		i++;
	}
	int rows = (static_cast<int>(items.size()) + columns - 1) / columns;
	ImGui::Dummy({avail, static_cast<float>(rows) * height + static_cast<float>(rows - 1) * gap});
}

} // namespace

void chips(std::initializer_list<std::pair<std::string_view, std::string>> items) {
	std::vector<std::pair<std::string_view, std::string_view>> list;
	for (const auto& [label, value] : items) {
		list.emplace_back(label, value);
	}
	tiles(list, std::max(1, static_cast<int>(list.size())));
}

void stats(const std::vector<std::pair<std::string, std::string>>& items) {
	std::vector<std::pair<std::string_view, std::string_view>> list;
	for (const auto& [label, value] : items) {
		list.emplace_back(label, value);
	}
	tiles(list, 2);
}

void richText(const Caption& parts) {
	float left = ImGui::GetCursorScreenPos().x;
	float right = left + ImGui::GetContentRegionAvail().x;
	bool lineStarted = false;
	float spaceWidth = ImGui::CalcTextSize(" ").x;
	float pendingGap = 0.f; // spaces seen since the last word (they may end the previous part)
	// Mark colours are made readable on the card it usually sits in (as the web app's captions)
	const theme::Colors& t = theme::colors();
	sf::Color background = t.panel2;
	for (const CaptionPart& part : parts) {
		ImVec4 color = toVec4(theme::captionColor(part.color, background, t.uiText));
		std::string_view text = part.text;
		size_t i = 0;
		while (i < text.size()) {
			if (text[i] == ' ') {
				pendingGap += spaceWidth;
				i++;
				continue;
			}
			size_t end = i;
			while (end < text.size() && text[end] != ' ') {
				end++;
			}
			std::string word(text.substr(i, end - i));
			float width = ImGui::CalcTextSize(word.c_str()).x;
			if (lineStarted) {
				ImGui::SameLine(0.f, 0.f);
				float x = ImGui::GetCursorScreenPos().x;
				if (x + pendingGap + width > right && x > left) {
					ImGui::NewLine(); // wrap: the gap is not drawn at the start of a line
				} else if (pendingGap > 0.f) {
					ImGui::Dummy(ImVec2{pendingGap, 0.f});
					ImGui::SameLine(0.f, 0.f);
				}
			}
			ImGui::TextColored(color, "%s", word.c_str());
			lineStarted = true;
			pendingGap = 0.f;
			i = end;
		}
	}
}

void stepCard(const Caption& parts) {
	if (beginCard("step")) {
		richText(parts);
	}
	endCard();
}

namespace {

// Keeps the highlighted lines of a code box in sight: when they change, the panel around the box scrolls
// to them, unless the reader had scrolled the last ones away (to watch the counters, say). Call it after
// the box, on every frame, with where the lines are on screen (not marked: no line is highlighted).
void followInPanel(const void* code, int line, bool marked, float markTop, float markBottom) {
	static const void* shownCode = nullptr;
	static int shownLine = -2;
	static bool inSight = true;
	float panelTop = ImGui::GetWindowPos().y;
	float view = ImGui::GetWindowHeight();
	auto visible = [&](float top, float bottom) { return top < panelTop + view && bottom > panelTop; };
	if (code != shownCode || !marked) {
		inSight = visible(ImGui::GetItemRectMin().y, ImGui::GetItemRectMax().y); // the box
	}
	bool moved = code != shownCode || line != shownLine;
	shownCode = code;
	shownLine = line;
	if (!marked) {
		return;
	}
	if (!moved || !inSight) {
		inSight = visible(markTop, markBottom);
		return;
	}
	float scroll = ImGui::GetScrollY();
	float top = markTop - panelTop + scroll;
	float bottom = markBottom - panelTop + scroll;
	if (top < scroll) {
		ImGui::SetScrollY(std::max(0.f, top - view * 0.25f));
	} else if (bottom > scroll + view) {
		ImGui::SetScrollY(std::max(0.f, std::min(top - view * 0.25f, bottom - view * 0.75f)));
	}
}

} // namespace

bool pseudocode(const std::vector<std::string_view>& lines, int current, std::vector<bool>* breakpoints) {
	bool changed = false;
	bool found = false; // the current line, and where it is on screen
	float markTop = 0.f;
	float markBottom = 0.f;
	if (beginCard("pseudocode")) {
		FontScope font(currentFonts.mono);
		ImDrawList* draw = ImGui::GetWindowDrawList();
		float width = ImGui::GetContentRegionAvail().x;
		float numberWidth = ImGui::CalcTextSize("00").x + px(10.f);
		const ImU32 breakColour = ImGui::GetColorU32(DANGER);
		for (int i = 0; i < static_cast<int>(lines.size()); i++) {
			std::string line(lines[static_cast<size_t>(i)]);
			ImVec2 p = ImGui::GetCursorScreenPos();
			float startX = ImGui::GetCursorPosX();
			bool active = i == current;
			// Long lines wrap: highlights cover all their rows
			float height = ImGui::CalcTextSize(line.c_str(), nullptr, false, width - numberWidth).y;
			ImVec2 rowMin{p.x - px(6.f), p.y - px(2.f)};
			ImVec2 rowMax{p.x + width + px(6.f), p.y + height + px(2.f)};
			bool marked = breakpoints && static_cast<size_t>(i) < breakpoints->size() &&
			              (*breakpoints)[static_cast<size_t>(i)];
			if (active) {
				draw->AddRectFilled(rowMin, rowMax, u32(ACCENT, 0.22f), px(tokens::RADIUS_CHIP));
				draw->AddRectFilled(rowMin, {p.x - px(3.f), rowMax.y}, u32(ACCENT), px(2.f));
				found = true;
				markTop = rowMin.y;
				markBottom = rowMax.y;
			}
			if (breakpoints && ImGui::IsWindowHovered() && ImGui::IsMouseHoveringRect(rowMin, rowMax)) {
				if (!active) {
					draw->AddRectFilled(rowMin, rowMax, u32(MUTED, 0.10f), px(tokens::RADIUS_CHIP));
				}
				FontScope body(currentFonts.body); // the tooltip in the panels' font, not the code's
				ImGui::SetTooltip(marked ? "Remove the breakpoint" : "Breakpoint: pause here while playing");
				if (ImGui::IsMouseClicked(ImGuiMouseButton_Left)) {
					breakpoints->resize(std::max(breakpoints->size(), lines.size()), false);
					(*breakpoints)[static_cast<size_t>(i)] = !marked;
					marked = !marked;
					changed = true;
				}
			}
			if (marked) {
				// A red dot behind the line number, like a debugger's breakpoint
				float r = ImGui::GetTextLineHeight() * 0.5f;
				draw->AddCircleFilled({p.x + numberWidth / 2.f - px(4.f), p.y + r}, r, breakColour);
			}
			ImVec4 numberColour = marked ? STRONG : active ? ACCENT : ink.lineNumber;
			ImGui::TextColored(numberColour, "%2d", i + 1);
			ImGui::SameLine(startX + numberWidth);
			ImGui::PushStyleColor(ImGuiCol_Text, active ? STRONG : ink.code);
			ImGui::PushTextWrapPos(0.f);
			ImGui::TextUnformatted(line.c_str());
			ImGui::PopTextWrapPos();
			ImGui::PopStyleColor();
		}
	}
	endCard();
	followInPanel(&lines, current, found, markTop, markBottom);
	return changed;
}

namespace {

CodeView currentCodeView = CodeView::Pseudocode;

// The syntax colours, from the theme's palette
ImVec4 tokenColour(CodeToken kind) {
	switch (kind) {
	case CodeToken::Keyword:
		return markText(theme::PIVOT);
	case CodeToken::Builtin:
		return markText(theme::FRONTIER);
	case CodeToken::String:
		return markText(theme::SORTED);
	case CodeToken::Number:
		return markText(theme::WRITE);
	case CodeToken::Comment:
		return MUTED;
	case CodeToken::Plain:
		break;
	}
	return ink.code;
}

// Where a code line wraps when `columns` characters fit: [begin, end) of each row. Rows after the
// first are drawn indented (see pythonCode); they break after a space when there is one.
std::vector<std::pair<int, int>> wrapRows(std::string_view text, int columns, int indent) {
	std::vector<std::pair<int, int>> rows;
	int n = static_cast<int>(text.size());
	int begin = 0;
	while (true) {
		int room = rows.empty() ? columns : std::max(8, columns - indent);
		if (n - begin <= room) {
			rows.emplace_back(begin, n);
			return rows;
		}
		int end = begin + room;
		std::size_t space = text.rfind(' ', static_cast<std::size_t>(end - 1));
		if (space != std::string_view::npos && static_cast<int>(space) > begin + room / 4) {
			end = static_cast<int>(space) + 1;
		}
		rows.emplace_back(begin, end);
		begin = end;
	}
}

} // namespace

CodeView codeView() {
	return currentCodeView;
}

void setCodeView(CodeView view) {
	currentCodeView = view;
}

std::string_view codeViewId(CodeView view) {
	return view == CodeView::Python ? "python" : "pseudocode";
}

bool codeViewFromId(std::string_view id, CodeView& out) {
	if (id == "python" || id == "pseudocode") {
		out = id == "python" ? CodeView::Python : CodeView::Pseudocode;
		return true;
	}
	return false;
}

bool codeViewToggle() {
	FontScope font(currentFonts.small);
	float width = 2.f * (std::max(ImGui::CalcTextSize("Pseudocode").x, ImGui::CalcTextSize("Python").x) +
	                     2.f * px(tokens::SPACE_3));
	int clicked = segmented("codeview", {"Pseudocode", "Python"}, currentCodeView == CodeView::Python ? 1 : 0,
	                        {"The algorithm's steps, the current one highlighted",
	                         "A Python implementation, the current lines highlighted"},
	                        std::min(width, ImGui::GetContentRegionAvail().x));
	CodeView wanted = clicked == 1 ? CodeView::Python : CodeView::Pseudocode;
	if (clicked < 0 || wanted == currentCodeView) {
		return false;
	}
	currentCodeView = wanted;
	return true;
}

bool pythonCode(const CodeSnippet& snippet, int current, std::vector<bool>* breakpoints) {
	bool changed = false;
	FontScope font(currentFonts.mono);
	float lineHeight = ImGui::GetTextLineHeight();
	float charWidth = ImGui::CalcTextSize("M").x;
	float numberWidth = ImGui::CalcTextSize("00").x + px(10.f);
	const float rowGap = px(3.f);
	const float padding = px(tokens::SPACE_2);
	const ImU32 breakColour = ImGui::GetColorU32(DANGER);

	// Lay the lines out first: the box is as tall as the code, at most about 24 rows
	float width =
	    ImGui::GetContentRegionAvail().x - 2.f * px(tokens::SPACE_3) - ImGui::GetStyle().ScrollbarSize;
	int columns = std::max(16, static_cast<int>((width - numberWidth) / charWidth));
	std::vector<std::vector<std::pair<int, int>>> rows;
	float total = 0.f;
	for (const CodeLine& line : snippet.lines) {
		int indent = static_cast<int>(std::min(line.text.find_first_not_of(' '), line.text.size())) + 4;
		rows.push_back(wrapRows(line.text, columns, std::min(indent, columns / 2)));
		total += static_cast<float>(rows.back().size()) * lineHeight + rowGap;
	}
	// ... and no taller than the panel it sits in, so the panel can show all of it at once
	float rowHeight = lineHeight + rowGap;
	float fits = ImGui::GetWindowHeight() - ImGui::GetStyle().WindowPadding.y * 2.f - 2.f * padding;
	float maxHeight = std::max(8.f * rowHeight, std::min(24.f * rowHeight, fits));
	float height = std::min(total, maxHeight) + 2.f * padding;
	// The highlighted lines changed since the last frame: scroll the box and the panel to them
	static const CodeSnippet* shownSnippet = nullptr;
	static int shownLine = -2;
	bool moved = &snippet != shownSnippet || current != shownLine;
	shownSnippet = &snippet;
	shownLine = current;
	bool found = false; // the highlighted lines, and where they will be on screen
	float markTop = 0.f;
	float markBottom = 0.f;

	ImGui::PushStyleColor(ImGuiCol_ChildBg, toVec4(theme::colors().panel2));
	ImGui::PushStyleColor(ImGuiCol_Border, toVec4(theme::colors().border));
	ImGui::PushStyleVar(ImGuiStyleVar_ChildRounding, px(tokens::RADIUS_CARD));
	ImGui::PushStyleVar(ImGuiStyleVar_WindowPadding, ImVec2{px(tokens::SPACE_3), padding});
	ImGui::PushID(snippet.name.c_str());
	if (ImGui::BeginChild("python", ImVec2{0.f, height},
	                      ImGuiChildFlags_AlwaysUseWindowPadding | ImGuiChildFlags_Borders)) {
		ImGui::PushStyleVar(ImGuiStyleVar_ItemSpacing, ImVec2{0.f, rowGap});
		ImDrawList* draw = ImGui::GetWindowDrawList();
		float boxWidth = ImGui::GetContentRegionAvail().x;
		float firstTop = -1.f;
		float lastBottom = -1.f;
		std::vector<ImVec4> colours;
		for (std::size_t i = 0; i < snippet.lines.size(); i++) {
			const CodeLine& line = snippet.lines[i];
			ImVec2 p = ImGui::GetCursorScreenPos();
			float top = ImGui::GetCursorPosY();
			float lineBottom = static_cast<float>(rows[i].size()) * lineHeight;
			ImVec2 rowMin{p.x - px(6.f), p.y - px(1.f)};
			ImVec2 rowMax{p.x + boxWidth + px(6.f), p.y + lineBottom + px(1.f)};
			bool active = std::ranges::find(line.pseudocode, current) != line.pseudocode.end();
			bool marked = false;
			for (int k : line.pseudocode) {
				marked =
				    marked || (breakpoints && k >= 0 && static_cast<std::size_t>(k) < breakpoints->size() &&
				               (*breakpoints)[static_cast<std::size_t>(k)]);
			}
			if (active) {
				draw->AddRectFilled(rowMin, rowMax, u32(ACCENT, 0.22f), px(tokens::RADIUS_CHIP));
				draw->AddRectFilled(rowMin, {p.x - px(3.f), rowMax.y}, u32(ACCENT), px(2.f));
				if (firstTop < 0.f) {
					firstTop = top;
				}
				lastBottom = top + lineBottom;
			}
			if (ImGui::IsWindowHovered() && ImGui::IsMouseHoveringRect(rowMin, rowMax) &&
			    !line.pseudocode.empty()) {
				if (!active) {
					draw->AddRectFilled(rowMin, rowMax, u32(MUTED, 0.10f), px(tokens::RADIUS_CHIP));
				}
				int target = line.pseudocode.front();
				FontScope body(currentFonts.body);
				if (breakpoints) {
					bool on = static_cast<std::size_t>(target) < breakpoints->size() &&
					          (*breakpoints)[static_cast<std::size_t>(target)];
					ImGui::SetTooltip(on ? "Pseudocode line %d: remove its breakpoint"
					                     : "Pseudocode line %d: click for a breakpoint",
					                  target + 1);
					if (ImGui::IsMouseClicked(ImGuiMouseButton_Left)) {
						breakpoints->resize(
						    std::max(breakpoints->size(), static_cast<std::size_t>(target) + 1), false);
						(*breakpoints)[static_cast<std::size_t>(target)] = !on;
						changed = true;
					}
				} else {
					ImGui::SetTooltip("Pseudocode line %d", target + 1);
				}
			}
			if (marked) {
				float r = lineHeight * 0.5f;
				draw->AddCircleFilled({p.x + numberWidth / 2.f - px(4.f), p.y + r}, r, breakColour);
			}
			ImVec4 numberColour = marked ? STRONG : active ? ACCENT : ink.lineNumber;
			std::string number = std::format("{:>2}", i + 1);
			draw->AddText({p.x, p.y}, u32(numberColour), number.c_str());
			// One colour per character, then runs of equal colour per row
			colours.assign(line.text.size(), tokenColour(CodeToken::Plain));
			for (const CodeSpan& span : line.spans) {
				for (int c = span.begin; c < span.end; c++) {
					colours[static_cast<std::size_t>(c)] = tokenColour(span.kind);
				}
			}
			if (active) {
				for (ImVec4& c : colours) {
					c = ImVec4{c.x + (STRONG.x - c.x) * 0.35f, c.y + (STRONG.y - c.y) * 0.35f,
					           c.z + (STRONG.z - c.z) * 0.35f, 1.f};
				}
			}
			int indent = static_cast<int>(std::min(line.text.find_first_not_of(' '), line.text.size())) + 4;
			indent = std::min(indent, columns / 2);
			for (std::size_t r = 0; r < rows[i].size(); r++) {
				auto [begin, end] = rows[i][r];
				float x = p.x + numberWidth + (r == 0 ? 0.f : static_cast<float>(indent) * charWidth);
				float y = p.y + static_cast<float>(r) * lineHeight;
				int run = begin;
				while (run < end) {
					int stop = run;
					ImVec4 colour = colours[static_cast<std::size_t>(run)];
					while (stop < end && colours[static_cast<std::size_t>(stop)].x == colour.x &&
					       colours[static_cast<std::size_t>(stop)].y == colour.y &&
					       colours[static_cast<std::size_t>(stop)].z == colour.z) {
						stop++;
					}
					// Measured, not counted: the mono font's advance need not be exactly that of "M"
					const char* text = line.text.c_str();
					float offset = ImGui::CalcTextSize(text + begin, text + run).x;
					draw->AddText({x + offset, y}, u32(colour), text + run, text + stop);
					run = stop;
				}
			}
			ImGui::Dummy(ImVec2{boxWidth, lineBottom});
		}
		// Scroll the highlighted lines into view when they change (the reader may scroll meanwhile)
		if (firstTop >= 0.f) {
			float view = ImGui::GetWindowHeight() - 2.f * padding;
			float scroll = ImGui::GetScrollY();
			if (moved && (firstTop - padding < scroll || lastBottom - padding > scroll + view)) {
				scroll = std::max(0.f, firstTop - padding - view * 0.25f);
				ImGui::SetScrollY(scroll);
			}
			// The scroll applies next frame: where the lines will be then, inside the box
			float boxTop = ImGui::GetWindowPos().y;
			float boxBottom = boxTop + ImGui::GetWindowHeight();
			found = true;
			markTop = std::clamp(boxTop + firstTop - scroll, boxTop, boxBottom);
			markBottom = std::clamp(boxTop + lastBottom - scroll + padding, boxTop, boxBottom);
		}
		ImGui::PopStyleVar();
	}
	ImGui::EndChild();
	ImGui::PopID();
	ImGui::PopStyleVar(2);
	ImGui::PopStyleColor(2);
	followInPanel(&snippet, current, found, markTop, markBottom);
	return changed;
}

int callStack(const std::vector<std::string>& frames) {
	constexpr int MAX_ROWS = 12;
	int hovered = -1;
	if (beginCard("callstack")) {
		if (frames.empty()) {
			hint("No call is active.");
		}
		FontScope font(currentFonts.mono);
		ImDrawList* draw = ImGui::GetWindowDrawList();
		float width = ImGui::GetContentRegionAvail().x;
		int count = static_cast<int>(frames.size());
		float depthWidth = ImGui::CalcTextSize(std::to_string(count).c_str()).x + px(12.f);
		for (int i = count - 1; i >= std::max(0, count - MAX_ROWS); i--) {
			ImVec2 p = ImGui::GetCursorScreenPos();
			float startX = ImGui::GetCursorPosX();
			float height = ImGui::GetTextLineHeight();
			ImVec2 rowMin{p.x - px(6.f), p.y - px(2.f)};
			ImVec2 rowMax{p.x + width + px(6.f), p.y + height + px(2.f)};
			bool top = i == count - 1;
			if (top) {
				draw->AddRectFilled(rowMin, rowMax, u32(ACCENT, 0.22f), px(tokens::RADIUS_CHIP));
				draw->AddRectFilled(rowMin, {p.x - px(3.f), rowMax.y}, u32(ACCENT), px(2.f));
			} else if (ImGui::IsWindowHovered() && ImGui::IsMouseHoveringRect(rowMin, rowMax)) {
				draw->AddRectFilled(rowMin, rowMax, u32(MUTED, 0.10f), px(tokens::RADIUS_CHIP));
			}
			if (ImGui::IsWindowHovered() && ImGui::IsMouseHoveringRect(rowMin, rowMax)) {
				hovered = i;
			}
			ImGui::TextColored(top ? ACCENT : ink.lineNumber, "%d", i + 1);
			ImGui::SameLine(startX + depthWidth);
			ImGui::TextColored(top ? STRONG : ink.code, "%s", frames[static_cast<size_t>(i)].c_str());
		}
		if (count > MAX_ROWS) {
			FontScope small(currentFonts.small);
			hint("+ %d outer call%s", count - MAX_ROWS, count - MAX_ROWS == 1 ? "" : "s");
		}
	}
	endCard();
	return hovered;
}

void legend(sf::Color color, const char* label) {
	ImVec2 p = ImGui::GetCursorScreenPos();
	float h = ImGui::GetTextLineHeight();
	ImDrawList* draw = ImGui::GetWindowDrawList();
	ImU32 fill = IM_COL32(color.r, color.g, color.b, 255);
	// With patterns on, the swatch shows the same cue as the drawing: the fill pattern, or for edges
	// (the label says so) a line in the edge's dash style
	float width = theme::patterns() ? h * 1.1f : h * 0.6f;
	ImVec2 min{p.x, p.y + h * 0.2f};
	ImVec2 max{p.x + width, p.y + h * 0.8f};
	bool edge = theme::patterns() && std::string_view(label).find("edge") != std::string_view::npos;
	if (edge) {
		float y = p.y + h * 0.5f;
		float thick = std::max(2.f, px(3.f));
		theme::Stroke stroke = theme::strokeOf(color);
		float dash = stroke == theme::Stroke::Dashed   ? px(5.f)
		             : stroke == theme::Stroke::Dotted ? thick
		                                               : width;
		float gap = stroke == theme::Stroke::Dashed ? px(3.f) : thick;
		for (float x = p.x; x < p.x + width; x += dash + gap) {
			draw->AddLine({x, y}, {std::min(x + dash, p.x + width), y}, fill, thick);
		}
	} else {
		draw->AddRectFilled(min, max, fill, px(tokens::RADIUS_CHIP) * 0.75f);
		patterns::drawRect(draw, min, max, color, color);
	}
	ImGui::Dummy(ImVec2{width, h});
	ImGui::SameLine(0.f, px(tokens::SPACE_2));
	FontScope font(currentFonts.small);
	ImGui::TextUnformatted(label);
}

int undoRedoKey(const sf::Event::KeyPressed& key) {
	// Cmd on macOS reports as `system`
	if (!key.control && !key.system) {
		return 0;
	}
	if (key.code == sf::Keyboard::Key::Z) {
		return key.shift ? 1 : -1;
	}
	return key.code == sf::Keyboard::Key::Y ? 1 : 0;
}

const toolbar::Item* toolbarKey(std::span<const toolbar::Item> items, const sf::Event::KeyPressed& key) {
	using Key = sf::Keyboard::Key;
	if (key.control || key.alt || key.system || key.code < Key::A || key.code > Key::Z) {
		return nullptr;
	}
	return toolbar::byKey(items,
	                      static_cast<char>('A' + static_cast<int>(key.code) - static_cast<int>(Key::A)));
}

} // namespace ui
