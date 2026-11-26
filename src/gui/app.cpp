#include "gui/app.hpp"

#include "core/version.hpp"
#include "gui/caption.hpp"
#include "gui/graph_mode.hpp"
#include "gui/grid_mode.hpp"
#include "gui/sort_mode.hpp"
#include "gui/theme.hpp"
#include "gui/ui.hpp"

#include <SFML/Config.hpp>
#include <SFML/Graphics/Image.hpp>
#include <SFML/Graphics/RectangleShape.hpp>
#include <SFML/Graphics/Texture.hpp>
#include <SFML/Graphics/View.hpp>
#include <SFML/System/Clock.hpp>
#include <SFML/Window/VideoMode.hpp>
#include <imgui-SFML.h>
#include <imgui.h>

#include <algorithm>
#include <filesystem>
#include <format>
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

// 1500 x 900, or smaller on a small screen (but not below the minimum size)
sf::VideoMode initialMode() {
	sf::Vector2u desktop = sf::VideoMode::getDesktopMode().size;
	return sf::VideoMode(
	    {std::clamp(desktop.x * 9 / 10, 1000u, 1500u), std::clamp(desktop.y * 85 / 100, 650u, 900u)});
}

} // namespace

App::App() : window_(initialMode(), "Algorithm Visualizer") {
	window_.setVerticalSyncEnabled(true);
	window_.setMinimumSize(sf::Vector2u{1000u, 650u});
	imguiReady_ = ImGui::SFML::Init(window_, false);
	ImGui::GetIO().IniFilename = nullptr; // the layout is fixed; App keeps its own settings file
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
	if ((key.control || key.system) && key.code == Key::Q) {
		quit();
		return true;
	}
	if (key.code == Key::F1) {
		openAbout_ = true;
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
		ImGui::SetCursorPosY(height - 2.f * ImGui::GetFrameHeight() - ImGui::GetStyle().ItemSpacing.y -
		                     ImGui::GetStyle().WindowPadding.y);
		if (ImGui::Button("?", ImVec2{width, 0.f})) {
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
	float half = (ImGui::GetContentRegionAvail().x - ImGui::GetStyle().ItemSpacing.x) / 2.f;
	if (ImGui::Button("About", ImVec2{half, 0.f})) {
		openAbout_ = true;
	}
	ImGui::SetItemTooltip("Version, links and licences  (F1)");
	ImGui::SameLine();
	if (exitButton("\u00D7  Exit", -1.f)) {
		quit();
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
	aboutDialog();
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
	sf::Vector2u desktop = sf::VideoMode::getDesktopMode().size;
	sf::Vector2u size = window_.getSize();
	auto width =
	    static_cast<unsigned>(settings.getInt("app.width", size.x, 1000, std::max(1000u, desktop.x)));
	auto height =
	    static_cast<unsigned>(settings.getInt("app.height", size.y, 650, std::max(650u, desktop.y)));
	if (sf::Vector2u{width, height} != size) {
		window_.setSize({width, height});
		window_.setView(sf::View(sf::FloatRect({0.f, 0.f}, sf::Vector2f(sf::Vector2u{width, height}))));
	}
	leftOpen_ = settings.getBool("app.left_panel", leftOpen_);
	rightOpen_ = settings.getBool("app.right_panel", rightOpen_);
	for (auto& m : modes_) {
		m->loadSettings(settings);
	}
	active_ =
	    static_cast<int>(settings.getInt("app.tab", active_, 0, static_cast<long long>(modes_.size()) - 1));
	forcedTab_ = active_;
}

void App::quit() {
	if (!settingsFile_.empty() && window_.isOpen()) {
		// Start from the file so keys of other versions survive
		Settings settings = Settings::load(settingsFile_);
		settings.setInt("app.width", window_.getSize().x);
		settings.setInt("app.height", window_.getSize().y);
		settings.setInt("app.tab", active_);
		settings.setBool("app.left_panel", leftOpen_);
		settings.setBool("app.right_panel", rightOpen_);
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
	ImGui::SetNextWindowPos(ImGui::GetMainViewport()->GetCenter(), ImGuiCond_Appearing, ImVec2{0.5f, 0.5f});
	ImGui::SetNextWindowSize(ImVec2{560.f, 0.f});
	if (!ImGui::BeginPopupModal("About", nullptr, ImGuiWindowFlags_NoTitleBar | ImGuiWindowFlags_NoResize)) {
		return;
	}
	const ui::Fonts& fonts = ui::fonts();
	if (fonts.heading) {
		ImGui::PushFont(fonts.heading);
	}
	ImGui::TextColored(ui::ACCENT, "Algorithm Visualizer");
	if (fonts.heading) {
		ImGui::PopFont();
	}
	std::string versionText = std::format("Version {}", version::NUMBER);
	ImGui::TextColored(ui::MUTED, "%s", versionText.c_str());
	ImGui::Spacing();
	ui::paragraph(std::format("{}: play, pause, step forward and back through every step, with the "
	                          "pseudocode line and live counters.",
	                          version::DESCRIPTION));
	std::string homepage(version::HOMEPAGE);
	ImGui::TextLinkOpenURL(homepage.c_str());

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
	ui::paragraph("The full licence texts are in the licenses folder of the downloads.");
	if (!settingsFile_.empty()) {
		ImGui::Spacing();
		std::u8string path =
		    settingsFile_.u8string(); // string() may throw for characters outside the code page
		ui::paragraph(std::format("Settings are kept in {}", std::string(path.begin(), path.end())));
	}
	ImGui::Spacing();
	if (ImGui::Button("Close", ImVec2{-1.f, 0.f}) || ImGui::IsKeyPressed(ImGuiKey_Escape)) {
		ImGui::CloseCurrentPopup();
	}
	ImGui::EndPopup();
}

int App::run(const std::optional<Screenshot>& screenshot, const std::filesystem::path& settingsFile) {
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
	} else if (!settingsFile.empty()) {
		settingsFile_ = settingsFile;
		applySettings(Settings::load(settingsFile_));
	}
	sf::Clock clock;
	int frames = 0;
	while (window_.isOpen()) {
		while (const std::optional event = window_.pollEvent()) {
			ImGui::SFML::ProcessEvent(window_, *event);
			const ImGuiIO& io = ImGui::GetIO();
			if (event->is<sf::Event::Closed>()) {
				quit();
			} else if (const auto* resized = event->getIf<sf::Event::Resized>()) {
				window_.setView(sf::View(sf::FloatRect({0.f, 0.f}, sf::Vector2f(resized->size))));
			} else if (const auto* key = event->getIf<sf::Event::KeyPressed>()) {
				if (!io.WantCaptureKeyboard && !appKey(*key)) {
					mode().keyPressed(*key);
				}
			} else if (!io.WantCaptureMouse || event->is<sf::Event::MouseButtonReleased>() ||
			           event->is<sf::Event::FocusLost>()) {
				// Releases always reach the mode, also over a panel, so a drag cannot get stuck
				sf::Vector2f mouse = window_.mapPixelToCoords(mousePixel(*event, window_));
				mode().mouseEvent(*event, mouse, canvasArea());
			}
		}
		if (!window_.isOpen()) {
			break;
		}

		sf::Time elapsed = clock.restart();
		ImGui::SFML::Update(window_, elapsed);
		int before = active_;
		layoutPanels();
		if (active_ != before) {
			// The tab was switched: whatever the old tab was dragging ends
			modes_[static_cast<size_t>(before)]->mouseEvent(sf::Event::FocusLost{}, {}, canvasArea());
		}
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
