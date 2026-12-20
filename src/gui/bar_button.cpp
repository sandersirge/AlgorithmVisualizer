#include "gui/bar_button.hpp"

#include "gui/scale.hpp"
#include "gui/theme.hpp"
#include "gui/ui.hpp"

#include <algorithm>
#include <cmath>
#include <cstdlib>

namespace bar {
using scale::px;
namespace tokens = theme::tokens;

namespace {

ImVec4 vec4(sf::Color c, float alpha = 1.f) {
	return {c.r / 255.f, c.g / 255.f, c.b / 255.f, c.a / 255.f * alpha};
}

ImU32 u32(ImVec4 c) {
	return ImGui::GetColorU32(c);
}

// Calls f(text, width) for each cap
template <typename F>
void eachCap(std::string_view keys, F f) {
	while (!keys.empty()) {
		std::string key(keys.substr(0, keys.find(' ')));
		keys.remove_prefix(std::min(keys.size(), key.size() + 1));
		f(key, std::max(capHeight(), ImGui::CalcTextSize(key.c_str()).x + px(10.f)));
	}
}

} // namespace

void drawLines(ImDrawList* draw, ImVec2 centre, float size, std::string_view icon, ImU32 colour) {
	std::string text(icon);
	const char* at = text.c_str();
	float unit = size / 16.f;
	float thick = std::max(1.f, px(1.5f));
	auto number = [&at] {
		char* end = nullptr;
		float value = std::strtof(at, &end);
		at = end;
		return value;
	};
	auto stroke = [&] { draw->PathStroke(colour, ImDrawFlags_None, thick); };
	while (*at) {
		char command = *at++;
		if (command == 'M') {
			stroke();
		}
		if (command == 'M' || command == 'L') {
			float x = number();
			float y = number();
			draw->PathLineTo({centre.x + x * unit, centre.y + y * unit});
		} else if (command == 'O') {
			stroke();
			float x = number();
			float y = number();
			float r = number();
			ImVec2 middle{centre.x + x * unit, centre.y + y * unit};
			if (r < 1.f) {
				// A dot: ImGui leaves out outlines this small
				draw->AddCircleFilled(middle, r * unit + thick / 2.f, colour);
			} else {
				draw->AddCircle(middle, r * unit, colour, 0, thick);
			}
		}
	}
	stroke();
}

float faceWidth(const Face& face) {
	float text = face.text.empty() ? 0.f : ImGui::CalcTextSize(face.text.c_str()).x;
	if (text <= 0.f) {
		return std::round(px(BUTTON));
	}
	float icon = face.icon.empty() ? 0.f : px(ICON) + px(tokens::SPACE_1) + px(2.f);
	return std::round(text + icon + 2.f * px(tokens::SPACE_2));
}

bool button(std::string_view id, const Face& face, const std::string& tip) {
	const theme::Colors& t = theme::colors();
	ImVec2 size{faceWidth(face), buttonHeight()};
	ImVec2 p = ImGui::GetCursorScreenPos();
	ImGui::BeginDisabled(!face.enabled);
	bool clicked = ImGui::InvisibleButton(std::string(id).c_str(), size);
	bool held = ImGui::IsItemActive();
	bool focused = ImGui::IsItemFocused() && ImGui::GetIO().NavVisible;
	ImGuiID item = ImGui::GetItemID();
	float hover = ui::hoverAmount(item);
	ui::hoverDone(item, ImGui::IsItemHovered());
	ImGui::EndDisabled();
	ImDrawList* draw = ImGui::GetWindowDrawList();
	ImVec2 max{p.x + size.x, p.y + size.y};
	float radius = px(tokens::RADIUS_CONTROL);
	if (face.active || held) {
		draw->AddRectFilled(p, max, u32(vec4(t.tabSelected)), radius);
	} else if (face.raised) {
		draw->AddRectFilled(p, max, u32(ui::mix(vec4(t.button), vec4(t.accentDim), hover)), radius);
	} else if (hover > 0.f) {
		draw->AddRectFilled(p, max, u32(vec4(t.accentDim, hover)), radius);
	}
	if (face.active || face.raised) {
		draw->AddRect(p, max,
		              u32(face.active ? ui::ACCENT
		                  : face.soft ? ui::mix(vec4(t.border), ui::ACCENT, hover * 0.6f)
		                              : vec4(t.borderStrong)),
		              radius, 0, px(tokens::BORDER));
	}
	if (focused) {
		draw->AddRect(p, max, u32(ui::ACCENT), radius, 0, px(tokens::FOCUS_RING));
	}
	ImVec4 ink = ui::mix(ui::MUTED, vec4(t.uiText), face.active ? 1.f : std::max(hover, 0.35f));
	ink.w *= face.enabled ? 1.f : 0.4f;
	float x = p.x + px(tokens::SPACE_2);
	float y = p.y + size.y / 2.f + (held ? px(1.f) : 0.f);
	if (!face.icon.empty()) {
		float centre = face.text.empty() ? p.x + size.x / 2.f : x + px(ICON) / 2.f;
		drawLines(draw, {centre, y}, px(ICON), face.icon, u32(ink));
		x += px(ICON) + px(tokens::SPACE_1) + px(2.f);
	}
	if (!face.text.empty()) {
		draw->AddText({x, y - ImGui::GetTextLineHeight() / 2.f}, u32(ink), face.text.c_str());
	}
	if (!tip.empty()) {
		ui::tooltip(tip.c_str());
	}
	return clicked && face.enabled;
}

float buttonHeight() {
	return std::round(px(BUTTON) * std::max(1.f, theme::textScale() * 0.9f));
}

float capHeight() {
	return ImGui::GetTextLineHeight() + px(tokens::SPACE_1);
}

float capsWidth(std::string_view keys) {
	float width = 0.f;
	eachCap(keys, [&](const std::string&, float w) { width += w + px(tokens::SPACE_1); });
	return std::max(0.f, width - px(tokens::SPACE_1));
}

float keyCaps(ImVec2 p, std::string_view keys) {
	const theme::Colors& t = theme::colors();
	ImDrawList* draw = ImGui::GetWindowDrawList();
	float x = p.x;
	eachCap(keys, [&](const std::string& key, float w) {
		ImVec2 max{x + w, p.y + capHeight()};
		float text = ImGui::CalcTextSize(key.c_str()).x;
		draw->AddRectFilled({x, p.y}, max, u32(vec4(t.panel2)), px(tokens::RADIUS_CHIP));
		draw->AddRect({x, p.y}, max, u32(vec4(t.borderStrong)), px(tokens::RADIUS_CHIP), 0,
		              px(tokens::BORDER));
		draw->AddText({x + (w - text) / 2.f, p.y + px(tokens::SPACE_1) / 2.f}, u32(vec4(t.uiText)),
		              key.c_str());
		x += w + px(tokens::SPACE_1);
	});
	return x;
}

} // namespace bar
