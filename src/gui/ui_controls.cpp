// Controls drawn by the app itself so that both apps look alike: the playback buttons' icons and the
// checkboxes and radio buttons (the web app's shared/media-icon.ts and the inputs in styles.scss)
#include "gui/scale.hpp"
#include "gui/theme.hpp"
#include "gui/ui.hpp"

#include <imgui_internal.h>

#include <algorithm>
#include <cmath>

namespace ui {
using scale::px;
namespace tokens = theme::tokens;

namespace {

ImVec4 toVec4(sf::Color color) {
	return {color.r / 255.f, color.g / 255.f, color.b / 255.f, color.a / 255.f};
}

// The web app's shapes: coordinates in a box of 16 around the centre
void drawMediaIcon(ImDrawList* draw, ImVec2 centre, float size, MediaIcon icon, ImU32 colour) {
	float unit = size / 16.f;
	auto at = [&](float x, float y) { return ImVec2{centre.x + x * unit, centre.y + y * unit}; };
	// A triangle from its flat side at x to its tip (direction 1: pointing right)
	auto triangle = [&](float x, float half, float depth, float direction) {
		ImVec2 top = at(x, -half);
		ImVec2 bottom = at(x, half);
		ImVec2 tip = at(x + direction * depth, 0.f);
		if (direction > 0.f) {
			draw->AddTriangleFilled(top, tip, bottom, colour);
		} else {
			draw->AddTriangleFilled(tip, top, bottom, colour);
		}
	};
	auto bar = [&](float x, float half, float width) {
		draw->AddRectFilled(at(x - width / 2.f, -half), at(x + width / 2.f, half), colour, unit);
	};
	switch (icon) {
	case MediaIcon::Start:
		bar(-5.f, 5.9f, 1.75f);
		triangle(4.9f, 6.2f, 8.6f, -1.f);
		break;
	case MediaIcon::UnitBack:
		triangle(0.3f, 5.6f, 7.2f, -1.f);
		triangle(6.9f, 5.6f, 7.2f, -1.f);
		break;
	case MediaIcon::Back:
		triangle(3.9f, 6.2f, 8.6f, -1.f);
		break;
	case MediaIcon::Play:
	case MediaIcon::Forward:
		triangle(-3.9f, 6.2f, 8.6f, 1.f);
		break;
	case MediaIcon::Pause:
		bar(-2.75f, 5.4f, 2.75f);
		bar(2.75f, 5.4f, 2.75f);
		break;
	case MediaIcon::UnitForward:
		triangle(-0.3f, 5.6f, 7.2f, 1.f);
		triangle(-6.9f, 5.6f, 7.2f, 1.f);
		break;
	case MediaIcon::End:
		bar(5.f, 5.9f, 1.75f);
		triangle(-4.9f, 6.2f, 8.6f, 1.f);
		break;
	}
}

// A checkbox or radio button: a box (or circle) the height of the web app's and its label, clickable
// over the whole height of a row of controls. Returns true when clicked.
bool toggle(const char* label, bool on, bool round) {
	ImGuiWindow* window = ImGui::GetCurrentWindow();
	if (window->SkipItems) {
		return false;
	}
	const ImGuiStyle& style = ImGui::GetStyle();
	const theme::Colors& t = theme::colors();
	ImGuiID id = window->GetID(label);
	ImVec2 text = ImGui::CalcTextSize(label, nullptr, true);
	float box = std::round(px(tokens::CHECK_SIZE) * theme::textScale());
	float height = ImGui::GetFrameHeight();
	ImVec2 pos = window->DC.CursorPos;
	// A label wider than the room left (the racers' two columns) ends in "..."
	float room = ImGui::GetContentRegionAvail().x - box - style.ItemInnerSpacing.x;
	float shown = room > box ? std::min(text.x, room) : text.x;
	float width = box + (text.x > 0.f ? style.ItemInnerSpacing.x + shown : 0.f);
	ImRect row(pos, {pos.x + width, pos.y + height});
	ImGui::ItemSize(row, style.FramePadding.y);
	if (!ImGui::ItemAdd(row, id)) {
		return false;
	}
	bool hovered = false;
	bool held = false;
	bool pressed = ImGui::ButtonBehavior(row, id, &hovered, &held);
	if (pressed) {
		ImGui::MarkItemEdited(id);
	}
	float hover = hoverAmount(id);
	hoverDone(id, hovered);
	ImGui::RenderNavCursor(row, id);

	ImVec2 min{pos.x, pos.y + std::round((height - box) / 2.f)};
	ImVec2 max{min.x + box, min.y + box};
	float radius = round ? box / 2.f : px(tokens::RADIUS_CHIP);
	ImVec4 edge = on ? ACCENT : mix(toVec4(t.borderStrong), ACCENT, hover);
	// GetColorU32 applies the disabled and fading alpha
	window->DrawList->AddRectFilled(min, max, ImGui::GetColorU32(on ? ACCENT : toVec4(t.frame)), radius);
	window->DrawList->AddRect(min, max, ImGui::GetColorU32(edge), radius, 0, px(tokens::BORDER));
	if (on) {
		ImU32 mark = ImGui::GetColorU32(toVec4(theme::textOn(t.accent)));
		if (round) {
			window->DrawList->AddCircleFilled({min.x + box / 2.f, min.y + box / 2.f}, box * 0.2f, mark);
		} else {
			float inset = std::round(box * 0.22f);
			ImGui::RenderCheckMark(window->DrawList, {min.x + inset, min.y + inset}, mark, box - 2.f * inset);
		}
	}
	if (text.x > 0.f) {
		ImVec2 from{max.x + style.ItemInnerSpacing.x, pos.y + style.FramePadding.y};
		if (shown < text.x) {
			ImGui::RenderTextEllipsis(window->DrawList, from, {row.Max.x, from.y + text.y}, row.Max.x,
			                          row.Max.x, label, ImGui::FindRenderedTextEnd(label), &text);
		} else {
			ImGui::RenderText(from, label);
		}
	}
	return pressed;
}

} // namespace

bool mediaButton(const char* id, MediaIcon icon, ImVec2 size, const char* label, ButtonKind kind) {
	ImGui::PushID(id);
	bool clicked = button("##media", size, kind);
	ImGui::PopID();
	ImVec2 min = ImGui::GetItemRectMin();
	ImVec2 max = ImGui::GetItemRectMax();
	const theme::Colors& t = theme::colors();
	ImU32 colour =
	    ImGui::GetColorU32(toVec4(kind == ButtonKind::Primary ? theme::textOn(t.accent) : t.uiText));
	// No larger than the button's inside (large interface scales squeeze the buttons)
	float box = std::min(px(tokens::SPACE_4) * theme::textScale(), max.x - min.x - px(tokens::SPACE_1));
	ImVec2 centre{(min.x + max.x) / 2.f, (min.y + max.y) / 2.f};
	ImDrawList* draw = ImGui::GetWindowDrawList();
	if (label) {
		ImVec2 text = ImGui::CalcTextSize(label);
		float gap = px(tokens::SPACE_1);
		float whole = box + gap + text.x;
		if (whole <= max.x - min.x - px(tokens::SPACE_1)) {
			float left = std::round(centre.x - whole / 2.f);
			draw->AddText({left + box + gap, std::round(centre.y - text.y / 2.f)}, colour, label);
			centre.x = left + box / 2.f;
		}
	}
	drawMediaIcon(draw, centre, box, icon, colour);
	return clicked;
}

bool checkbox(const char* label, bool* on) {
	if (!toggle(label, *on, false)) {
		return false;
	}
	*on = !*on;
	return true;
}

bool radioButton(const char* label, bool selected) {
	return toggle(label, selected, true);
}

} // namespace ui
