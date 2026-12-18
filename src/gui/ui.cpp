#include "gui/ui.hpp"

#include "gui/patterns.hpp"
#include "gui/scale.hpp"
#include "gui/theme.hpp"

#include <algorithm>
#include <cctype>
#include <format>

namespace ui {
using scale::px;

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
	        .lineNumber = toVec4(c.lineNumber)};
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

// A rounded, tinted child window that grows with its content
bool beginCard(const char* id, ImVec4 tint) {
	ImGui::PushStyleColor(ImGuiCol_ChildBg, ImVec4{tint.x, tint.y, tint.z, 0.10f});
	ImGui::PushStyleColor(ImGuiCol_Border, ImVec4{tint.x, tint.y, tint.z, 0.25f});
	ImGui::PushStyleVar(ImGuiStyleVar_ChildRounding, px(8.f));
	ImGui::PushStyleVar(ImGuiStyleVar_WindowPadding, ImVec2{px(12.f), px(10.f)});
	return ImGui::BeginChild(id, ImVec2{0.f, 0.f},
	                         ImGuiChildFlags_AutoResizeY | ImGuiChildFlags_AlwaysUseWindowPadding |
	                             ImGuiChildFlags_Borders);
}

void endCard() {
	ImGui::EndChild();
	ImGui::PopStyleVar(2);
	ImGui::PopStyleColor(2);
}

} // namespace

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
	style.WindowPadding = ImVec2{16.f, 14.f};
	style.FramePadding = ImVec2{10.f, 6.f};
	style.ItemSpacing = ImVec2{10.f, 8.f};
	style.ItemInnerSpacing = ImVec2{8.f, 6.f};
	style.CellPadding = ImVec2{6.f, 4.f};
	style.ScrollbarSize = 10.f;
	style.GrabMinSize = 12.f;
	style.WindowRounding = 0.f;
	style.ChildRounding = 8.f;
	style.FrameRounding = 6.f;
	style.PopupRounding = 8.f;
	style.GrabRounding = 6.f;
	style.TabRounding = 6.f;
	style.ScrollbarRounding = 6.f;
	style.WindowBorderSize = 0.f;
	style.FrameBorderSize = light ? 1.f : 0.f; // light widgets need an edge against the light panel
	style.SeparatorTextBorderSize = 1.f;

	ImVec4* c = style.Colors;
	const ImVec4 frame = toVec4(t.frame);
	const ImVec4 frameHover = toVec4(t.frameHover);
	const ImVec4 accentDim = toVec4(t.accentDim);
	c[ImGuiCol_Text] = ink.text;
	c[ImGuiCol_TextDisabled] = MUTED;
	c[ImGuiCol_WindowBg] = toVec4(t.panel);
	c[ImGuiCol_ChildBg] = ImVec4{0.f, 0.f, 0.f, 0.f};
	c[ImGuiCol_PopupBg] = toVec4(t.popup);
	c[ImGuiCol_Border] = toVec4(t.border);
	c[ImGuiCol_FrameBg] = frame;
	c[ImGuiCol_FrameBgHovered] = frameHover;
	c[ImGuiCol_FrameBgActive] = frameHover;
	c[ImGuiCol_Button] = toVec4(t.button);
	c[ImGuiCol_ButtonHovered] = accentDim;
	c[ImGuiCol_ButtonActive] = accentDim;
	c[ImGuiCol_Header] = toVec4(t.header);
	c[ImGuiCol_HeaderHovered] = accentDim;
	c[ImGuiCol_HeaderActive] = accentDim;
	c[ImGuiCol_CheckMark] = ACCENT;
	// The slider's value is drawn over the grab: in the light theme dark text needs a lighter grab
	const ImVec4 grab = light ? ImVec4{ACCENT.x + (1.f - ACCENT.x) * 0.4f, ACCENT.y + (1.f - ACCENT.y) * 0.4f,
	                                   ACCENT.z + (1.f - ACCENT.z) * 0.4f, 1.f}
	                          : ACCENT;
	c[ImGuiCol_SliderGrab] = grab;
	c[ImGuiCol_SliderGrabActive] = grab;
	c[ImGuiCol_Separator] = toVec4(t.border);
	c[ImGuiCol_Tab] = frame;
	c[ImGuiCol_TabHovered] = accentDim;
	c[ImGuiCol_TabSelected] = toVec4(t.tabSelected);
	c[ImGuiCol_TabSelectedOverline] = ACCENT;
	c[ImGuiCol_TableHeaderBg] = frame;
	c[ImGuiCol_TableBorderStrong] = toVec4(t.border);
	c[ImGuiCol_TableBorderLight] = toVec4(t.frame);
	c[ImGuiCol_ScrollbarBg] = ImVec4{0.f, 0.f, 0.f, 0.f};
	c[ImGuiCol_ScrollbarGrab] = frameHover;
	c[ImGuiCol_PlotHistogram] = accentDim; // progress bars
	c[ImGuiCol_NavCursor] = ACCENT;        // the keyboard focus frame
	c[ImGuiCol_ModalWindowDimBg] = light ? ImVec4{0.2f, 0.22f, 0.28f, 0.35f} : ImVec4{0.f, 0.f, 0.f, 0.55f};
	style.ScaleAllSizes(scale::factor());
}

void viewSettings() {
	auto choice = [](const char* id, const char* label, bool selected) {
		ImGui::SameLine();
		bool clicked = ImGui::RadioButton(std::format("{}##{}", label, id).c_str(), selected);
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
	if (ImGui::Checkbox("Patterns as well as colours", &patterns)) {
		theme::setPatterns(patterns);
	}
	ImGui::SetItemTooltip("Hatching and dots inside marked bars, cells and nodes; dashed and dotted edges");
}

void section(const char* title) {
	ImGui::Dummy(ImVec2{0.f, px(6.f)});
	std::string upper(title);
	for (char& ch : upper) {
		ch = static_cast<char>(std::toupper(static_cast<unsigned char>(ch)));
	}
	{
		FontScope font(currentFonts.small);
		ImGui::TextColored(ACCENT, "%s", upper.c_str());
	}
	ImVec2 p = ImGui::GetCursorScreenPos();
	float width = ImGui::GetContentRegionAvail().x;
	ImGui::GetWindowDrawList()->AddLine({p.x, p.y - px(3.f)}, {p.x + width, p.y - px(3.f)},
	                                    u32(ACCENT, 0.25f));
	ImGui::Dummy(ImVec2{0.f, px(2.f)});
}

void title(std::string_view name, std::string_view tag) {
	{
		FontScope font(currentFonts.heading);
		ImGui::TextUnformatted(name.data(), name.data() + name.size());
	}
	if (!tag.empty()) {
		FontScope font(currentFonts.small);
		std::string text(tag);
		ImVec2 size = ImGui::CalcTextSize(text.c_str());
		ImVec2 p = ImGui::GetCursorScreenPos();
		ImGui::GetWindowDrawList()->AddRectFilled(p, {p.x + size.x + px(14.f), p.y + size.y + px(6.f)},
		                                          u32(ACCENT, 0.18f), px(6.f));
		ImGui::SetCursorScreenPos({p.x + px(7.f), p.y + px(3.f)});
		ImGui::TextColored(ACCENT, "%s", text.c_str());
		ImGui::SetCursorScreenPos({p.x, p.y + size.y + px(10.f)});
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

void note(std::string_view text, ImVec4 color) {
	ImGui::PushID(text.data(), text.data() + text.size());
	if (beginCard("note", color)) {
		ImGui::PushStyleColor(ImGuiCol_Text, color);
		ImGui::PushTextWrapPos(0.f);
		ImGui::TextUnformatted(text.data(), text.data() + text.size());
		ImGui::PopTextWrapPos();
		ImGui::PopStyleColor();
	}
	endCard();
	ImGui::PopID();
}

void chips(std::initializer_list<std::pair<std::string_view, std::string>> items) {
	int columns = static_cast<int>(items.size());
	ImGui::PushStyleVar(ImGuiStyleVar_CellPadding, ImVec2{px(8.f), px(6.f)});
	if (ImGui::BeginTable("chips", columns, ImGuiTableFlags_SizingStretchSame | ImGuiTableFlags_PadOuterX)) {
		ImGui::TableNextRow();
		for (const auto& [label, value] : items) {
			ImGui::TableNextColumn();
			ImGui::TableSetBgColor(ImGuiTableBgTarget_CellBg, u32(toVec4(theme::colors().button)));
			{
				FontScope font(currentFonts.small);
				ImGui::TextColored(MUTED, "%.*s", static_cast<int>(label.size()), label.data());
			}
			ImGui::TextUnformatted(value.c_str());
		}
		ImGui::EndTable();
	}
	ImGui::PopStyleVar();
}

void stats(const std::vector<std::pair<std::string, std::string>>& items) {
	if (items.empty()) {
		return;
	}
	ImGui::PushStyleVar(ImGuiStyleVar_CellPadding, ImVec2{px(8.f), px(6.f)});
	if (ImGui::BeginTable("stats", 2, ImGuiTableFlags_SizingStretchSame)) {
		for (const auto& [label, value] : items) {
			ImGui::TableNextColumn();
			ImGui::TableSetBgColor(ImGuiTableBgTarget_CellBg, u32(toVec4(theme::colors().panel2)));
			{
				FontScope font(currentFonts.heading);
				ImGui::TextUnformatted(value.c_str());
			}
			FontScope font(currentFonts.small);
			ImGui::TextColored(MUTED, "%s", label.c_str());
		}
		ImGui::EndTable();
	}
	ImGui::PopStyleVar();
}

void richText(const Caption& parts) {
	float left = ImGui::GetCursorScreenPos().x;
	float right = left + ImGui::GetContentRegionAvail().x;
	bool lineStarted = false;
	float spaceWidth = ImGui::CalcTextSize(" ").x;
	float pendingGap = 0.f; // spaces seen since the last word (they may end the previous part)
	// Mark colours are made readable on the panel (or the tinted card it usually sits in)
	const theme::Colors& t = theme::colors();
	sf::Color background = t.panel;
	for (auto [channel, tint] : {std::pair{&background.r, t.accent.r}, std::pair{&background.g, t.accent.g},
	                             std::pair{&background.b, t.accent.b}}) {
		*channel = static_cast<std::uint8_t>(*channel + (tint - *channel) * 0.1f);
	}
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
	if (beginCard("step", ACCENT)) {
		richText(parts);
	}
	endCard();
}

bool pseudocode(const std::vector<std::string_view>& lines, int current, std::vector<bool>* breakpoints) {
	bool changed = false;
	if (beginCard("pseudocode", MUTED)) {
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
				draw->AddRectFilled(rowMin, rowMax, u32(ACCENT, 0.22f), px(4.f));
				draw->AddRectFilled(rowMin, {p.x - px(3.f), rowMax.y}, u32(ACCENT), px(2.f));
			}
			if (breakpoints && ImGui::IsWindowHovered() && ImGui::IsMouseHoveringRect(rowMin, rowMax)) {
				if (!active) {
					draw->AddRectFilled(rowMin, rowMax, u32(MUTED, 0.10f), px(4.f));
				}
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
	bool changed = false;
	FontScope font(currentFonts.small);
	ImGui::PushStyleVar(ImGuiStyleVar_ItemSpacing, ImVec2{px(2.f), px(4.f)});
	for (CodeView view : {CodeView::Pseudocode, CodeView::Python}) {
		bool active = view == currentCodeView;
		ImGui::PushStyleColor(ImGuiCol_Button,
		                      active ? toVec4(theme::colors().tabSelected) : toVec4(theme::colors().panel2));
		ImGui::PushStyleColor(ImGuiCol_Text, active ? STRONG : MUTED);
		if (view == CodeView::Python) {
			ImGui::SameLine();
		}
		if (ImGui::SmallButton(view == CodeView::Python ? "Python" : "Pseudocode") && !active) {
			currentCodeView = view;
			changed = true;
		}
		ImGui::SetItemTooltip(view == CodeView::Python
		                          ? "A Python implementation, the current lines highlighted"
		                          : "The algorithm's steps, the current one highlighted");
		ImGui::PopStyleColor(2);
	}
	ImGui::PopStyleVar();
	return changed;
}

bool pythonCode(const CodeSnippet& snippet, int current, std::vector<bool>* breakpoints) {
	bool changed = false;
	FontScope font(currentFonts.mono);
	float lineHeight = ImGui::GetTextLineHeight();
	float charWidth = ImGui::CalcTextSize("M").x;
	float numberWidth = ImGui::CalcTextSize("00").x + px(10.f);
	const ImVec4 tint{0.5f, 0.55f, 0.7f, 1.f};
	const float rowGap = px(3.f);
	const float padding = px(10.f);
	const ImU32 breakColour = ImGui::GetColorU32(DANGER);

	// Lay the lines out first: the box is as tall as the code, at most about 24 rows
	float width = ImGui::GetContentRegionAvail().x - 2.f * px(12.f) - ImGui::GetStyle().ScrollbarSize;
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
	float markTop = -1.f; // where the highlighted lines will be on screen, -1 = none
	float markBottom = -1.f;

	ImGui::PushStyleColor(ImGuiCol_ChildBg, ImVec4{tint.x, tint.y, tint.z, 0.10f});
	ImGui::PushStyleColor(ImGuiCol_Border, ImVec4{tint.x, tint.y, tint.z, 0.25f});
	ImGui::PushStyleVar(ImGuiStyleVar_ChildRounding, px(8.f));
	ImGui::PushStyleVar(ImGuiStyleVar_WindowPadding, ImVec2{px(12.f), padding});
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
				draw->AddRectFilled(rowMin, rowMax, u32(ACCENT, 0.22f), px(4.f));
				draw->AddRectFilled(rowMin, {p.x - px(3.f), rowMax.y}, u32(ACCENT), px(2.f));
				if (firstTop < 0.f) {
					firstTop = top;
				}
				lastBottom = top + lineBottom;
			}
			if (ImGui::IsWindowHovered() && ImGui::IsMouseHoveringRect(rowMin, rowMax) &&
			    !line.pseudocode.empty()) {
				if (!active) {
					draw->AddRectFilled(rowMin, rowMax, u32(MUTED, 0.10f), px(4.f));
				}
				int target = line.pseudocode.front();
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
		if (moved && firstTop >= 0.f) {
			float view = ImGui::GetWindowHeight() - 2.f * padding;
			float scroll = ImGui::GetScrollY();
			if (firstTop - padding < scroll || lastBottom - padding > scroll + view) {
				scroll = std::max(0.f, firstTop - padding - view * 0.25f);
				ImGui::SetScrollY(scroll);
			}
			// The scroll applies next frame: where the lines will be then, inside the box
			float boxTop = ImGui::GetWindowPos().y;
			float boxBottom = boxTop + ImGui::GetWindowHeight();
			markTop = std::clamp(boxTop + firstTop - scroll, boxTop, boxBottom);
			markBottom = std::clamp(boxTop + lastBottom - scroll + padding, boxTop, boxBottom);
		}
		ImGui::PopStyleVar();
	}
	ImGui::EndChild();
	ImGui::PopID();
	ImGui::PopStyleVar(2);
	ImGui::PopStyleColor(2);
	// The panel too: the box may sit below its visible part (only when the lines change, so the reader
	// can scroll the panel freely between steps)
	if (markTop >= 0.f) {
		float panelTop = ImGui::GetWindowPos().y;
		float view = ImGui::GetWindowHeight();
		float scroll = ImGui::GetScrollY();
		float top = markTop - panelTop + scroll;
		float bottom = markBottom - panelTop + scroll;
		if (top < scroll) {
			ImGui::SetScrollY(std::max(0.f, top - view * 0.25f));
		} else if (bottom > scroll + view) {
			ImGui::SetScrollY(std::max(0.f, std::min(top - view * 0.25f, bottom - view * 0.75f)));
		}
	}
	return changed;
}

int callStack(const std::vector<std::string>& frames) {
	constexpr int MAX_ROWS = 12;
	int hovered = -1;
	if (beginCard("callstack", MUTED)) {
		if (frames.empty()) {
			ImGui::TextDisabled("No call is active.");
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
				draw->AddRectFilled(rowMin, rowMax, u32(ACCENT, 0.22f), px(4.f));
				draw->AddRectFilled(rowMin, {p.x - px(3.f), rowMax.y}, u32(ACCENT), px(2.f));
			} else if (ImGui::IsWindowHovered() && ImGui::IsMouseHoveringRect(rowMin, rowMax)) {
				draw->AddRectFilled(rowMin, rowMax, u32(MUTED, 0.10f), px(4.f));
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
			ImGui::TextDisabled("+ %d outer call%s", count - MAX_ROWS, count - MAX_ROWS == 1 ? "" : "s");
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
		draw->AddRectFilled(min, max, fill, px(3.f));
		patterns::drawRect(draw, min, max, color, color);
	}
	ImGui::Dummy(ImVec2{width, h});
	ImGui::SameLine(0.f, px(8.f));
	FontScope font(currentFonts.small);
	ImGui::TextUnformatted(label);
}

void keys(const char* keyCaps, const char* what) {
	FontScope font(currentFonts.small);
	ImVec2 size = ImGui::CalcTextSize(keyCaps);
	ImVec2 p = ImGui::GetCursorScreenPos();
	ImGui::GetWindowDrawList()->AddRectFilled(p, {p.x + size.x + px(12.f), p.y + size.y + px(4.f)},
	                                          u32(toVec4(theme::colors().button)), px(4.f));
	ImGui::SetCursorScreenPos({p.x + px(6.f), p.y + px(2.f)});
	ImGui::TextUnformatted(keyCaps);
	ImGui::SameLine(0.f, px(14.f));
	ImGui::TextColored(MUTED, "%s", what);
}

int undoRedoButtons(bool canUndo, bool canRedo) {
	int action = 0;
	float width = (ImGui::GetContentRegionAvail().x - ImGui::GetStyle().ItemSpacing.x) / 2.f;
	ImGui::BeginDisabled(!canUndo);
	if (ImGui::Button("Undo", ImVec2{width, 0.f})) {
		action = -1;
	}
	ImGui::EndDisabled();
	ImGui::SetItemTooltip("Undo the last edit  (Ctrl+Z)");
	ImGui::SameLine();
	ImGui::BeginDisabled(!canRedo);
	if (ImGui::Button("Redo", ImVec2{width, 0.f})) {
		action = 1;
	}
	ImGui::EndDisabled();
	ImGui::SetItemTooltip("Redo the edit  (Ctrl+Y)");
	return action;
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

} // namespace ui
