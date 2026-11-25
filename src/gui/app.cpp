#include "gui/app.hpp"

#include "gui/caption.hpp"
#include "gui/graph_mode.hpp"
#include "gui/grid_mode.hpp"
#include "gui/sort_mode.hpp"
#include "gui/theme.hpp"
#include "gui/ui.hpp"

#include <SFML/Graphics/Image.hpp>
#include <SFML/Graphics/RectangleShape.hpp>
#include <SFML/Graphics/Texture.hpp>
#include <SFML/Graphics/View.hpp>
#include <SFML/System/Clock.hpp>
#include <imgui-SFML.h>
#include <imgui.h>

#include <algorithm>
#include <filesystem>
#include <initializer_list>

namespace {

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

} // namespace

App::App() : window_(sf::VideoMode({1500u, 900u}), "Algorithm Visualizer") {
	window_.setVerticalSyncEnabled(true);
	window_.setMinimumSize(sf::Vector2u{1000u, 650u});
	imguiReady_ = ImGui::SFML::Init(window_, false);
	ImGui::GetIO().IniFilename = nullptr; // the layout is fixed, nothing to save
	ui::applyTheme();
	loadFonts();

	modes_.push_back(std::make_unique<SortMode>());
	modes_.push_back(std::make_unique<GridMode>());
	modes_.push_back(std::make_unique<GraphMode>());
}

App::~App() {
	if (imguiReady_) {
		ImGui::SFML::Shutdown();
	}
}

// System fonts when installed (sharper than the small built-in bitmap font of ImGui): a UI font in
// three sizes, a semibold one for headings and a monospace one for pseudocode
void App::loadFonts() {
	ImGuiIO& io = ImGui::GetIO();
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
	auto load = [&](const char* path, float size) -> ImFont* {
		return path ? io.Fonts->AddFontFromFileTTF(path, size, nullptr, ranges.Data) : nullptr;
	};
	ui::Fonts fonts;
	ImFont* captionFont = nullptr;
	fonts.body = load(regular, 17.f); // the first font loaded is the default
	if (fonts.body) {
		fonts.small = load(regular, 15.f);
		fonts.heading = load(semibold, 22.f);
		fonts.mono = load(mono, 16.f);
		captionFont = load(regular, 25.f);
	} else {
		ImFontConfig config;
		config.SizePixels = 15.f;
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
	return leftOpen_ ? theme::LEFT_PANEL_WIDTH : theme::COLLAPSED_WIDTH;
}

float App::rightWidth() const {
	return rightOpen_ ? theme::RIGHT_PANEL_WIDTH : theme::COLLAPSED_WIDTH;
}

sf::FloatRect App::canvasArea() const {
	auto size = sf::Vector2f(window_.getSize());
	float m = theme::CANVAS_MARGIN;
	return {{leftWidth() + m, m},
	        {size.x - leftWidth() - rightWidth() - 2 * m, size.y - theme::PLAYBACK_HEIGHT - 2 * m}};
}

bool App::appKey(const sf::Event::KeyPressed& key) {
	using Key = sf::Keyboard::Key;
	if (key.control && key.code == Key::Q) {
		window_.close();
		return true;
	}
	if (key.code == Key::LBracket) {
		leftOpen_ = !leftOpen_;
		return true;
	}
	if (key.code == Key::RBracket) {
		rightOpen_ = !rightOpen_;
		return true;
	}
	return false;
}

namespace {

// A red button that closes the window
bool exitButton(const char* label, float width) {
	ImGui::PushStyleColor(ImGuiCol_Button, ImVec4{0.38f, 0.18f, 0.20f, 1.f});
	ImGui::PushStyleColor(ImGuiCol_ButtonHovered, ImVec4{0.62f, 0.24f, 0.27f, 1.f});
	ImGui::PushStyleColor(ImGuiCol_ButtonActive, ImVec4{0.75f, 0.28f, 0.30f, 1.f});
	bool clicked = ImGui::Button(label, ImVec2{width, 0.f});
	ImGui::PopStyleColor(3);
	ImGui::SetItemTooltip("Close the program  (Ctrl+Q)");
	return clicked;
}

} // namespace

void App::leftPanel(float height) {
	placeNextWindow(0.f, 0.f, leftWidth(), height);
	// The collapsed strip is narrow: less padding so the tab names fit
	ImGui::PushStyleVar(ImGuiStyleVar_WindowPadding,
	                    leftOpen_ ? ImGui::GetStyle().WindowPadding : ImVec2{7.f, 14.f});
	ImGui::Begin("Controls", nullptr, PANEL_FLAGS | ImGuiWindowFlags_NoScrollbar);
	ImGui::PopStyleVar();
	const ui::Fonts& fonts = ui::fonts();
	if (!leftOpen_) {
		// A narrow strip: open the panel, switch tabs, exit
		ImGui::PushStyleVar(ImGuiStyleVar_FramePadding, ImVec2{4.f, 8.f});
		float width = ImGui::GetContentRegionAvail().x;
		if (ImGui::Button("\u00BB", ImVec2{width, 0.f})) {
			leftOpen_ = true;
		}
		ImGui::SetItemTooltip("Show the controls  [");
		ImGui::Dummy(ImVec2{0.f, 10.f});
		if (fonts.small) {
			ImGui::PushFont(fonts.small);
		}
		static constexpr const char* SHORT_NAMES[] = {"Sort", "Grid", "Graph"};
		for (int i = 0; i < static_cast<int>(modes_.size()); i++) {
			bool selected = i == active_;
			if (selected) {
				ImGui::PushStyleColor(ImGuiCol_Button, ImGui::GetStyle().Colors[ImGuiCol_TabSelected]);
			}
			if (ImGui::Button(SHORT_NAMES[i % 3], ImVec2{width, 0.f})) {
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
		ImGui::SetCursorPosY(height - ImGui::GetFrameHeight() - ImGui::GetStyle().WindowPadding.y);
		if (exitButton("\u00D7", width)) {
			window_.close();
		}
		ImGui::PopStyleVar();
		ImGui::End();
		return;
	}

	// Header: the name of the app and the button that hides the panel
	if (fonts.heading) {
		ImGui::PushFont(fonts.heading);
	}
	ImGui::TextColored(ui::ACCENT, "Algorithm Visualizer");
	if (fonts.heading) {
		ImGui::PopFont();
	}
	ImGui::SameLine(ImGui::GetContentRegionMax().x - 26.f);
	if (ImGui::SmallButton("\u00AB")) {
		leftOpen_ = false;
	}
	ImGui::SetItemTooltip("Hide the controls  [");
	ImGui::Dummy(ImVec2{0.f, 2.f});
	if (ImGui::BeginTabBar("modes", ImGuiTabBarFlags_FittingPolicyResizeDown)) {
		for (int i = 0; i < static_cast<int>(modes_.size()); i++) {
			ImGuiTabItemFlags flags = i == forcedTab_ ? ImGuiTabItemFlags_SetSelected : 0;
			if (ImGui::BeginTabItem(modes_[static_cast<size_t>(i)]->name(), nullptr, flags)) {
				active_ = i;
				ImGui::EndTabItem();
			}
		}
		ImGui::EndTabBar();
		forcedTab_ = -1;
	}

	// The controls of the tab scroll; the Exit button stays at the bottom
	float footer = ImGui::GetFrameHeightWithSpacing() + 10.f;
	ImGui::BeginChild("controls", ImVec2{0.f, -footer});
	mode().controls();
	ImGui::Dummy(ImVec2{0.f, 8.f});
	ImGui::EndChild();
	ImGui::Separator();
	if (exitButton("\u00D7  Exit", -1.f)) {
		window_.close();
	}
	ImGui::End();
}

void App::rightPanel(float x, float height) {
	placeNextWindow(x, 0.f, rightWidth(), height);
	ImGui::PushStyleVar(ImGuiStyleVar_WindowPadding,
	                    rightOpen_ ? ImGui::GetStyle().WindowPadding : ImVec2{7.f, 14.f});
	ImGui::Begin("Info", nullptr, PANEL_FLAGS | ImGuiWindowFlags_NoScrollbar);
	ImGui::PopStyleVar();
	if (!rightOpen_) {
		ImGui::PushStyleVar(ImGuiStyleVar_FramePadding, ImVec2{4.f, 8.f});
		if (ImGui::Button("\u00AB", ImVec2{-1.f, 0.f})) {
			rightOpen_ = true;
		}
		ImGui::SetItemTooltip("Show the explanation  ]");
		ImGui::PopStyleVar();
		ImGui::End();
		return;
	}
	// The hide button floats in the top right corner, over the scrolling content
	ImVec2 corner = ImGui::GetCursorPos();
	ImGui::BeginChild("info", ImVec2{0.f, 0.f});
	mode().info();
	ImGui::Dummy(ImVec2{0.f, 8.f});
	ImGui::EndChild();
	ImGui::SetCursorPos({ImGui::GetContentRegionMax().x - 22.f, corner.y});
	if (ImGui::SmallButton("\u00BB")) {
		rightOpen_ = false;
	}
	ImGui::SetItemTooltip("Hide the explanation  ]");
	ImGui::End();
}

void App::layoutPanels() {
	auto size = sf::Vector2f(window_.getSize());
	leftPanel(size.y);
	rightPanel(size.x - rightWidth(), size.y);
	float middleWidth = size.x - leftWidth() - rightWidth();
	placeNextWindow(leftWidth(), size.y - theme::PLAYBACK_HEIGHT, middleWidth, theme::PLAYBACK_HEIGHT);
	ImGui::Begin("Playback", nullptr, PANEL_FLAGS);
	mode().playback();
	ImGui::End();
}

int App::run(const std::optional<Screenshot>& screenshot) {
	if (!imguiReady_) {
		return 1;
	}
	if (screenshot) {
		active_ = std::clamp(screenshot->mode, 0, static_cast<int>(modes_.size()) - 1);
		forcedTab_ = active_;
		leftOpen_ = !screenshot->hideLeft;
		rightOpen_ = !screenshot->hideRight;
		if (screenshot->preset >= 0 && !mode().selectPreset(screenshot->preset)) {
			return 2;
		}
		if (!screenshot->algorithm.empty() && !mode().selectAlgorithm(screenshot->algorithm)) {
			return 2;
		}
		mode().seek(screenshot->step);
	}
	sf::Clock clock;
	int frames = 0;
	while (window_.isOpen()) {
		while (const std::optional event = window_.pollEvent()) {
			ImGui::SFML::ProcessEvent(window_, *event);
			const ImGuiIO& io = ImGui::GetIO();
			if (event->is<sf::Event::Closed>()) {
				window_.close();
			} else if (const auto* resized = event->getIf<sf::Event::Resized>()) {
				window_.setView(sf::View(sf::FloatRect({0.f, 0.f}, sf::Vector2f(resized->size))));
			} else if (const auto* key = event->getIf<sf::Event::KeyPressed>()) {
				if (!io.WantCaptureKeyboard && !appKey(*key)) {
					mode().keyPressed(*key);
				}
			} else if (!io.WantCaptureMouse) {
				sf::Vector2f mouse = window_.mapPixelToCoords(sf::Mouse::getPosition(window_));
				mode().mouseEvent(*event, mouse, canvasArea());
			}
		}

		sf::Time elapsed = clock.restart();
		ImGui::SFML::Update(window_, elapsed);
		layoutPanels();
		mode().update(elapsed.asSeconds());

		window_.clear(theme::BACKGROUND);
		sf::FloatRect area = canvasArea();
		sf::RectangleShape canvas(area.size + sf::Vector2f{16.f, 16.f});
		canvas.setPosition(area.position - sf::Vector2f{8.f, 8.f});
		canvas.setFillColor(theme::CANVAS);
		window_.draw(canvas);
		mode().draw(window_, area);
		ImGui::SFML::Render(window_);
		// A few frames first: ImGui lays out windows and tabs on the frames after they appear
		if (screenshot && ++frames == 4) {
			sf::Texture capture(window_.getSize());
			capture.update(window_);
			return capture.copyToImage().saveToFile(screenshot->file) ? 0 : 1;
		}
		window_.display();
	}
	return 0;
}
