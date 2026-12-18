#include "gui/ui.hpp"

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

void applyTheme() {
	ImGuiStyle& style = ImGui::GetStyle();
	style = ImGuiStyle{}; // from scratch: this runs again when the interface scale changes
	ImGui::StyleColorsDark(&style);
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
	style.FrameBorderSize = 0.f;
	style.SeparatorTextBorderSize = 1.f;

	ImVec4* c = style.Colors;
	const ImVec4 background{0.105f, 0.115f, 0.145f, 1.f};
	const ImVec4 frame{0.165f, 0.180f, 0.225f, 1.f};
	const ImVec4 frameHover{0.205f, 0.225f, 0.285f, 1.f};
	const ImVec4 accentDim{0.30f, 0.42f, 0.70f, 1.f};
	c[ImGuiCol_Text] = ImVec4{0.90f, 0.91f, 0.95f, 1.f};
	c[ImGuiCol_TextDisabled] = MUTED;
	c[ImGuiCol_WindowBg] = background;
	c[ImGuiCol_ChildBg] = ImVec4{0.f, 0.f, 0.f, 0.f};
	c[ImGuiCol_PopupBg] = ImVec4{0.13f, 0.14f, 0.18f, 0.98f};
	c[ImGuiCol_Border] = ImVec4{0.24f, 0.26f, 0.32f, 1.f};
	c[ImGuiCol_FrameBg] = frame;
	c[ImGuiCol_FrameBgHovered] = frameHover;
	c[ImGuiCol_FrameBgActive] = frameHover;
	c[ImGuiCol_Button] = ImVec4{0.20f, 0.23f, 0.30f, 1.f};
	c[ImGuiCol_ButtonHovered] = accentDim;
	c[ImGuiCol_ButtonActive] = ACCENT;
	c[ImGuiCol_Header] = ImVec4{0.22f, 0.27f, 0.38f, 1.f};
	c[ImGuiCol_HeaderHovered] = accentDim;
	c[ImGuiCol_HeaderActive] = ACCENT;
	c[ImGuiCol_CheckMark] = ACCENT;
	c[ImGuiCol_SliderGrab] = ACCENT;
	c[ImGuiCol_SliderGrabActive] = ImVec4{0.62f, 0.75f, 1.f, 1.f};
	c[ImGuiCol_Separator] = ImVec4{0.22f, 0.24f, 0.30f, 1.f};
	c[ImGuiCol_Tab] = frame;
	c[ImGuiCol_TabHovered] = accentDim;
	c[ImGuiCol_TabSelected] = ImVec4{0.27f, 0.36f, 0.58f, 1.f};
	c[ImGuiCol_TabSelectedOverline] = ACCENT;
	c[ImGuiCol_TableHeaderBg] = frame;
	c[ImGuiCol_TableBorderStrong] = ImVec4{0.24f, 0.26f, 0.32f, 1.f};
	c[ImGuiCol_TableBorderLight] = ImVec4{0.20f, 0.22f, 0.27f, 1.f};
	c[ImGuiCol_ScrollbarBg] = ImVec4{0.f, 0.f, 0.f, 0.f};
	c[ImGuiCol_ScrollbarGrab] = frameHover;
	c[ImGuiCol_PlotHistogram] = accentDim; // progress bars
	style.ScaleAllSizes(scale::factor());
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
	ImGui::PushStyleColor(ImGuiCol_Text, ImVec4{0.78f, 0.80f, 0.87f, 1.f});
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
			ImGui::TableSetBgColor(ImGuiTableBgTarget_CellBg, u32(ImVec4{0.20f, 0.23f, 0.30f, 1.f}));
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
			ImGui::TableSetBgColor(ImGuiTableBgTarget_CellBg, u32(ImVec4{0.16f, 0.18f, 0.23f, 1.f}));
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
	for (const CaptionPart& part : parts) {
		ImVec4 color = toVec4(part.color);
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
	if (beginCard("pseudocode", ImVec4{0.5f, 0.55f, 0.7f, 1.f})) {
		FontScope font(currentFonts.mono);
		ImDrawList* draw = ImGui::GetWindowDrawList();
		float width = ImGui::GetContentRegionAvail().x;
		float numberWidth = ImGui::CalcTextSize("00").x + px(10.f);
		const ImU32 breakColour = IM_COL32(220, 70, 80, 255);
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
			ImVec4 numberColour = marked   ? ImVec4{1.f, 1.f, 1.f, 1.f}
			                      : active ? ACCENT
			                               : ImVec4{0.42f, 0.45f, 0.53f, 1.f};
			ImGui::TextColored(numberColour, "%2d", i + 1);
			ImGui::SameLine(startX + numberWidth);
			ImGui::PushStyleColor(ImGuiCol_Text,
			                      active ? ImVec4{1.f, 1.f, 1.f, 1.f} : ImVec4{0.80f, 0.82f, 0.88f, 1.f});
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
		return toVec4(theme::PIVOT);
	case CodeToken::Builtin:
		return toVec4(theme::FRONTIER);
	case CodeToken::String:
		return toVec4(theme::SORTED);
	case CodeToken::Number:
		return toVec4(theme::WRITE);
	case CodeToken::Comment:
		return MUTED;
	case CodeToken::Plain:
		break;
	}
	return {0.80f, 0.82f, 0.88f, 1.f};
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
		                      active ? ImVec4{0.27f, 0.36f, 0.58f, 1.f} : ImVec4{0.16f, 0.18f, 0.23f, 1.f});
		ImGui::PushStyleColor(ImGuiCol_Text, active ? ImVec4{1.f, 1.f, 1.f, 1.f} : MUTED);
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
	const ImU32 breakColour = IM_COL32(220, 70, 80, 255);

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
	float maxHeight = 24.f * (lineHeight + rowGap);
	float height = std::min(total, maxHeight) + 2.f * padding;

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
			ImVec4 numberColour = marked   ? ImVec4{1.f, 1.f, 1.f, 1.f}
			                      : active ? ACCENT
			                               : ImVec4{0.42f, 0.45f, 0.53f, 1.f};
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
					c = ImVec4{c.x + (1.f - c.x) * 0.35f, c.y + (1.f - c.y) * 0.35f,
					           c.z + (1.f - c.z) * 0.35f, 1.f};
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
		static const CodeSnippet* shownSnippet = nullptr;
		static int shownLine = -2;
		if ((&snippet != shownSnippet || current != shownLine) && firstTop >= 0.f) {
			float view = ImGui::GetWindowHeight() - 2.f * padding;
			float scroll = ImGui::GetScrollY();
			if (firstTop - padding < scroll || lastBottom - padding > scroll + view) {
				ImGui::SetScrollY(std::max(0.f, firstTop - padding - view * 0.25f));
			}
		}
		shownSnippet = &snippet;
		shownLine = current;
		ImGui::PopStyleVar();
	}
	ImGui::EndChild();
	ImGui::PopID();
	ImGui::PopStyleVar(2);
	ImGui::PopStyleColor(2);
	return changed;
}

int callStack(const std::vector<std::string>& frames) {
	constexpr int MAX_ROWS = 12;
	int hovered = -1;
	if (beginCard("callstack", ImVec4{0.5f, 0.55f, 0.7f, 1.f})) {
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
			ImGui::TextColored(top ? ACCENT : ImVec4{0.42f, 0.45f, 0.53f, 1.f}, "%d", i + 1);
			ImGui::SameLine(startX + depthWidth);
			ImGui::TextColored(top ? ImVec4{1.f, 1.f, 1.f, 1.f} : ImVec4{0.80f, 0.82f, 0.88f, 1.f}, "%s",
			                   frames[static_cast<size_t>(i)].c_str());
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
	ImGui::GetWindowDrawList()->AddRectFilled({p.x, p.y + h * 0.2f}, {p.x + h * 0.6f, p.y + h * 0.8f},
	                                          IM_COL32(color.r, color.g, color.b, 255), px(3.f));
	ImGui::Dummy(ImVec2{h * 0.6f, h});
	ImGui::SameLine(0.f, px(8.f));
	FontScope font(currentFonts.small);
	ImGui::TextUnformatted(label);
}

void keys(const char* keyCaps, const char* what) {
	FontScope font(currentFonts.small);
	ImVec2 size = ImGui::CalcTextSize(keyCaps);
	ImVec2 p = ImGui::GetCursorScreenPos();
	ImGui::GetWindowDrawList()->AddRectFilled(p, {p.x + size.x + px(12.f), p.y + size.y + px(4.f)},
	                                          u32(ImVec4{0.24f, 0.27f, 0.35f, 1.f}), px(4.f));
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
