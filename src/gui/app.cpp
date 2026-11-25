#include "gui/app.hpp"

#include "gui/caption.hpp"
#include "gui/grid_mode.hpp"
#include "gui/sort_mode.hpp"
#include "gui/theme.hpp"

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

// Tabs that are not built yet
class PlannedMode : public Mode {
public:
	PlannedMode(const char* name, const char* text) : name_(name), text_(text) {}
	const char* name() const override { return name_; }
	void controls() override { ImGui::TextWrapped("%s", text_); }
	void info() override {}
	void playback() override {}
	void update(double) override {}
	void draw(sf::RenderTarget&, sf::FloatRect) override {}
	bool keyPressed(const sf::Event::KeyPressed&) override { return false; }

private:
	const char* name_;
	const char* text_;
};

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
	window_.setMinimumSize(sf::Vector2u{1100u, 650u});
	imguiReady_ = ImGui::SFML::Init(window_, false);
	ImGui::GetIO().IniFilename = nullptr; // the layout is fixed, nothing to save
	ImGui::StyleColorsDark();
	ImGuiStyle& style = ImGui::GetStyle();
	style.WindowRounding = 0.f;
	style.FrameRounding = 4.f;
	style.GrabRounding = 4.f;
	style.FramePadding = ImVec2{8.f, 5.f};
	style.ItemSpacing = ImVec2{8.f, 7.f};
	loadFonts();

	modes_.push_back(std::make_unique<SortMode>());
	modes_.push_back(std::make_unique<GridMode>());
	modes_.push_back(std::make_unique<PlannedMode>(
	    "Graph", "Node-edge graphs (Bellman-Ford, Floyd-Warshall, MST, topological sort, SCC) come after "
	             "the grid."));
}

App::~App() {
	if (imguiReady_) {
		ImGui::SFML::Shutdown();
	}
}

// A system UI font when one is installed (sharper than ImGui's small built-in bitmap font)
void App::loadFonts() {
	ImGuiIO& io = ImGui::GetIO();
	const char* uiFont = firstExisting({"C:/Windows/Fonts/segoeui.ttf", "/System/Library/Fonts/SFNS.ttf",
	                                    "/usr/share/fonts/truetype/dejavu/DejaVuSans.ttf",
	                                    "/usr/share/fonts/TTF/DejaVuSans.ttf"});
	// Latin text plus the arrows and symbols used in captions and pseudocode
	static ImVector<ImWchar> ranges;
	if (ranges.empty()) {
		ImFontGlyphRangesBuilder builder;
		builder.AddRanges(io.Fonts->GetGlyphRangesDefault());
		builder.AddText("←→↑↓↔≤≥≠∞·…▲✓");
		builder.BuildRanges(&ranges);
	}
	ImFont* captionFont = nullptr;
	if (uiFont && io.Fonts->AddFontFromFileTTF(uiFont, 18.f, nullptr, ranges.Data)) {
		captionFont = io.Fonts->AddFontFromFileTTF(uiFont, 25.f, nullptr, ranges.Data);
	} else {
		ImFontConfig config;
		config.SizePixels = 15.f;
		io.Fonts->AddFontDefault(&config);
	}
	if (!ImGui::SFML::UpdateFontTexture()) {
		io.Fonts->Clear();
		io.Fonts->AddFontDefault();
		captionFont = nullptr;
		(void)ImGui::SFML::UpdateFontTexture();
	}
	caption::setFont(captionFont);
}

sf::FloatRect App::canvasArea() const {
	auto size = sf::Vector2f(window_.getSize());
	float m = theme::CANVAS_MARGIN;
	return {{theme::LEFT_PANEL_WIDTH + m, m},
	        {size.x - theme::LEFT_PANEL_WIDTH - theme::RIGHT_PANEL_WIDTH - 2 * m,
	         size.y - theme::PLAYBACK_HEIGHT - 2 * m}};
}

void App::layoutPanels() {
	auto size = sf::Vector2f(window_.getSize());

	placeNextWindow(0.f, 0.f, theme::LEFT_PANEL_WIDTH, size.y);
	ImGui::Begin("Controls", nullptr, PANEL_FLAGS);
	ImGui::TextColored(ImVec4{0.55f, 0.7f, 1.f, 1.f}, "ALGORITHM VISUALIZER");
	if (ImGui::BeginTabBar("modes")) {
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
	mode().controls();
	ImGui::End();

	placeNextWindow(size.x - theme::RIGHT_PANEL_WIDTH, 0.f, theme::RIGHT_PANEL_WIDTH, size.y);
	ImGui::Begin("Info", nullptr, PANEL_FLAGS);
	mode().info();
	ImGui::End();

	float middleWidth = size.x - theme::LEFT_PANEL_WIDTH - theme::RIGHT_PANEL_WIDTH;
	placeNextWindow(theme::LEFT_PANEL_WIDTH, size.y - theme::PLAYBACK_HEIGHT, middleWidth,
	                theme::PLAYBACK_HEIGHT);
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
				if (!io.WantCaptureKeyboard) {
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
