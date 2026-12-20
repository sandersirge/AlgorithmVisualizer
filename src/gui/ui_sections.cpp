// The side panels' cards that fold (ui::beginSection) and the icon buttons drawn as lines
#include "gui/scale.hpp"
#include "gui/theme.hpp"
#include "gui/ui.hpp"

#include <imgui_internal.h>

#include <algorithm>
#include <array>
#include <cctype>
#include <cmath>
#include <numbers>
#include <optional>
#include <string>
#include <unordered_map>

namespace ui {
using scale::px;
namespace tokens = theme::tokens;

namespace {

// Unscaled sizes: the icon buttons, the label column of fields (the web app's .field)
constexpr float ICON_BUTTON = 28.f;
constexpr float LABEL_COLUMN = 64.f;

ImU32 u32(ImVec4 color, float alpha = 1.f) {
	return ImGui::ColorConvertFloat4ToU32({color.x, color.y, color.z, color.w * alpha});
}

ImVec4 toVec4(sf::Color color) {
	return {color.r / 255.f, color.g / 255.f, color.b / 255.f, color.a / 255.f};
}

// The state of the sections
sections::Store store;
std::string scopeTab = "app";
panel_layout::Side scopePanel = panel_layout::Side::Left;
// The keys of each panel's sections, on this frame and the last one (for Collapse all)
struct PanelKeys {
	std::vector<std::string> current, last;
	int frame = -1;
};
std::array<PanelKeys, 2> panelKeys;

PanelKeys& keysOf(panel_layout::Side side) {
	return panelKeys[side == panel_layout::Side::Left ? 0 : 1];
}

// A card's motion and the height its content had when last drawn
struct Card {
	sections::Fold fold;
	float height = 0.f;
	int frame = -1;
};
std::unordered_map<std::string, Card> cards;

// The section being drawn (between beginSection and endSection)
struct Open {
	Card* card = nullptr;
	ImVec2 min;           // top left of the card
	float width = 0.f;    // of the card
	float top = 0.f;      // where the content starts (below the header)
	float progress = 1.f; // eased unfolding
	float pad = 0.f;      // inside the card's edge
	float workMax = 0.f, regionMax = 0.f, cursorMax = 0.f;
	bool clipped = false;
};
std::optional<Open> drawing;

// The raised card surface (the web app's --card)
ImVec4 cardColour() {
	return toVec4(theme::colors().card);
}

// The card's background and border behind what was drawn on channel 1, then one draw list again
void finishCard(ImDrawList* draw, ImVec2 min, ImVec2 max, float headerBottom, float progress) {
	const theme::Colors& t = theme::colors();
	draw->ChannelsSetCurrent(0);
	float radius = px(tokens::RADIUS_CARD);
	draw->AddRectFilled(min, max, u32(cardColour()), radius);
	draw->AddRect(min, max, u32(toVec4(t.border)), radius, 0, px(tokens::BORDER));
	if (progress > 0.f) {
		// The rule under the header fades in as the card opens
		draw->AddLine({min.x + px(tokens::BORDER), headerBottom}, {max.x - px(tokens::BORDER), headerBottom},
		              u32(toVec4(t.border), progress), px(tokens::BORDER));
	}
	draw->ChannelsMerge();
}

} // namespace

void drawIcon(ImDrawList* draw, ImVec2 centre, float size, Icon icon, float angle, ImU32 colour) {
	float c = std::cos(angle);
	float s = std::sin(angle);
	auto at = [&](float x, float y) { return ImVec2{centre.x + x * c - y * s, centre.y + x * s + y * c}; };
	// A chevron pointing right (before the turn): its arms reach a quarter of the size back
	float arm = size * 0.5f;
	float depth = size * 0.25f;
	auto chevron = [&](float shift) {
		ImVec2 points[3] = {at(shift - depth / 2.f, -arm), at(shift + depth / 2.f, 0.f),
		                    at(shift - depth / 2.f, arm)};
		draw->AddPolyline(points, 3, colour, ImDrawFlags_None, std::max(1.f, px(1.75f)));
	};
	if (icon == Icon::DoubleChevron) {
		chevron(-size * 0.2f);
		chevron(size * 0.2f);
	} else {
		chevron(0.f);
	}
}

bool iconButton(const char* id, Icon icon, float angle, const char* tip) {
	const theme::Colors& t = theme::colors();
	float size = std::round(px(ICON_BUTTON));
	ImVec2 p = ImGui::GetCursorScreenPos();
	bool clicked = ImGui::InvisibleButton(id, {size, size});
	ImGuiID item = ImGui::GetItemID();
	bool held = ImGui::IsItemActive();
	float hover = hoverAmount(item);
	hoverDone(item, ImGui::IsItemHovered());
	ImDrawList* draw = ImGui::GetWindowDrawList();
	ImVec4 fill = held ? toVec4(t.tabSelected) : mix(toVec4(t.button), toVec4(t.accentDim), hover);
	ImVec2 max{p.x + size, p.y + size};
	float radius = px(tokens::RADIUS_CONTROL);
	draw->AddRectFilled(p, max, u32(fill), radius);
	draw->AddRect(p, max, u32(mix(toVec4(t.border), ACCENT, hover * 0.6f)), radius, 0, px(tokens::BORDER));
	// Pressed, the glyph moves down a pixel (as the web app's buttons)
	ImVec2 centre{p.x + size / 2.f, p.y + size / 2.f + (held ? px(1.f) : 0.f)};
	drawIcon(draw, centre, size * (icon == Icon::DoubleChevron ? 0.36f : 0.32f), icon, angle,
	         u32(mix(MUTED, toVec4(t.uiText), std::max(hover, held ? 1.f : 0.f))));
	if (tip) {
		tooltip(tip);
	}
	return clicked;
}

sections::Store& sectionStore() {
	return store;
}

void setSectionScope(std::string_view tab, panel_layout::Side panel) {
	scopeTab = tab;
	scopePanel = panel;
	PanelKeys& keys = keysOf(panel);
	int frame = ImGui::GetFrameCount();
	if (keys.frame != frame) {
		keys.last = std::move(keys.current);
		keys.current.clear();
		keys.frame = frame;
	}
}

bool beginSection(const char* title, const char* id) {
	if (drawing) {
		endSection(); // one left open by mistake: close it rather than break the draw list
	}
	std::string key = sections::key(scopeTab, id ? std::string(id) : sections::slug(title));
	keysOf(scopePanel).current.push_back(key);
	bool open = store.open(key);
	auto [it, added] = cards.try_emplace(key);
	Card& card = it->second;
	if (added) {
		card.fold = sections::Fold(open); // as it was: no motion on the first frame
	}
	int frame = ImGui::GetFrameCount();
	if (card.frame != frame) {
		card.fold.step(open, card.frame == frame - 1 ? ImGui::GetIO().DeltaTime : 0.f, reducedMotion());
		card.frame = frame;
	}
	float progress = card.fold.progress();

	const theme::Colors& t = theme::colors();
	ImGuiWindow* window = ImGui::GetCurrentWindow();
	ImDrawList* draw = ImGui::GetWindowDrawList();
	draw->ChannelsSplit(2);
	draw->ChannelsSetCurrent(1);

	// The header: the whole row is the button (Enter / Space with the keyboard)
	ImVec2 min = ImGui::GetCursorScreenPos();
	float width = ImGui::GetContentRegionAvail().x;
	float header = ImGui::GetFrameHeight() + px(tokens::SPACE_1);
	if (ImGui::InvisibleButton(("##" + key).c_str(), {width, header})) {
		store.toggle(key);
	}
	ImGuiID item = ImGui::GetItemID();
	float hover = hoverAmount(item);
	hoverDone(item, ImGui::IsItemHovered());
	float radius = px(tokens::RADIUS_CARD);
	if (hover > 0.f) {
		ImVec4 lit = toVec4(t.frameHover);
		draw->AddRectFilled(min, {min.x + width, min.y + header}, u32(lit, hover * 0.7f), radius,
		                    progress > 0.f ? ImDrawFlags_RoundCornersTop : ImDrawFlags_RoundCornersAll);
	}
	float pad = px(tokens::SPACE_3);
	{
		// The title as the dialogs' section headings: semibold accent capitals, spaced 0.08 em
		const Fonts& f = fonts();
		ImFont* font = f.section ? f.section : f.small;
		if (font) {
			ImGui::PushFont(font);
		}
		float tracking = 0.08f * px(tokens::FONT_SECTION) * theme::textScale();
		float x = min.x + pad;
		float y = min.y + (header - ImGui::GetTextLineHeight()) / 2.f;
		for (const char* c = title; *c; c++) {
			char upper[2] = {static_cast<char>(std::toupper(static_cast<unsigned char>(*c))), 0};
			draw->AddText({x, y}, u32(ACCENT2), upper);
			x += ImGui::CalcTextSize(upper).x + tracking;
		}
		if (font) {
			ImGui::PopFont();
		}
	}
	// The chevron in a small button at the end: up to fold, down to unfold, turning with the motion
	float box = std::round(header - 2.f * px(tokens::SPACE_1) - px(2.f));
	ImVec2 boxMin{min.x + width - pad / 2.f - box, min.y + (header - box) / 2.f};
	ImVec2 boxMax{boxMin.x + box, boxMin.y + box};
	// Solid with an edge, as the panel buttons: a see-through box was hard to find on the light theme's cards
	draw->AddRectFilled(boxMin, boxMax, u32(mix(toVec4(t.button), toVec4(t.accentDim), hover)),
	                    px(tokens::RADIUS_CONTROL));
	draw->AddRect(boxMin, boxMax, u32(mix(toVec4(t.border), ACCENT, hover * 0.6f)),
	              px(tokens::RADIUS_CONTROL), 0, px(tokens::BORDER));
	constexpr float pi = std::numbers::pi_v<float>;
	drawIcon(draw, {(boxMin.x + boxMax.x) / 2.f, (boxMin.y + boxMax.y) / 2.f}, box * 0.4f, Icon::Chevron,
	         pi / 2.f - pi * progress, u32(mix(MUTED, toVec4(t.uiText), hover)));

	if (progress <= 0.f) {
		// Folded: the header alone
		finishCard(draw, min, {min.x + width, min.y + header}, min.y + header, 0.f);
		return false;
	}

	// The content: inside the card's padding, clipped to the part unfolded so far
	Open o;
	o.card = &card;
	o.min = min;
	o.width = width;
	o.progress = progress;
	o.pad = pad;
	o.top = min.y + header;
	o.cursorMax = window->DC.CursorMaxPos.y;
	o.clipped = progress < 1.f;
	if (o.clipped) {
		float shown = card.height * progress;
		ImGui::PushClipRect({min.x, o.top}, {min.x + width, o.top + shown}, true);
		ImGui::PushStyleVar(ImGuiStyleVar_Alpha, ImGui::GetStyle().Alpha * progress);
	}
	o.workMax = window->WorkRect.Max.x;
	o.regionMax = window->ContentRegionRect.Max.x;
	float right = min.x + width - pad;
	window->WorkRect.Max.x = std::min(window->WorkRect.Max.x, right);
	window->ContentRegionRect.Max.x = std::min(window->ContentRegionRect.Max.x, right);
	ImGui::SetCursorScreenPos({min.x + pad, o.top + px(tokens::SPACE_2)});
	ImGui::BeginGroup(); // labels and SameLine(x) are relative to the card
	drawing = o;
	return true;
}

void endSection() {
	if (!drawing) {
		return;
	}
	Open o = *drawing;
	drawing.reset();
	ImGui::EndGroup();
	ImGuiWindow* window = ImGui::GetCurrentWindow();
	float bottom = ImGui::GetItemRectMax().y + px(tokens::SPACE_3);
	o.card->height = std::max(0.f, bottom - o.top);
	window->WorkRect.Max.x = o.workMax;
	window->ContentRegionRect.Max.x = o.regionMax;
	if (o.clipped) {
		ImGui::PopStyleVar();
		ImGui::PopClipRect();
		bottom = o.top + o.card->height * o.progress;
		// The hidden rest of the content does not make the panel scroll
		window->DC.CursorMaxPos.y = o.cursorMax;
	}
	ImGui::SetCursorScreenPos({o.min.x, bottom});
	ImGui::Dummy({o.width, 0.f});
	finishCard(ImGui::GetWindowDrawList(), o.min, {o.min.x + o.width, bottom}, o.top, o.progress);
}

void openSection(const char* id) {
	store.set(sections::key(scopeTab, id), true);
}

bool anySectionOpen(panel_layout::Side panel) {
	return store.anyOpen(keysOf(panel).last);
}

void setAllSections(panel_layout::Side panel, bool open) {
	store.setAll(keysOf(panel).last, open);
}

void foldAllButton(panel_layout::Side panel) {
	bool any = anySectionOpen(panel);
	constexpr float pi = std::numbers::pi_v<float>;
	if (iconButton(panel == panel_layout::Side::Left ? "##fold_left" : "##fold_right", Icon::DoubleChevron,
	               any ? -pi / 2.f : pi / 2.f, any ? "Collapse all sections" : "Expand all sections")) {
		setAllSections(panel, !any);
	}
}

void field(const char* label) {
	float start = ImGui::GetCursorScreenPos().x;
	ImGui::AlignTextToFramePadding();
	ImGui::PushStyleColor(ImGuiCol_Text, MUTED);
	ImGui::TextUnformatted(label);
	ImGui::PopStyleColor();
	ImGui::SameLine(0.f, 0.f);
	float column = std::max(px(LABEL_COLUMN), ImGui::GetCursorScreenPos().x - start + px(tokens::SPACE_2));
	ImGui::SetCursorScreenPos({start + column, ImGui::GetCursorScreenPos().y});
	ImGui::SetNextItemWidth(-FLT_MIN);
}

} // namespace ui
