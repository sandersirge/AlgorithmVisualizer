#include "gui/app.hpp"

#include "core/scenario.hpp"
#include "core/settings.hpp"
#include "core/version.hpp"
#include "gui/caption.hpp"
#include "gui/graph_mode.hpp"
#include "gui/grid_mode.hpp"
#include "gui/scale.hpp"
#include "gui/sort_mode.hpp"
#include "gui/structures_mode.hpp"
#include "gui/theme.hpp"
#include "gui/ui.hpp"
#include "gui/window_icon.hpp"

#include <SFML/Config.hpp>
#include <SFML/Graphics/Image.hpp>
#include <SFML/Graphics/RectangleShape.hpp>
#include <SFML/Graphics/Texture.hpp>
#include <SFML/Graphics/VertexArray.hpp>
#include <SFML/Graphics/View.hpp>
#include <SFML/System/Clock.hpp>
#include <SFML/Window/VideoMode.hpp>
#include <imgui-SFML.h>
#include <imgui.h>

#include <algorithm>
#include <chrono>
#include <cmath>
#include <filesystem>
#include <format>
#include <fstream>
#include <initializer_list>
#include <numbers>
#include <utility>

namespace {

// The step log covers at most this many steps (bogo sort never ends)
constexpr std::size_t STEP_LOG_LIMIT = 100'000;
// A GIF recording stops by itself after this many frames
constexpr int MAX_RECORDED_FRAMES = 3000;
// Recording captures at most this often (seconds): 25 frames a second
constexpr float RECORD_INTERVAL = 0.04f;
// How long the last frame of a GIF shows (hundredths of a second)
constexpr int LAST_FRAME_DELAY = 150;

// A path as UTF-8 text (path::string() may throw for characters outside the code page)
std::string displayPath(const std::filesystem::path& path) {
	std::u8string text = path.u8string();
	return {text.begin(), text.end()};
}

// The drawing area with its border, in whole window pixels
sf::IntRect pixelArea(sf::FloatRect area, float border, sf::Vector2u window) {
	int left = std::max(0, static_cast<int>(std::floor(area.position.x - border)));
	int top = std::max(0, static_cast<int>(std::floor(area.position.y - border)));
	int right = std::min(static_cast<int>(window.x),
	                     static_cast<int>(std::ceil(area.position.x + area.size.x + border)));
	int bottom = std::min(static_cast<int>(window.y),
	                      static_cast<int>(std::ceil(area.position.y + area.size.y + border)));
	return {{left, top}, {std::max(1, right - left), std::max(1, bottom - top)}};
}

// The drawing area's soft vignette: from the canvas colour this far (unscaled pixels) inside the edge
// to theme canvasEdge at the edge (the web app's .stage .canvas inset shadow)
constexpr float VIGNETTE = 72.f;

void drawVignette(sf::RenderTarget& target, sf::FloatRect rect, float width) {
	width = std::min({width, rect.size.x / 2.f, rect.size.y / 2.f});
	sf::Vector2f a = rect.position;
	sf::Vector2f b = rect.position + rect.size;
	const sf::Vector2f outer[] = {a, {b.x, a.y}, b, {a.x, b.y}};
	const sf::Vector2f inner[] = {a + sf::Vector2f{width, width},
	                              {b.x - width, a.y + width},
	                              b - sf::Vector2f{width, width},
	                              {a.x + width, b.y - width}};
	sf::VertexArray ring(sf::PrimitiveType::TriangleStrip);
	for (int i = 0; i <= 4; i++) {
		ring.append({outer[i % 4], theme::colors().canvasEdge});
		ring.append({inner[i % 4], theme::CANVAS});
	}
	target.draw(ring);
}

// The first font file that exists, or nullptr
const char* firstExisting(std::initializer_list<const char*> paths) {
	for (const char* path : paths) {
		std::error_code error;
		if (std::filesystem::exists(path, error)) {
			return path;
		}
	}
	return nullptr;
}

constexpr ImGuiWindowFlags PANEL_FLAGS = ImGuiWindowFlags_NoMove | ImGuiWindowFlags_NoResize |
                                         ImGuiWindowFlags_NoCollapse | ImGuiWindowFlags_NoTitleBar |
                                         ImGuiWindowFlags_NoBringToFrontOnFocus;

void placeNextWindow(float x, float y, float width, float height) {
	ImGui::SetNextWindowPos(ImVec2{x, y});
	ImGui::SetNextWindowSize(ImVec2{width, height});
}

// The window size at scale 1 and the smallest one the layout works with
constexpr sf::Vector2u DESIGN_SIZE{1500u, 900u};
constexpr sf::Vector2u MINIMUM_SIZE{1000u, 650u};

// A size at the given interface scale, kept on the screen (90% of its width, 85% of its height)
sf::Vector2u scaledSize(sf::Vector2u size, float factor) {
	sf::Vector2u desktop = sf::VideoMode::getDesktopMode().size;
	auto fit = [factor](unsigned value, unsigned screen, unsigned percent) {
		unsigned limit = std::max(1u, screen * percent / 100);
		return std::min(static_cast<unsigned>(std::lround(static_cast<float>(value) * factor)), limit);
	};
	return {fit(size.x, desktop.x, 90), fit(size.y, desktop.y, 85)};
}

} // namespace

App::App() : window_(sf::VideoMode(scaledSize(DESIGN_SIZE, 1.f)), "Algorithm Visualizer") {
	window_.setVerticalSyncEnabled(true);
	setWindowIcon(window_);
#ifdef _WIN32
	file_dialog::setOwner(window_.getNativeHandle());
#endif
	imguiReady_ = ImGui::SFML::Init(window_, false);
	ImGui::GetIO().IniFilename = nullptr; // the layout is fixed; App keeps its own settings file
	// Tab moves the keyboard focus through the panels' controls (arrows, Space and Enter then work on
	// them); without a visible focus the keys stay the tabs' shortcuts (see run())
	ImGui::GetIO().ConfigFlags |= ImGuiConfigFlags_NavEnableKeyboard;
	ImGui::GetIO().ConfigNavCaptureKeyboard = false;
	applyScale(wantedScale());
	if (scale::factor() > 1.f) {
		window_.setSize(scaledSize(DESIGN_SIZE, scale::factor()));
		window_.setView(sf::View(sf::FloatRect({0.f, 0.f}, sf::Vector2f(window_.getSize()))));
	}

	modes_.push_back(std::make_unique<SortMode>());
	modes_.push_back(std::make_unique<GridMode>());
	modes_.push_back(std::make_unique<GraphMode>());
	modes_.push_back(std::make_unique<StructuresMode>());
}

App::~App() {
	if (imguiReady_) {
		ImGui::SFML::Shutdown();
	}
}

float App::wantedScale() const {
	return scaleSetting_ > 0.f ? scaleSetting_ : scale::detect(window_.getNativeHandle());
}

void App::applyScale(float factor) {
	scale::setFactor(factor);
	ui::applyTheme();
	if (imguiReady_) {
		loadFonts();
	}
	window_.setMinimumSize(scaledSize(MINIMUM_SIZE, scale::factor()));
}

// System fonts when installed (sharper than the small built-in bitmap font of ImGui): a UI font in
// three sizes, a semibold one for headings and a monospace one for pseudocode. Sizes follow the
// interface scale, so this runs again (between frames) when the scale changes.
void App::loadFonts() {
	ImGuiIO& io = ImGui::GetIO();
	io.Fonts->Clear();
	const char* regular = firstExisting({"C:/Windows/Fonts/segoeui.ttf", "/System/Library/Fonts/SFNS.ttf",
	                                     "/usr/share/fonts/truetype/dejavu/DejaVuSans.ttf",
	                                     "/usr/share/fonts/TTF/DejaVuSans.ttf"});
	const char* semibold = firstExisting({"C:/Windows/Fonts/seguisb.ttf", "/System/Library/Fonts/SFNS.ttf",
	                                      "/usr/share/fonts/truetype/dejavu/DejaVuSans-Bold.ttf",
	                                      "/usr/share/fonts/TTF/DejaVuSans-Bold.ttf"});
	const char* mono = firstExisting({"C:/Windows/Fonts/consola.ttf", "/System/Library/Fonts/Menlo.ttc",
	                                  "/usr/share/fonts/truetype/dejavu/DejaVuSansMono.ttf",
	                                  "/usr/share/fonts/TTF/DejaVuSansMono.ttf"});
	// Latin text plus the arrows and symbols used in captions, buttons and pseudocode
	static ImVector<ImWchar> ranges;
	if (ranges.empty()) {
		ImFontGlyphRangesBuilder builder;
		builder.AddRanges(io.Fonts->GetGlyphRangesDefault());
		builder.AddText("\u2190\u2192\u2191\u2193\u2194\u2264\u2265\u2260\u221E\u00B7\u2026\u25B2\u2713\u00D7"
		                "\u00AB\u00BB\u2013");
		builder.BuildRanges(&ranges);
	}
	// Sizes are the design tokens' em sizes (the web app's font sizes), as ImGui line heights
	auto load = [&](const char* path, float em) -> ImFont* {
		return path ? io.Fonts->AddFontFromFileTTF(path,
		                                           scale::px(ui::fontPixels(path, em)) * theme::textScale(),
		                                           nullptr, ranges.Data)
		            : nullptr;
	};
	namespace tokens = theme::tokens;
	ui::Fonts fonts;
	ImFont* captionFont = nullptr;
	fonts.body = load(regular, tokens::FONT_BODY); // the first font loaded is the default
	if (fonts.body) {
		fonts.small = load(regular, tokens::FONT_CAPTION);
		fonts.heading = load(semibold, tokens::FONT_TITLE);
		fonts.section = load(semibold, tokens::FONT_SECTION);
		fonts.strong = load(semibold, tokens::FONT_BODY);
		fonts.mono = load(mono, tokens::FONT_MONO);
		captionFont = load(regular, tokens::FONT_STAGE);
	} else {
		ImFontConfig config;
		config.SizePixels = std::round(scale::px(15.f) * theme::textScale());
		io.Fonts->AddFontDefault(&config);
	}
	if (!ImGui::SFML::UpdateFontTexture()) {
		io.Fonts->Clear();
		io.Fonts->AddFontDefault();
		fonts = {};
		captionFont = nullptr;
		(void)ImGui::SFML::UpdateFontTexture();
	}
	ui::setFonts(fonts);
	caption::setFont(captionFont);
}

float App::leftWidth() const {
	return std::round(scale::px(leftShown_.value()) * panelFit());
}

float App::rightWidth() const {
	return std::round(scale::px(rightShown_.value()) * panelFit());
}

float App::openWidth(panel_layout::Side side) const {
	float shown = side == panel_layout::Side::Left ? leftWidth() : rightWidth();
	return std::max(shown, std::round(scale::px(layout_.width(side)) * panelFit()));
}

float App::panelFit() const {
	// The side panels together leave the drawing area its share (a large scale in a small window)
	return panel_layout::fit(leftShown_.value(), rightShown_.value(),
	                         static_cast<float>(window_.getSize().x) / scale::factor());
}

void App::animatePanels(float dt, bool instant) {
	instant = instant || !panelsSettled_ || layout_.reducedMotion;
	panelsSettled_ = true;
	for (auto side : {panel_layout::Side::Left, panel_layout::Side::Right}) {
		panel_layout::Tween& shown = side == panel_layout::Side::Left ? leftShown_ : rightShown_;
		if (dragging_ == side && layout_.open(side)) {
			continue; // the drag sets the width itself
		}
		float target = panel_layout::shown(layout_, side, focus_);
		if (instant) {
			shown.jump(target);
		} else {
			shown.retarget(target);
			shown.step(dt);
		}
	}
	float bar = focus_ ? 0.f : 1.f;
	if (instant) {
		toolbarShown_.jump(bar);
	} else {
		toolbarShown_.retarget(bar);
		toolbarShown_.step(dt);
	}
}

void App::togglePanel(panel_layout::Side side) {
	layout_.open(side) = !layout_.open(side);
}

void App::panelEdge(panel_layout::Side side, float height) {
	using panel_layout::Side;
	bool left = side == Side::Left;
	float edge = left ? leftWidth() : static_cast<float>(window_.getSize().x) - rightWidth();
	float zone = scale::px(panel_layout::HANDLE);
	placeNextWindow(edge - zone / 2.f, 0.f, zone, height);
	ImGui::PushStyleVar(ImGuiStyleVar_WindowPadding, ImVec2{0.f, 0.f});
	ImGui::PushStyleVar(ImGuiStyleVar_WindowMinSize, ImVec2{1.f, 1.f});
	ImGui::PushStyleVar(ImGuiStyleVar_WindowBorderSize, 0.f);
	ImGui::Begin(left ? "##left_edge" : "##right_edge", nullptr,
	             ImGuiWindowFlags_NoDecoration | ImGuiWindowFlags_NoMove | ImGuiWindowFlags_NoBackground |
	                 ImGuiWindowFlags_NoSavedSettings | ImGuiWindowFlags_NoNav |
	                 ImGuiWindowFlags_NoFocusOnAppearing);
	ImGui::PopStyleVar(3);
	ImGui::InvisibleButton("edge", ImVec2{zone, height});
	const ImGuiIO& io = ImGui::GetIO();
	panel_layout::Tween& shown = left ? leftShown_ : rightShown_;
	if (ImGui::IsItemActivated()) {
		dragging_ = side;
		dragMouse_ = io.MousePos.x;
		dragShown_ = shown.value();
		dragWidth_ = layout_.width(side);
	}
	bool active = ImGui::IsItemActive();
	if (active && dragging_ == side && io.MousePos.x != dragMouse_) {
		// Immediate: the edge follows the mouse; below the minimum it snaps shut (eased), and a
		// collapsed strip pulled out opens
		float moved = (io.MousePos.x - dragMouse_) / scale::factor();
		float other = (left ? rightShown_ : leftShown_).value();
		float window = static_cast<float>(window_.getSize().x) / scale::factor();
		panel_layout::Drag drag =
		    panel_layout::drag(side, dragShown_ + (left ? moved : -moved), dragWidth_, other, window);
		layout_.open(side) = drag.open;
		layout_.width(side) = drag.width;
		if (drag.open) {
			shown.jump(drag.width);
		}
	}
	if (ImGui::IsItemDeactivated()) {
		dragging_.reset();
	}
	bool hovered = ImGui::IsItemHovered();
	if (hovered && ImGui::IsMouseDoubleClicked(ImGuiMouseButton_Left)) {
		layout_.width(side) = panel_layout::limits(side).initial; // eased to the default width
		layout_.open(side) = true;
	}
	if (hovered || active) {
		ImGui::SetMouseCursor(ImGuiMouseCursor_ResizeEW);
		// A thin line in the accent colour marks the edge
		ImVec4 accent = ui::ACCENT;
		accent.w = active ? 1.f : 0.6f;
		float line = std::max(1.f, scale::px(2.f));
		ImGui::GetWindowDrawList()->AddRectFilled(
		    ImVec2{edge - line / 2.f, 0.f}, ImVec2{edge + line / 2.f, height}, ImGui::GetColorU32(accent));
	}
	if (!active) {
		ImGui::SetItemTooltip("Drag to resize, double-click for the default width");
	}
	ImGui::End();
}

sf::FloatRect App::canvasArea() const {
	auto size = sf::Vector2f(window_.getSize());
	float m = scale::px(theme::CANVAS_MARGIN);
	float top = toolbarHeight() + m;
	return {{leftWidth() + m, top},
	        {size.x - leftWidth() - rightWidth() - 2 * m,
	         size.y - top - scale::px(theme::PLAYBACK_HEIGHT) - statusHeight() - m}};
}

namespace {

// Any dialog, menu or open combo box
bool popupOpen() {
	return ImGui::IsPopupOpen("", ImGuiPopupFlags_AnyPopupId | ImGuiPopupFlags_AnyPopupLevel);
}

} // namespace

bool App::appKey(const sf::Event::KeyPressed& key) {
	using Key = sf::Keyboard::Key;
	if ((key.control || key.system) && key.code == Key::Q) {
		quit();
		return true;
	}
	if (key.code == Key::F1) {
		openAbout_ = true;
		return true;
	}
	// Ctrl + / Ctrl - / Ctrl 0: larger, smaller, automatic interface size (like a web browser)
	if (key.control || key.system) {
		if (key.code == Key::Equal || key.code == Key::Add) {
			auto larger =
			    std::ranges::find_if(scale::CHOICES, [](float f) { return f > scale::factor() + 0.01f; });
			scaleSetting_ = larger != std::end(scale::CHOICES) ? *larger : scale::MAX;
			return true;
		}
		if (key.code == Key::Hyphen || key.code == Key::Subtract) {
			float smaller = scale::CHOICES[0];
			for (float f : scale::CHOICES) {
				if (f < scale::factor() - 0.01f) {
					smaller = f;
				}
			}
			scaleSetting_ = smaller;
			return true;
		}
		if (key.code == Key::Num0 || key.code == Key::Numpad0) {
			scaleSetting_ = 0.f;
			return true;
		}
	}
	// [ and ] (also with Ctrl, as in the tooltips): hide or show the left and right panel; in focus mode
	// they leave it with that panel open
	if (key.code == Key::LBracket) {
		panel_layout::panelKey(layout_, focus_, panel_layout::Side::Left);
		return true;
	}
	if (key.code == Key::RBracket) {
		panel_layout::panelKey(layout_, focus_, panel_layout::Side::Right);
		return true;
	}
	if (key.code == Key::Z && !key.control && !key.alt && !key.system) {
		setFocus(!focus_);
		return true;
	}
	if (key.code == Key::Escape &&
	    panel_layout::escapeLeaves(focus_, popupOpen(),
	                               mode().status().state == status_bar::State::Editing)) {
		setFocus(false);
		return true;
	}
	return false;
}

namespace {

// Keys that move or press ImGui's keyboard focus
bool navigationKey(sf::Keyboard::Key code) {
	using Key = sf::Keyboard::Key;
	return code == Key::Space || code == Key::Enter || code == Key::Up || code == Key::Down ||
	       code == Key::Left || code == Key::Right || code == Key::PageUp || code == Key::PageDown ||
	       code == Key::Home || code == Key::End;
}

// A red button that closes the window
bool exitButton(const char* label, float width) {
	return ui::button(label, ImVec2{width, 0.f}, ui::ButtonKind::Danger, "Close the program  (Ctrl+Q)");
}

// The tabs' names in the section settings (section.<tab>.<id>), in the order of modes_
constexpr const char* SECTION_TABS[] = {"sort", "grid", "graph", "structures"};

// Where the last item was drawn
tour::Rect itemRect() {
	const ImVec2 min = ImGui::GetItemRectMin();
	const ImVec2 size = ImGui::GetItemRectSize();
	return {min.x, min.y, size.x, size.y};
}

// How far a panel is open (0 at the strip, 1 at its open width), which turns its hide / show chevrons
float openProgress(const panel_layout::Tween& shown, float openWidth) {
	float range = openWidth - panel_layout::COLLAPSED;
	return range > 0.f ? std::clamp((shown.value() - panel_layout::COLLAPSED) / range, 0.f, 1.f) : 1.f;
}

// The hide / show button of a panel: two chevrons that point the way the panel will move
bool panelToggle(const char* id, float angle, bool open, bool left) {
	const char* tip = left ? (open ? "Hide the controls  (Ctrl+[)" : "Show the controls  (Ctrl+[)")
	                       : (open ? "Hide the explanation  (Ctrl+])" : "Show the explanation  (Ctrl+])");
	return ui::iconButton(id, ui::Icon::DoubleChevron, angle, tip);
}

} // namespace

void App::leftPanel(float height) {
	// While it opens or closes the panel keeps its open layout and slides: the part past the edge is
	// off the window, so nothing wraps anew on each frame
	if (leftShown_.value() <= 0.f) {
		return; // focus mode
	}
	bool open = layout_.leftOpen || leftShown_.value() > panel_layout::COLLAPSED;
	float strip = std::round(scale::px(panel_layout::COLLAPSED) * panelFit());
	float laidOut = open ? openWidth(panel_layout::Side::Left) : std::max(leftWidth(), strip);
	placeNextWindow(leftWidth() - laidOut, 0.f, laidOut, height);
	// The collapsed strip is narrow: less padding so the tab names fit
	ImGui::PushStyleVar(ImGuiStyleVar_WindowPadding,
	                    open ? ImGui::GetStyle().WindowPadding : ImVec2{scale::px(7.f), scale::px(14.f)});
	ImGui::Begin("Controls", nullptr, PANEL_FLAGS | ImGuiWindowFlags_NoScrollbar);
	ImGui::PopStyleVar();
	const ui::Fonts& fonts = ui::fonts();
	constexpr float PI = std::numbers::pi_v<float>;
	// The chevrons point left (hide) when open and right (show) when shut, turning as the panel moves
	float turn = PI * openProgress(leftShown_, layout_.leftWidth);
	if (!open) {
		// A narrow strip: open the panel, search, switch tabs, exit
		float width = ImGui::GetContentRegionAvail().x;
		ImGui::SetCursorPosX(ImGui::GetCursorPosX() +
		                     std::max(0.f, (width - std::round(scale::px(28.f))) / 2.f));
		if (panelToggle("##left_toggle", turn, layout_.leftOpen, true)) {
			togglePanel(panel_layout::Side::Left);
		}
		ImGui::SetCursorPosX(ImGui::GetCursorPosX() +
		                     std::max(0.f, (width - std::round(scale::px(28.f))) / 2.f));
		if (searchButton()) {
			openSearch("");
		}
		tourSearch_ = itemRect();
		ImGui::PushStyleVar(ImGuiStyleVar_FramePadding, ImVec2{scale::px(4.f), scale::px(8.f)});
		ImGui::Dummy(ImVec2{0.f, scale::px(10.f)});
		if (fonts.small) {
			ImGui::PushFont(fonts.small);
		}
		static constexpr const char* SHORT_NAMES[] = {"Sort", "Grid", "Graph", "Data"};
		for (int i = 0; i < static_cast<int>(modes_.size()); i++) {
			bool selected = i == active_;
			if (selected) {
				ImGui::PushStyleColor(ImGuiCol_Button, ImGui::GetStyle().Colors[ImGuiCol_TabSelected]);
			}
			if (ImGui::Button(SHORT_NAMES[static_cast<size_t>(i) % std::size(SHORT_NAMES)],
			                  ImVec2{width, 0.f})) {
				active_ = i;
				forcedTab_ = i;
			}
			if (selected) {
				ImGui::PopStyleColor();
			}
			ImGui::SetItemTooltip("%s", modes_[static_cast<size_t>(i)]->name());
		}
		if (fonts.small) {
			ImGui::PopFont();
		}
		ImGui::SetCursorPosY(height - 2.f * ImGui::GetFrameHeight() - ImGui::GetStyle().ItemSpacing.y -
		                     ImGui::GetStyle().WindowPadding.y);
		if (ImGui::Button("i", ImVec2{width, 0.f})) {
			openAbout_ = true;
		}
		ImGui::SetItemTooltip("About Algorithm Visualizer  (F1)");
		if (exitButton("\u00D7", width)) {
			quit();
		}
		ImGui::PopStyleVar();
		ImGui::End();
		return;
	}

	// Header: the name of the app, then Search, Collapse all and the button that hides the panel
	{
		float icon = std::round(scale::px(28.f));
		float gap = ImGui::GetStyle().ItemSpacing.x;
		ImVec2 row = ImGui::GetCursorScreenPos();
		float buttons = row.x + ImGui::GetContentRegionAvail().x - 3.f * icon - 2.f * gap;
		if (fonts.heading) {
			ImGui::PushFont(fonts.heading);
		}
		// A narrow panel cuts the name short rather than run under the buttons
		ImGui::PushClipRect(row, {buttons - gap, row.y + icon}, true);
		ImGui::SetCursorScreenPos({row.x, row.y + (icon - ImGui::GetTextLineHeight()) / 2.f});
		ImGui::TextColored(ui::ACCENT, "Algorithm Visualizer");
		ImGui::PopClipRect();
		if (fonts.heading) {
			ImGui::PopFont();
		}
		ImGui::SetCursorScreenPos({buttons, row.y});
		if (searchButton()) {
			openSearch("");
		}
		tourSearch_ = itemRect();
		ImGui::SameLine();
		ui::foldAllButton(panel_layout::Side::Left);
		ImGui::SameLine();
		if (panelToggle("##left_toggle", turn, layout_.leftOpen, true)) {
			togglePanel(panel_layout::Side::Left);
		}
	}
	ImGui::Dummy(ImVec2{0.f, scale::px(2.f)});
	// The tabs, drawn as the web app's header tabs
	std::vector<const char*> names;
	for (const auto& m : modes_) {
		names.push_back(m->name());
	}
	const ImVec2 tabs = ImGui::GetCursorScreenPos();
	tourTabs_ = {tabs.x, tabs.y, ImGui::GetContentRegionAvail().x, 0.f};
	if (int clicked = ui::tabs("modes", names, active_); clicked >= 0) {
		active_ = clicked;
	}
	tourTabs_.height = ImGui::GetCursorScreenPos().y - ImGui::GetStyle().ItemSpacing.y - tabs.y;
	forcedTab_ = -1;

	// The controls of the tab scroll, as cards (ui::beginSection); About and Exit stay at the bottom in a
	// footer: a rule across the panel, the two buttons as wide as each other, as much space above as below
	namespace tokens = theme::tokens;
	float footer = ImGui::GetFrameHeight() + scale::px(tokens::SPACE_2 + tokens::SPACE_3);
	ImGui::BeginChild("controls", ImVec2{0.f, -footer});
	tourScroll(panel_layout::Side::Left);
	ui::setSectionScope(SECTION_TABS[static_cast<size_t>(active_) % std::size(SECTION_TABS)],
	                    panel_layout::Side::Left);
	mode().controls();
	ImGui::Dummy(ImVec2{0.f, scale::px(tokens::SPACE_1)});
	ImGui::EndChild();
	tourControls_ = itemRect();
	float rule = ImGui::GetItemRectMax().y + scale::px(tokens::SPACE_2);
	ImVec2 panelPos = ImGui::GetWindowPos();
	ImGui::GetWindowDrawList()->AddLine({panelPos.x, rule}, {panelPos.x + ImGui::GetWindowWidth(), rule},
	                                    ImGui::GetColorU32(ImGuiCol_Border), scale::px(tokens::BORDER));
	ImGui::SetCursorScreenPos({ImGui::GetCursorScreenPos().x, rule + scale::px(tokens::SPACE_3)});
	float half = (ImGui::GetContentRegionAvail().x - ImGui::GetStyle().ItemSpacing.x) / 2.f;
	if (ui::button("About", ImVec2{half, 0.f}, ui::ButtonKind::Secondary,
	               "Version, links, view settings  (F1)")) {
		openAbout_ = true;
	}
	ImGui::SameLine();
	if (exitButton("\u00D7  Exit", -1.f)) {
		quit();
	}
	ImGui::End();
}

void App::rightPanel(float x, float height) {
	// As the left panel: the open layout slides while the panel opens or closes
	if (rightShown_.value() <= 0.f) {
		return; // focus mode
	}
	bool open = layout_.rightOpen || rightShown_.value() > panel_layout::COLLAPSED;
	float strip = std::round(scale::px(panel_layout::COLLAPSED) * panelFit());
	placeNextWindow(x, 0.f, open ? openWidth(panel_layout::Side::Right) : std::max(rightWidth(), strip),
	                height);
	ImGui::PushStyleVar(ImGuiStyleVar_WindowPadding,
	                    open ? ImGui::GetStyle().WindowPadding : ImVec2{scale::px(7.f), scale::px(14.f)});
	ImGui::Begin("Info", nullptr, PANEL_FLAGS | ImGuiWindowFlags_NoScrollbar);
	ImGui::PopStyleVar();
	// The chevrons point right (hide) when open and left (show) when shut, turning as the panel moves
	float turn = std::numbers::pi_v<float> * (1.f - openProgress(rightShown_, layout_.rightWidth));
	float icon = std::round(scale::px(28.f));
	if (!open) {
		float width = ImGui::GetContentRegionAvail().x;
		ImGui::SetCursorPosX(ImGui::GetCursorPosX() + std::max(0.f, (width - icon) / 2.f));
		if (panelToggle("##right_toggle", turn, layout_.rightOpen, false)) {
			togglePanel(panel_layout::Side::Right);
		}
		ImGui::End();
		return;
	}
	// The header (as the left panel's, mirrored): the hide button in the inner corner, the panel's name,
	// Collapse all at the outer end
	{
		ImVec2 row = ImGui::GetCursorScreenPos();
		float end = row.x + ImGui::GetContentRegionAvail().x;
		if (panelToggle("##right_toggle", turn, layout_.rightOpen, false)) {
			togglePanel(panel_layout::Side::Right);
		}
		ImGui::SameLine();
		ImGui::SetCursorScreenPos(
		    {ImGui::GetCursorScreenPos().x, row.y + (icon - ImGui::GetTextLineHeight()) / 2.f});
		ImGui::TextColored(ui::MUTED, "Explanation");
		ImGui::SetCursorScreenPos({end - icon, row.y});
		ui::foldAllButton(panel_layout::Side::Right);
	}
	ImGui::Dummy(ImVec2{0.f, scale::px(2.f)});
	ImGui::BeginChild("info", ImVec2{0.f, 0.f});
	tourScroll(panel_layout::Side::Right);
	ui::setSectionScope(SECTION_TABS[static_cast<size_t>(active_) % std::size(SECTION_TABS)],
	                    panel_layout::Side::Right);
	mode().info();
	exportSection();
	scenarioSection();
	ImGui::Dummy(ImVec2{0.f, scale::px(8.f)});
	ImGui::EndChild();
	ImGui::End();
}

void App::layoutPanels() {
	auto size = sf::Vector2f(window_.getSize());
	// Everything above the status bar
	float height = size.y - statusHeight();
	leftPanel(height);
	rightPanel(size.x - rightWidth(), height);
	float middleWidth = size.x - leftWidth() - rightWidth();
	float playbackHeight = scale::px(theme::PLAYBACK_HEIGHT);
	placeNextWindow(leftWidth(), height - playbackHeight, middleWidth, playbackHeight);
	ImGui::Begin("Playback", nullptr, PANEL_FLAGS);
	mode().playback();
	ImGui::End();
	toolBar();
	// The edges last, so they are in front of the panels
	if (!focus_) {
		panelEdge(panel_layout::Side::Left, height);
		panelEdge(panel_layout::Side::Right, height);
	}
	statusBar();
	aboutDialog();
	shortcutList();
	searchPalette();
	tourCard(); // over everything else
}

namespace {

// Where the mouse was for a mouse event (the current position for other events)
sf::Vector2i mousePixel(const sf::Event& event, const sf::Window& window) {
	if (const auto* moved = event.getIf<sf::Event::MouseMoved>()) {
		return moved->position;
	}
	if (const auto* pressed = event.getIf<sf::Event::MouseButtonPressed>()) {
		return pressed->position;
	}
	if (const auto* released = event.getIf<sf::Event::MouseButtonReleased>()) {
		return released->position;
	}
	return sf::Mouse::getPosition(window);
}

} // namespace

void App::applySettings(const Settings& settings) {
	scaleSetting_ = static_cast<float>(settings.getDouble("app.ui_scale", 0.0, 0.0, scale::MAX));
	if (scaleSetting_ > 0.f && scaleSetting_ < scale::MIN) {
		scaleSetting_ = 0.f; // automatic
	}
	theme::loadSettings(settings);
	applyScale(wantedScale());
	sf::Vector2u desktop = sf::VideoMode::getDesktopMode().size;
	sf::Vector2u size = window_.getSize();
	sf::Vector2u minimum = scaledSize(MINIMUM_SIZE, scale::factor());
	auto width = static_cast<unsigned>(
	    settings.getInt("app.width", size.x, minimum.x, std::max(minimum.x, desktop.x)));
	auto height = static_cast<unsigned>(
	    settings.getInt("app.height", size.y, minimum.y, std::max(minimum.y, desktop.y)));
	if (sf::Vector2u{width, height} != size) {
		window_.setSize({width, height});
		window_.setView(sf::View(sf::FloatRect({0.f, 0.f}, sf::Vector2f(sf::Vector2u{width, height}))));
	}
	layout_ = panel_layout::load(settings);
	ui::sectionStore().load(settings);
	recent_ = search::loadRecent(settings);
	statusBarOn_ = settings.getBool("app.status_bar", true);
	if (settings.get(tour::DONE_KEY)) {
		tourDone_ = settings.getBool(tour::DONE_KEY, true);
	}
	panelsSettled_ = false; // the first frame shows the saved widths without motion
	for (auto& m : modes_) {
		m->loadSettings(settings);
	}
	active_ =
	    static_cast<int>(settings.getInt("app.tab", active_, 0, static_cast<long long>(modes_.size()) - 1));
	forcedTab_ = active_;
}

void App::quit() {
	stopRecording();
	endTour(false); // the panels it opened are not the user's layout
	if (!settingsFile_.empty() && window_.isOpen()) {
		// Start from the file so keys of other versions survive
		Settings settings = Settings::load(settingsFile_);
		settings.setInt("app.width", window_.getSize().x);
		settings.setInt("app.height", window_.getSize().y);
		settings.setInt("app.tab", active_);
		panel_layout::save(layout_, settings);
		ui::sectionStore().save(settings);
		search::saveRecent(recent_, settings);
		settings.setBool("app.status_bar", statusBarOn_);
		if (tourDone_) {
			settings.setBool(tour::DONE_KEY, *tourDone_);
		}
		settings.setDouble("app.ui_scale", scaleSetting_);
		theme::saveSettings(settings);
		for (const auto& m : modes_) {
			m->saveSettings(settings);
		}
		(void)settings.save(settingsFile_); // not being able to save is no reason to stay open
	}
	window_.close();
}

void App::aboutDialog() {
	if (openAbout_) {
		ImGui::OpenPopup("About");
		openAbout_ = false;
	}
	namespace tokens = theme::tokens;
	ImGui::SetNextWindowPos(ImGui::GetMainViewport()->GetCenter(), ImGuiCond_Appearing, ImVec2{0.5f, 0.5f});
	ImGui::SetNextWindowSize(ImVec2{scale::px(560.f), 0.f});
	// A dialog: card corners and padding; it fades in when it opens
	bool open = ImGui::IsPopupOpen("About");
	ImGui::PushStyleVar(ImGuiStyleVar_Alpha, std::max(0.05f, ui::appear(ImGui::GetID("About"), open)));
	ImGui::PushStyleVar(ImGuiStyleVar_WindowRounding, scale::px(tokens::RADIUS_CARD));
	ImGui::PushStyleVar(ImGuiStyleVar_WindowPadding,
	                    ImVec2{scale::px(tokens::SPACE_5), scale::px(tokens::SPACE_4)});
	ImGui::PushStyleVar(ImGuiStyleVar_WindowBorderSize, scale::px(tokens::BORDER));
	bool shown =
	    ImGui::BeginPopupModal("About", nullptr, ImGuiWindowFlags_NoTitleBar | ImGuiWindowFlags_NoResize);
	ImGui::PopStyleVar(4);
	if (!shown) {
		return;
	}
	// Header: name, version, what it is
	const ui::Fonts& fonts = ui::fonts();
	if (fonts.heading) {
		ImGui::PushFont(fonts.heading);
	}
	ImGui::TextColored(ui::ACCENT, "Algorithm Visualizer");
	if (fonts.heading) {
		ImGui::PopFont();
	}
	ui::hint("Version %s", std::string(version::NUMBER).c_str());
	ui::paragraph(std::format("{}: play, pause, step forward and back through every step, with the "
	                          "pseudocode line and live counters.",
	                          version::DESCRIPTION));
	std::string homepage(version::HOMEPAGE);
	ImGui::TextLinkOpenURL(homepage.c_str());

	// The look of the app: theme, palette, text size, patterns, motion and the interface size
	ui::section("View");
	ui::viewSettings();
	ui::checkbox("Reduce motion (side panels open and close at once)", &layout_.reducedMotion);
	ImGui::SetItemTooltip("Also turns off the fades of buttons, tabs and dialogs");
	ui::checkbox("Status bar (state, step, speed, input and messages along the bottom)", &statusBarOn_);
	ImGui::AlignTextToFramePadding();
	ImGui::TextUnformatted("Interface size");
	ImGui::SameLine(scale::px(110.f));
	std::string automatic =
	    std::format("Automatic ({:.0f}%)", scale::detect(window_.getNativeHandle()) * 100.f);
	std::string preview = scaleSetting_ > 0.f ? std::format("{:.0f}%", scaleSetting_ * 100.f) : automatic;
	ImGui::SetNextItemWidth(scale::px(200.f));
	if (ImGui::BeginCombo("##scale", preview.c_str())) {
		if (ImGui::Selectable(automatic.c_str(), scaleSetting_ <= 0.f)) {
			scaleSetting_ = 0.f;
		}
		for (float choice : scale::CHOICES) {
			std::string label = std::format("{:.0f}%", choice * 100.f);
			if (ImGui::Selectable(label.c_str(), std::abs(scaleSetting_ - choice) < 0.01f)) {
				scaleSetting_ = choice; // applied before the next frame
			}
		}
		ImGui::EndCombo();
	}
	ImGui::SetItemTooltip("Larger, smaller, automatic: Ctrl+  Ctrl-  Ctrl+0");
	ImGui::SameLine();
	ui::hint("Ctrl+  Ctrl-  Ctrl+0");
	if (ui::button(std::string(tour::SHOW).c_str(), {0.f, 0.f}, ui::ButtonKind::Secondary,
	               "What is where, in five short steps")) {
		ImGui::CloseCurrentPopup();
		startTour(0);
	}

	ui::section("Built with");
	std::string sfml =
	    std::format("SFML {}.{}.{}", SFML_VERSION_MAJOR, SFML_VERSION_MINOR, SFML_VERSION_PATCH);
	std::string imgui = std::format("Dear ImGui {}", IMGUI_VERSION);
	struct Library {
		const char* name;
		const char* licence;
		const char* url;
	};
	const Library libraries[] = {
	    {sfml.c_str(), "zlib licence", "https://www.sfml-dev.org"},
	    {imgui.c_str(), "MIT licence", "https://github.com/ocornut/imgui"},
	    {"ImGui-SFML", "MIT licence", "https://github.com/SFML/imgui-sfml"},
	    {"FreeType (used by SFML)", "FreeType licence", "https://freetype.org"},
	    {"HarfBuzz (used by SFML)", "MIT licence", "https://harfbuzz.github.io"},
	    {"SheenBidi (used by SFML)", "Apache 2.0 licence", "https://github.com/Tehreer/SheenBidi"},
	};
	if (ImGui::BeginTable("libraries", 3, ImGuiTableFlags_SizingStretchProp)) {
		for (const Library& library : libraries) {
			ImGui::TableNextColumn();
			ImGui::TextUnformatted(library.name);
			ImGui::TableNextColumn();
			ImGui::TextColored(ui::MUTED, "%s", library.licence);
			ImGui::TableNextColumn();
			ImGui::PushID(library.url);
			ImGui::TextLinkOpenURL("website", library.url);
			ImGui::PopID();
		}
		ImGui::EndTable();
	}
	ui::hint("The full licence texts are in the licenses folder of the downloads.");
	if (!settingsFile_.empty()) {
		std::u8string path =
		    settingsFile_.u8string(); // string() may throw for characters outside the code page
		ui::hint("Settings are kept in %s", std::string(path.begin(), path.end()).c_str());
	}

	// Footer: Close on the right, as a dialog's
	ImGui::Dummy(ImVec2{0.f, scale::px(tokens::SPACE_2)});
	ImGui::Separator();
	ImGui::Dummy(ImVec2{0.f, scale::px(tokens::SPACE_1)});
	float closeWidth = scale::px(120.f);
	ImGui::SetCursorPosX(ImGui::GetCursorPosX() + ImGui::GetContentRegionAvail().x - closeWidth);
	if (ui::button("Close", ImVec2{closeWidth, 0.f}, ui::ButtonKind::Primary, "Close  (Esc)") ||
	    ImGui::IsKeyPressed(ImGuiKey_Escape)) {
		ImGui::CloseCurrentPopup();
	}
	ImGui::EndPopup();
}

int App::run(const std::optional<Screenshot>& screenshot, const std::filesystem::path& settingsFile,
             const std::string& scenario) {
	if (!imguiReady_) {
		return 1;
	}
	if (screenshot) {
		active_ = std::clamp(screenshot->mode, 0, static_cast<int>(modes_.size()) - 1);
		forcedTab_ = active_;
		layout_.leftOpen = !screenshot->hideLeft;
		layout_.rightOpen = !screenshot->hideRight;
		// The scenario first: its tab and step, then the other options change what they name
		if (!scenario.empty() && !openScenario(scenario, true, scenarioMessage_)) {
			return 2;
		}
		if (screenshot->preset >= 0 && !mode().selectPreset(screenshot->preset)) {
			return 2;
		}
		if (!screenshot->algorithm.empty() && !mode().selectAlgorithm(screenshot->algorithm)) {
			return 2;
		}
		if (!screenshot->view.empty() && !mode().selectView(screenshot->view)) {
			return 2;
		}
		std::optional<std::string> searchQuery;
		int tourStep = -1;
		auto setTour = [&](std::string_view value) {
			std::optional<int> step = tour::parseOption(value, static_cast<int>(tourSteps().size()));
			tourStep = step.value_or(-1);
			return step.has_value();
		};
		for (const auto& [name, value] : screenshot->options) {
			// The look (theme, palette, patterns, text size) and the panels (layout.*) are the app's;
			// other options the tab's
			bool set = theme::isOption(name)          ? theme::setOption(name, value)
			           : panel_layout::isOption(name) ? panel_layout::setOption(layout_, name, value)
			           : sections::isOption(name)     ? sections::setOption(ui::sectionStore(), name, value)
			           : name == "status_bar" || name == "app.status_bar"
			               ? (value == "on" || value == "off") && ((statusBarOn_ = value == "on"), true)
			           : name == "help"
			               ? (value == "on" || value == "off") && ((openShortcuts_ = value == "on"), true)
			           : name == "focus"
			               ? (value == "on" || value == "off") && ((focus_ = value == "on"), true)
			           : name == "tour"   ? setTour(value)
			           : name == "search" ? (searchQuery = value, true)
			                              : mode().setOption(name, value);
			if (!set) {
				return 2;
			}
		}
		if (searchQuery) {
			openSearch(*searchQuery);
		}
		if (tourStep >= 0) {
			startTour(tourStep);
		}
		if (scenario.empty() || screenshot->step > 0) {
			mode().seek(screenshot->step);
		}
		if (screenshot->output == Screenshot::Output::StepLog) {
			std::string log = mode().stepLog(STEP_LOG_LIMIT);
			if (log.empty()) {
				return 2;
			}
			std::ofstream out(screenshot->file, std::ios::binary);
			out << log;
			return out.good() ? 0 : 1;
		}
		if (screenshot->output == Screenshot::Output::Gif) {
			std::size_t first = scenario.empty() || screenshot->step > 0 ? screenshot->step : mode().step();
			std::size_t last = screenshot->lastStep;
			if (last == 0) {
				mode().seek(first + STEP_LOG_LIMIT); // the end of the run, or as far as that
				last = mode().step();
				mode().seek(first);
			}
			last = std::max(first, last);
			int frames = std::max(1, screenshot->frames);
			for (int i = 0; i < frames; i++) {
				recordSteps_.push_back(frames == 1 ? first
				                                   : first + (last - first) * static_cast<std::size_t>(i) /
				                                                 static_cast<std::size_t>(frames - 1));
			}
			if (screenshot->motion > 1) {
				(void)mode().setOption("progress", std::format("{}", 1.0 / screenshot->motion));
			}
		}
		// Nobody points at a screenshot; and a bare X server (Xvfb) may have no cursors to set
		ImGui::GetIO().ConfigFlags |= ImGuiConfigFlags_NoMouseCursorChange | ImGuiConfigFlags_NoMouse;
		scaleSetting_ = screenshot->scale; // reproducible pictures: 1 unless asked for
		applyScale(screenshot->scale);
		window_.setSize(scaledSize(DESIGN_SIZE, scale::factor()));
		window_.setView(sf::View(sf::FloatRect({0.f, 0.f}, sf::Vector2f(window_.getSize()))));
	} else if (!settingsFile.empty()) {
		settingsFile_ = settingsFile;
		std::error_code error;
		const bool saved = std::filesystem::exists(settingsFile_, error);
		applySettings(Settings::load(settingsFile_));
		// Only on the very first start: who has settings knows the app
		if (tour::starts({.saved = saved, .done = tourDone_, .content = !scenario.empty()})) {
			tourDone_ = false; // closed before its end, it is there again next time
			startTour(0);
		}
	}
	if (!screenshot && !scenario.empty()) {
		(void)openScenario(scenario, true, scenarioMessage_);
	}
	sf::Clock clock;
	int frames = 0;
	int fadeTab = active_; // the tab whose drawing fades in, and how far (1: fully shown)
	float tabFade = 1.f;
	auto press = [this](const sf::Event::KeyPressed& key) {
		const ImGuiIO& io = ImGui::GetIO();
		// Ctrl+K also while typing in a field; not over another dialog or menu
		if (key.code == sf::Keyboard::Key::K && (key.control || key.system) && !key.alt && !key.shift) {
			if (!popupOpen()) {
				openSearch("");
			}
			return;
		}
		if (!io.WantCaptureKeyboard && !appKey(key) && !io.NavVisible) {
			mode().keyPressed(key);
		}
	};
	while (window_.isOpen()) {
		// "?" is typed with Shift and another key, which differs per keyboard layout (on some the + key,
		// the shortcut for faster): a key pressed with Shift waits for the character it makes
		std::optional<sf::Event::KeyPressed> held;
		auto release = [&] {
			if (held) {
				press(*std::exchange(held, std::nullopt));
			}
		};
		while (const std::optional event = window_.pollEvent()) {
			const ImGuiIO& io = ImGui::GetIO();
			// Keyboard navigation of the panels starts with Tab. Until then (and after a mouse click hides
			// the focus frame again) the keys ImGui would navigate with stay the tab's shortcuts only.
			const auto* key = event->getIf<sf::Event::KeyPressed>();
			// The search palette takes every key while it is open.
			const bool typing = key || event->is<sf::Event::TextEntered>();
			const bool toTour = tour_ && typing;
			bool withheld =
			    key && !searchOpen_ && !io.NavVisible && !io.WantCaptureKeyboard && navigationKey(key->code);
			if (!withheld && !toTour) {
				ImGui::SFML::ProcessEvent(window_, *event);
			}
			if (event->is<sf::Event::Closed>()) {
				quit();
			} else if (const auto* resized = event->getIf<sf::Event::Resized>()) {
				window_.setView(sf::View(sf::FloatRect({0.f, 0.f}, sf::Vector2f(resized->size))));
			} else if (toTour) {
				// The tour takes every key: no shortcut fires behind it
				held.reset();
				if (key) {
					tourKey(*key);
				}
			} else if (searchOpen_ && typing) {
				held.reset();
			} else if (key) {
				release();
				if (key->shift && !key->control && !key->alt && !key->system) {
					held = *key;
				} else {
					press(*key);
				}
			} else if (const auto* typed = event->getIf<sf::Event::TextEntered>()) {
				if (typed->unicode == U'?' && !io.WantCaptureKeyboard) {
					held.reset();
					openShortcuts_ = true;
				}
			} else if ((!io.WantCaptureMouse && !tour_) || event->is<sf::Event::MouseButtonReleased>() ||
			           event->is<sf::Event::FocusLost>()) {
				// Releases always reach the mode, also over a panel, so a drag cannot get stuck
				sf::Vector2f mouse = window_.mapPixelToCoords(mousePixel(*event, window_));
				mode().mouseEvent(*event, mouse, canvasArea());
			}
		}
		release();
		if (!window_.isOpen()) {
			break;
		}

		// A new interface size (setting, Ctrl+/-, or the window moved to a screen with another DPI):
		// fonts and styles are rebuilt between frames
		if (float wanted = wantedScale(); std::abs(wanted - scale::factor()) > 0.01f || theme::takeChange()) {
			applyScale(wanted);
		}

		sf::Time elapsed = clock.restart();
		ImGui::SFML::Update(window_, elapsed);
		// Pictures and recordings show the panels at rest
		animatePanels(elapsed.asSeconds(), screenshot.has_value());
		ui::setReducedMotion(layout_.reducedMotion || screenshot.has_value());
		int before = active_;
		layoutPanels();
		if (active_ != before) {
			// The tab was switched: whatever the old tab was dragging ends
			modes_[static_cast<size_t>(before)]->mouseEvent(sf::Event::FocusLost{}, {}, canvasArea());
		}
		if (active_ != fadeTab) {
			// A new tab's drawing fades in (as the web app's page)
			fadeTab = active_;
			tabFade = ui::reducedMotion() ? 1.f : 0.f;
		}
		mode().update(elapsed.asSeconds());

		window_.clear(theme::BACKGROUND);
		sf::FloatRect area = canvasArea();
		float border = scale::px(8.f);
		sf::RectangleShape canvas(area.size + sf::Vector2f{2 * border, 2 * border});
		canvas.setPosition(area.position - sf::Vector2f{border, border});
		canvas.setFillColor(theme::CANVAS);
		window_.draw(canvas);
		drawVignette(window_, canvas.getGlobalBounds(), scale::px(VIGNETTE));
		mode().draw(window_, area);
		if (tabFade < 1.f) {
			sf::Color veil = theme::CANVAS;
			veil.a = static_cast<std::uint8_t>(255.f * (1.f - theme::tokens::easeOut(tabFade)));
			canvas.setFillColor(veil);
			window_.draw(canvas);
			tabFade += elapsed.asSeconds() * 1000.f / theme::tokens::MOTION_FAST;
		}
		ImGui::SFML::Render(window_);
		if (screenshot) {
			if (int code = headlessFrame(*screenshot, ++frames); code >= 0) {
				return code;
			}
		} else {
			recordFrame();
		}
		window_.display();
	}
	return 0;
}

int App::headlessFrame(const Screenshot& screenshot, int frame) {
	// A few frames first: ImGui lays out windows and tabs on the frames after they appear
	constexpr int SETTLE = 4;
	if (frame < SETTLE) {
		return -1;
	}
	sf::Vector2u size = window_.getSize();
	if (screenshot.output == Screenshot::Output::Picture) {
		sf::Texture picture(size);
		picture.update(window_);
		return picture.copyToImage().saveToFile(screenshot.file) ? 0 : 1;
	}
	// A GIF: one picture every other frame (the drawing settles on the frame after a change). With
	// --motion K each step is K pictures, its animation held at 1/K, 2/K, ... 1.
	if ((frame - SETTLE) % 2 != 0) {
		return -1;
	}
	auto picture = static_cast<std::size_t>((frame - SETTLE) / 2);
	auto motion = static_cast<std::size_t>(std::max(1, screenshot.motion));
	std::size_t total = recordSteps_.size() * motion;
	if (!headlessGif_) {
		headlessGif_ =
		    std::make_unique<GifWriter>(screenshot.file, static_cast<int>(size.x), static_cast<int>(size.y));
	}
	bool last = picture + 1 >= total;
	int delay = std::max(2, screenshot.delay / static_cast<int>(motion));
	headlessGif_->addFrame(capture({{0, 0}, sf::Vector2i(size)}), last ? LAST_FRAME_DELAY : delay);
	if (last) {
		return headlessGif_->finish() ? 0 : 1;
	}
	std::size_t next = picture + 1;
	if (next % motion == 0) {
		mode().seek(recordSteps_[next / motion]);
	}
	if (motion > 1) {
		// Views without step animations (race, benchmark) refuse the option: they show the step at rest
		(void)mode().setOption("progress", std::format("{}", static_cast<double>(next % motion + 1) /
		                                                         static_cast<double>(motion)));
	}
	return -1;
}

std::vector<std::uint8_t> App::capture(sf::IntRect rect) {
	if (captureTexture_.getSize() != window_.getSize() && !captureTexture_.resize(window_.getSize())) {
		return {};
	}
	captureTexture_.update(window_);
	sf::Image image = captureTexture_.copyToImage();
	const std::uint8_t* pixels = image.getPixelsPtr();
	auto width = static_cast<std::size_t>(image.getSize().x);
	auto rowBytes = static_cast<std::size_t>(rect.size.x) * 4;
	std::vector<std::uint8_t> rgba(rowBytes * static_cast<std::size_t>(rect.size.y));
	for (int y = 0; y < rect.size.y; y++) {
		const std::uint8_t* row = pixels + (static_cast<std::size_t>(rect.position.y + y) * width +
		                                    static_cast<std::size_t>(rect.position.x)) *
		                                       4;
		std::copy_n(row, rowBytes,
		            rgba.begin() + static_cast<std::ptrdiff_t>(static_cast<std::size_t>(y) * rowBytes));
	}
	return rgba;
}

std::filesystem::path App::exportFile(std::string_view extension, std::string_view what) {
	auto now = std::chrono::floor<std::chrono::seconds>(std::chrono::system_clock::now());
	std::string name =
	    std::format("algoviz-{}-{:%Y%m%d-%H%M%S}", what.empty() ? mode().exportName() : what, now);
	std::filesystem::path folder = defaultExportFolder();
	std::error_code error;
	std::filesystem::create_directories(folder, error);
	std::filesystem::path file = folder / std::format("{}.{}", name, extension);
	for (int i = 2; std::filesystem::exists(file, error); i++) {
		file = folder / std::format("{}-{}.{}", name, i, extension);
	}
	return file;
}

void App::saveStepLog() {
	std::string log = mode().stepLog(STEP_LOG_LIMIT);
	if (log.empty()) {
		exportMessage_ = "This tab has no steps to save.";
		return;
	}
	std::filesystem::path file = exportFile("txt");
	std::ofstream out(file, std::ios::binary);
	out << log;
	exportMessage_ = out.good() ? std::format("Saved the step log to {}", displayPath(file))
	                            : std::format("Could not write {}", displayPath(file));
}

void App::startRecording() {
	sf::IntRect area = pixelArea(canvasArea(), scale::px(8.f), window_.getSize());
	std::filesystem::path file = exportFile("gif");
	auto gif = std::make_unique<GifWriter>(file, area.size.x, area.size.y);
	if (!gif->ok()) {
		exportMessage_ = std::format("Could not write {}", displayPath(file));
		return;
	}
	Recording& recording = recording_.emplace();
	recording.gif = std::move(gif);
	recording.file = file;
	recording.area = area;
	exportMessage_.clear();
}

void App::stopRecording() {
	if (!recording_) {
		return;
	}
	Recording& recording = *recording_;
	if (!recording.pending.empty()) {
		recording.gif->addFrame(recording.pending, LAST_FRAME_DELAY);
	}
	int frames = recording.gif->frames();
	bool written = recording.gif->finish();
	std::error_code error;
	auto bytes = std::filesystem::file_size(recording.file, error);
	exportMessage_ = written ? std::format("Saved {} frames ({} KB) to {}", frames, bytes / 1024,
	                                       displayPath(recording.file))
	                         : std::format("Could not write {}", displayPath(recording.file));
	recording_.reset();
}

void App::recordFrame() {
	if (!recording_) {
		return;
	}
	Recording& recording = *recording_;
	float now = recording.clock.getElapsedTime().asSeconds();
	if (recording.lastCapture >= 0.f && now - recording.lastCapture < RECORD_INTERVAL) {
		return;
	}
	if (pixelArea(canvasArea(), scale::px(8.f), window_.getSize()) != recording.area) {
		stopRecording();
		exportMessage_ += " (the drawing area changed size, so the recording stopped)";
		return;
	}
	recording.lastCapture = now;
	std::vector<std::uint8_t> pixels = capture(recording.area);
	if (pixels == recording.pending) {
		return; // nothing moved: the pending frame shows longer
	}
	if (!recording.pending.empty()) {
		int delay = static_cast<int>(std::lround((now - recording.pendingSince) * 100.f));
		recording.gif->addFrame(recording.pending, std::max(2, delay));
	}
	recording.pending = std::move(pixels);
	recording.pendingSince = now;
	if (recording.gif->frames() + 1 >= MAX_RECORDED_FRAMES) {
		stopRecording();
	}
}

void App::exportSection() {
	if (!ui::beginSection("Export")) {
		return;
	}
	float half = (ImGui::GetContentRegionAvail().x - ImGui::GetStyle().ItemSpacing.x) / 2.f;
	if (ui::button("Save step log", {half, 0.f}, ui::ButtonKind::Secondary,
	               "Every step of the run in words, as a text file")) {
		saveStepLog();
	}
	ImGui::SameLine();
	if (recording_) {
		std::string label = std::format("Stop: {} frames###record", recording_->gif->frames());
		if (ui::button(label.c_str(), {half, 0.f}, ui::ButtonKind::Danger, "Saves the GIF")) {
			stopRecording();
		}
	} else if (ui::button("Record GIF###record", {half, 0.f}, ui::ButtonKind::Secondary,
	                      "Records the drawing area while you play, step or edit; click again to save")) {
		startRecording();
	}
	if (!exportMessage_.empty()) {
		ui::hint("%s", exportMessage_.c_str());
	} else {
		ui::hint("Saved in %s", displayPath(defaultExportFolder()).c_str());
	}
	ui::endSection();
}

namespace {

// A text field that edits a std::string (multi-line when size is given)
bool stringField(const char* label, const char* hint, std::string& text, std::optional<ImVec2> size = {}) {
	auto resize = [](ImGuiInputTextCallbackData* data) {
		if (data->EventFlag == ImGuiInputTextFlags_CallbackResize) {
			auto* string = static_cast<std::string*>(data->UserData);
			string->resize(static_cast<std::size_t>(data->BufTextLen));
			data->Buf = string->data();
		}
		return 0;
	};
	if (size) {
		return ImGui::InputTextMultiline(label, text.data(), text.capacity() + 1, *size,
		                                 ImGuiInputTextFlags_CallbackResize, resize, &text);
	}
	return ImGui::InputTextWithHint(label, hint, text.data(), text.capacity() + 1,
	                                ImGuiInputTextFlags_CallbackResize | ImGuiInputTextFlags_EnterReturnsTrue,
	                                resize, &text);
}

} // namespace

void App::saveScenario() {
	std::optional<Scenario> scenario = mode().scenario();
	if (!scenario) {
		scenarioMessage_ = "This tab has no scenario to save.";
		return;
	}
	std::filesystem::path file = exportFile("json", scenarioTabId(scenario->tab()));
	std::ofstream out(file, std::ios::binary);
	out << scenarioJson(*scenario);
	scenarioMessage_ = out.good() ? std::format("Saved the scenario to {}", displayPath(file))
	                              : std::format("Could not write {}", displayPath(file));
}

void App::copyScenarioCode() {
	std::optional<Scenario> scenario = mode().scenario();
	if (!scenario) {
		scenarioMessage_ = "This tab has no scenario to copy.";
		return;
	}
	std::string code = scenarioCode(*scenario);
	ImGui::SetClipboardText(code.c_str());
	scenarioMessage_ = std::format("Copied the code ({} characters): paste it in Load here or in the web "
	                               "app's link (?scenario=...)",
	                               code.size());
}

bool App::openScenario(std::string_view source, bool switchTab, std::string& message) {
	ScenarioRead read = loadScenario(source);
	if (!read.scenario) {
		message = read.error;
		return false;
	}
	const Scenario& scenario = *read.scenario;
	auto tab = static_cast<int>(scenario.tab()); // the tabs are in the order of ScenarioTab
	if (tab != active_) {
		if (!switchTab) {
			message = std::format("This is a {0} scenario: open the {0} tab to load it.",
			                      scenarioTabName(scenario.tab()));
			return false;
		}
		active_ = tab;
		forcedTab_ = tab;
	}
	if (std::string error = mode().loadScenario(scenario, read.notes); !error.empty()) {
		message = error;
		return false;
	}
	message = std::format("Loaded the {} scenario.", scenarioTabName(scenario.tab()));
	for (const std::string& note : read.notes) {
		message += " " + note;
	}
	return true;
}

void App::scenarioSection() {
	if (!ui::beginSection("Scenario")) {
		return;
	}
	float half = (ImGui::GetContentRegionAvail().x - ImGui::GetStyle().ItemSpacing.x) / 2.f;
	if (ui::button("Save scenario", {half, 0.f}, ui::ButtonKind::Secondary,
	               "The tab's input, algorithm and step as a JSON file in the export folder")) {
		saveScenario();
	}
	ImGui::SameLine();
	if (ui::button("Copy code", {half, 0.f}, ui::ButtonKind::Secondary,
	               "The same as a short code (the web app opens it in a link)")) {
		copyScenarioCode();
	}
	if (auto file = scenarioDialog_.take()) {
		scenarioSource_ = displayPath(*file);
		(void)openScenario(scenarioSource_, false, scenarioMessage_);
	}
	bool browse = file_dialog::available();
	auto wide = [](const char* label) {
		return ImGui::CalcTextSize(label).x + ImGui::GetStyle().FramePadding.x * 2.f +
		       ImGui::GetStyle().ItemSpacing.x;
	};
	ImGui::SetNextItemWidth(ImGui::GetContentRegionAvail().x - wide("Load") -
	                        (browse ? wide("Browse…") : 0.f));
	bool entered = stringField("##scenario", "file, code or link", scenarioSource_);
	ImGui::SameLine();
	if (browse) {
		ImGui::BeginDisabled(file_dialog::busy());
		if (ui::button("Browse…", {0.f, 0.f}, ui::ButtonKind::Secondary,
		               "Chooses a scenario file and loads it into this tab")) {
			scenarioDialog_.open({.title = "Open a scenario", .kind = "Scenarios", .extensions = {"json"}});
		}
		ImGui::EndDisabled();
		ImGui::SameLine();
	}
	if ((ui::button("Load", {0.f, 0.f}, ui::ButtonKind::Secondary,
	                "Loads a scenario file (its path), a code or a web app link into this tab") ||
	     entered) &&
	    !scenarioSource_.empty()) {
		(void)openScenario(scenarioSource_, false, scenarioMessage_);
	}
	bool pasteOpen = ImGui::TreeNode("Paste JSON");
	// The opened part fades in (the web app's <details> open with a height and opacity fade)
	float shown = ui::appear(ImGui::GetID("paste-json"), pasteOpen);
	if (pasteOpen) {
		ImGui::PushStyleVar(ImGuiStyleVar_Alpha, std::max(0.05f, shown));
		stringField("##scenario_json", "", scenarioJson_, ImVec2{-1.f, scale::px(110.f)});
		if (ui::button("Load JSON") && !scenarioJson_.empty()) {
			(void)openScenario(scenarioJson_, false, scenarioMessage_);
		}
		ImGui::PopStyleVar();
		ImGui::TreePop();
	}
	if (!scenarioMessage_.empty()) {
		ui::hint("%s", scenarioMessage_.c_str());
	}
	ui::endSection();
}
