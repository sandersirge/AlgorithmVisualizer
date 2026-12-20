#include "gui/caption.hpp"

#include "gui/motion.hpp"
#include "gui/theme.hpp"

namespace caption {
using scale::px;

namespace {

ImFont* captionFont = nullptr;
float sideRoom = 0.f;

ImU32 toU32(sf::Color color) {
	return IM_COL32(color.r, color.g, color.b, color.a);
}

sf::Color fromU32(ImU32 color) {
	return {static_cast<std::uint8_t>(color >> IM_COL32_R_SHIFT),
	        static_cast<std::uint8_t>(color >> IM_COL32_G_SHIFT),
	        static_cast<std::uint8_t>(color >> IM_COL32_B_SHIFT),
	        static_cast<std::uint8_t>(color >> IM_COL32_A_SHIFT)};
}

// The box behind captions and labels, with an alpha
sf::Color box(std::uint8_t alpha) {
	sf::Color c = theme::colors().captionBg;
	c.a = alpha;
	return c;
}

} // namespace

void setFont(ImFont* font) {
	captionFont = font;
}

ImFont* font() {
	return captionFont ? captionFont : ImGui::GetFont();
}

void setSideRoom(float pixels) {
	sideRoom = pixels;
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
	float maxWidth = area.size.x - px(24.f) - 2.f * sideRoom;
	if (width > maxWidth) {
		size *= maxWidth / width;
		width = maxWidth;
	}
	ImDrawList* list = ImGui::GetBackgroundDrawList();
	float x = area.position.x + (area.size.x - width) / 2.f;
	float y = area.position.y + (height() - size) / 2.f - px(2.f);
	list->AddRectFilled({x - px(12.f), y - px(5.f)}, {x + width + px(12.f), y + size + px(5.f)},
	                    toU32(box(220)), px(8.f));
	// Text colours are checked against the box as it shows over the canvas
	sf::Color behind = motion::mix(theme::CANVAS, box(255), 220.f / 255.f);
	for (const CaptionPart& part : parts) {
		sf::Color colour = theme::captionColor(part.color, behind, theme::TEXT);
		list->AddText(f, size, {x, y}, toU32(colour), part.text.c_str());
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
		                    {corner.x + extent.x + px(3.f), corner.y + extent.y + px(1.f)}, toU32(box(200)),
		                    px(4.f));
		// Mark colours as text: readable on the box
		sf::Color ink = fromU32(color);
		std::uint8_t alpha = ink.a;
		ink = theme::readable(ink, motion::mix(theme::CANVAS, box(255), 200.f / 255.f));
		ink.a = alpha;
		color = toU32(ink);
	}
	list->AddText(f, size, corner, color, text.c_str());
}

} // namespace caption
