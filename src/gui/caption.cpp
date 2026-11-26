#include "gui/caption.hpp"

namespace caption {
using scale::px;

namespace {

ImFont* captionFont = nullptr;

ImU32 toU32(sf::Color color) {
	return IM_COL32(color.r, color.g, color.b, color.a);
}

} // namespace

void setFont(ImFont* font) {
	captionFont = font;
}

ImFont* font() {
	return captionFont ? captionFont : ImGui::GetFont();
}

void draw(sf::FloatRect area, const Caption& parts) {
	if (parts.empty()) {
		return;
	}
	ImFont* f = font();
	float size = f->FontSize;
	float width = 0;
	for (const CaptionPart& part : parts) {
		width += f->CalcTextSizeA(size, 1e9f, 0.f, part.text.c_str()).x;
	}
	// Shrink long sentences to fit the area
	float maxWidth = area.size.x - px(24.f);
	if (width > maxWidth) {
		size *= maxWidth / width;
		width = maxWidth;
	}
	ImDrawList* list = ImGui::GetBackgroundDrawList();
	float x = area.position.x + (area.size.x - width) / 2.f;
	float y = area.position.y + (height() - size) / 2.f - px(2.f);
	list->AddRectFilled({x - px(12.f), y - px(5.f)}, {x + width + px(12.f), y + size + px(5.f)},
	                    IM_COL32(18, 20, 26, 220), px(8.f));
	for (const CaptionPart& part : parts) {
		list->AddText(f, size, {x, y}, toU32(part.color), part.text.c_str());
		x += f->CalcTextSizeA(size, 1e9f, 0.f, part.text.c_str()).x;
	}
}

void label(ImVec2 center, const std::string& text, ImU32 color, float size, bool background) {
	ImFont* f = ImGui::GetFont();
	ImVec2 extent = f->CalcTextSizeA(size, 1e9f, 0.f, text.c_str());
	ImVec2 corner{center.x - extent.x / 2.f, center.y - extent.y / 2.f};
	ImDrawList* list = ImGui::GetBackgroundDrawList();
	if (background) {
		list->AddRectFilled({corner.x - px(3.f), corner.y - px(1.f)},
		                    {corner.x + extent.x + px(3.f), corner.y + extent.y + px(1.f)},
		                    IM_COL32(18, 20, 26, 200), px(4.f));
	}
	list->AddText(f, size, corner, color, text.c_str());
}

} // namespace caption
