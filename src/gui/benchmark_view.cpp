#include "gui/benchmark_view.hpp"

#include "gui/scale.hpp"
#include "gui/theme.hpp"
#include "gui/ui.hpp"

#include <imgui.h>

#include <algorithm>
#include <cctype>
#include <chrono>
#include <cmath>
#include <format>
#include <string>

namespace {

using scale::px;

constexpr int MAX_SIZES[] = {256, 1024, 2048, 4096};
constexpr std::string_view DEFAULT_SELECTION[] = {"bubble", "selection", "insertion", "shell",
                                                  "merge",  "quick",     "heap"};

// Series colours, in the order the algorithms are listed
ImU32 u32(sf::Color color, std::uint8_t alpha = 255) {
	return IM_COL32(color.r, color.g, color.b, alpha);
}

// Colours of the active theme: the curves, the grid lines, axis labels and the reference curves
sf::Color seriesColour(std::size_t index) {
	const auto& series = theme::colors().series;
	return series[index % series.size()];
}
ImU32 colourOf(std::size_t index) {
	return u32(seriesColour(index));
}
ImU32 gridColour() {
	return u32(theme::colors().ink, 22);
}
ImU32 axisText() {
	return u32(theme::MUTED);
}
ImU32 referenceColour() {
	return u32(theme::colors().muted, 150);
}

ImU32 faded(ImU32 colour, float alpha) {
	ImVec4 c = ImGui::ColorConvertU32ToFloat4(colour);
	c.w *= alpha;
	return ImGui::ColorConvertFloat4ToU32(c);
}

// The comparison curves: n, n log2 n and n^2
struct Reference {
	const char* label;
	double (*value)(double n);
};
constexpr Reference REFERENCES[] = {
    {"n", [](double n) { return n; }},
    {"n log n", [](double n) { return n * std::log2(n); }},
    {"n\u00B2", [](double n) { return n * n; }},
};

// A dashed polyline
void dashed(ImDrawList* draw, const std::vector<ImVec2>& points, ImU32 colour, float thickness) {
	float dash = px(6.f);
	float gap = px(5.f);
	float along = 0.f; // position within the dash pattern
	for (std::size_t i = 1; i < points.size(); i++) {
		ImVec2 a = points[i - 1];
		ImVec2 b = points[i];
		float length = std::hypot(b.x - a.x, b.y - a.y);
		float t = 0.f;
		while (t < length) {
			float period = along < dash ? dash - along : dash + gap - along;
			float step = std::min(period, length - t);
			if (along < dash) {
				ImVec2 from{a.x + (b.x - a.x) * t / length, a.y + (b.y - a.y) * t / length};
				ImVec2 to{a.x + (b.x - a.x) * (t + step) / length, a.y + (b.y - a.y) * (t + step) / length};
				draw->AddLine(from, to, colour, thickness);
			}
			t += step;
			along = std::fmod(along + step, dash + gap);
		}
	}
}

std::string withSeparators(long long value) {
	std::string digits = std::to_string(value);
	std::string result;
	int count = 0;
	for (auto it = digits.rbegin(); it != digits.rend(); ++it) {
		if (count > 0 && count % 3 == 0 && *it != '-') {
			result.insert(result.begin(), ',');
		}
		result.insert(result.begin(), *it);
		count++;
	}
	return result;
}

} // namespace

BenchmarkView::BenchmarkView() {
	auto all = sortAlgorithms();
	selected_.assign(all.size(), false);
	for (std::size_t i = 0; i < all.size(); i++) {
		selected_[i] = std::ranges::find(DEFAULT_SELECTION, all[i].id) != std::end(DEFAULT_SELECTION);
	}
}

std::vector<const SortAlgorithm*> BenchmarkView::chosen() const {
	std::vector<const SortAlgorithm*> result;
	auto all = sortAlgorithms();
	for (std::size_t i = 0; i < all.size(); i++) {
		if (selected_[i]) {
			result.push_back(&all[i]);
		}
	}
	return result;
}

int BenchmarkView::maxSize() const {
	return MAX_SIZES[std::clamp(maxSizeIndex_, 0, static_cast<int>(std::size(MAX_SIZES)) - 1)];
}

void BenchmarkView::start() {
	benchmark_ =
	    SortBenchmark(chosen(), benchmarkSizes(maxSize()), ALL_DISTRIBUTIONS[orderIndex_], 1 + orderIndex_);
	running_ = !benchmark_.finished();
	started_ = true;
}

void BenchmarkView::toggleRunning() {
	if (benchmark_.finished()) {
		start();
	} else {
		running_ = !running_;
	}
}

void BenchmarkView::runToEnd() {
	if (!started_) {
		start();
	}
	while (benchmark_.run(1'000'000)) {
	}
	running_ = false;
}

void BenchmarkView::update(double seconds) {
	if (!started_) {
		start(); // the first visit measures right away
	}
	if (!running_) {
		return;
	}
	// About half a frame of work: the window stays responsive
	using Clock = std::chrono::steady_clock;
	auto deadline = Clock::now() + std::chrono::duration<double>(std::clamp(seconds * 0.5, 0.004, 0.02));
	while (Clock::now() < deadline) {
		if (!benchmark_.run(5'000)) {
			running_ = false;
			break;
		}
	}
}

void BenchmarkView::controls() {
	bool changed = false;
	if (ui::beginSection("Compare")) {
		auto all = sortAlgorithms();
		// Two columns in the small font, so the longer names fit
		if (ui::fonts().small) {
			ImGui::PushFont(ui::fonts().small);
		}
		ImGui::PushStyleVar(ImGuiStyleVar_FramePadding, ImVec2{px(3.f), px(2.f)});
		if (ImGui::BeginTable("algorithms", 2)) {
			for (std::size_t i = 0; i < all.size(); i++) {
				ImGui::TableNextColumn();
				bool on = selected_[i];
				if (ui::checkbox(std::string(all[i].name).c_str(), &on)) {
					selected_[i] = on;
					changed = true;
				}
				if (all[i].id == "bogo" || all[i].id == "stooge") {
					ImGui::SetItemTooltip("%s is very slow: its curve stops early (over %s steps)",
					                      std::string(all[i].name).c_str(),
					                      shortCount(SortBenchmark::DEFAULT_LIMIT).c_str());
				} else {
					ImGui::SetItemTooltip("%s (%s)", std::string(all[i].name).c_str(),
					                      std::string(all[i].family).c_str());
				}
			}
			ImGui::EndTable();
		}
		ImGui::PopStyleVar();
		if (ui::fonts().small) {
			ImGui::PopFont();
		}
		float half = (ImGui::GetContentRegionAvail().x - ImGui::GetStyle().ItemSpacing.x) / 2.f;
		if (ImGui::Button("All", ImVec2{half, 0.f})) {
			selected_.assign(selected_.size(), true);
			changed = true;
		}
		ImGui::SameLine();
		if (ImGui::Button("None", ImVec2{-1.f, 0.f})) {
			selected_.assign(selected_.size(), false);
			changed = true;
		}
		ui::endSection();
	}

	if (ui::beginSection("Count")) {
		for (BenchmarkMetric metric : ALL_METRICS) {
			if (ui::radioButton(std::string(metricName(metric)).c_str(), metric_ == metric)) {
				metric_ = metric; // the runs already counted everything: nothing to measure again
			}
		}
		ui::endSection();
	}

	if (ui::beginSection("Input")) {
		ui::field("Order");
		if (ImGui::BeginCombo("##order",
		                      std::string(distributionName(ALL_DISTRIBUTIONS[orderIndex_])).c_str())) {
			for (int i = 0; i < static_cast<int>(std::size(ALL_DISTRIBUTIONS)); i++) {
				if (ImGui::Selectable(std::string(distributionName(ALL_DISTRIBUTIONS[i])).c_str(),
				                      i == orderIndex_)) {
					orderIndex_ = i;
					changed = true;
				}
			}
			ImGui::EndCombo();
		}
		ImGui::SetItemTooltip("Sorted and reversed inputs show the best and worst cases");
		ui::field("Up to n");
		std::string largest = std::to_string(maxSize());
		if (ImGui::BeginCombo("##up_to_n", largest.c_str())) {
			for (int i = 0; i < static_cast<int>(std::size(MAX_SIZES)); i++) {
				if (ImGui::Selectable(std::to_string(MAX_SIZES[i]).c_str(), i == maxSizeIndex_)) {
					maxSizeIndex_ = i;
					changed = true;
				}
			}
			ImGui::EndCombo();
		}
		ui::paragraph(
		    std::format("Every algorithm sorts the same input for each n. A run that needs more than "
		                "{} steps ends its curve.",
		                shortCount(SortBenchmark::DEFAULT_LIMIT)));
		ui::endSection();
	}
	if (changed) {
		start();
	}
}

void BenchmarkView::bar() {
	float buttonWidth = px(90.f);
	if (running_) {
		if (ImGui::Button("Stop", ImVec2{buttonWidth, 0.f})) {
			running_ = false;
		}
		ImGui::SetItemTooltip("Stop measuring (the curves keep what is done)");
	} else {
		if (ImGui::Button(benchmark_.finished() ? "Run again" : "Continue", ImVec2{buttonWidth, 0.f})) {
			if (benchmark_.finished()) {
				start();
			} else {
				running_ = true;
			}
		}
	}
	ImGui::SameLine();
	std::string text =
	    benchmark_.finished()
	        ? std::format("done: {} algorithms, n = 8 .. {}", benchmark_.series().size(), maxSize())
	        : std::format("{}{}", running_ ? "measuring " : "stopped at ", benchmark_.current());
	ImGui::ProgressBar(static_cast<float>(benchmark_.progress()), ImVec2{-1.f, 0.f}, text.c_str());
	ui::hint("Both axes are logarithmic. Hover over the chart for the numbers at each n.");
}

void BenchmarkView::info(const SortAlgorithm& highlighted) {
	if (ui::beginSection("Reading the chart")) {
		ui::paragraph(
		    "Both axes are logarithmic, so a power law is a straight line whose slope is the exponent: "
		    "n\u00B2 climbs twice as steeply as n. The dashed lines are n, n log n and n\u00B2. "
		    "Curves parallel to a dashed line grow like it; the vertical gap is a constant factor.");
		ui::paragraph("The highlighted curve is the algorithm selected above.");
		ui::endSection();
	}

	const SortBenchmark::Series* series = nullptr;
	for (const auto& s : benchmark_.series()) {
		if (s.algorithm == &highlighted) {
			series = &s;
		}
	}
	if (!ui::beginSection(std::format("Measured: {}", highlighted.name).c_str(), "measured")) {
		return;
	}
	if (!series) {
		ui::note("Tick this algorithm under Compare to measure it.", ui::ACCENT);
		ui::endSection();
		return;
	}
	if (series->points.empty()) {
		ui::hint("Nothing measured yet.");
		ui::endSection();
		return;
	}
	std::string metric(metricName(metric_));
	ImGuiTableFlags flags =
	    ImGuiTableFlags_Borders | ImGuiTableFlags_RowBg | ImGuiTableFlags_SizingStretchProp;
	if (ImGui::BeginTable("measured", 4, flags)) {
		ImGui::TableSetupColumn("n");
		ImGui::TableSetupColumn(metric.c_str());
		ImGui::TableSetupColumn("/ n log n");
		ImGui::TableSetupColumn("/ n\u00B2");
		ImGui::TableHeadersRow();
		for (const auto& point : series->points) {
			double n = point.size;
			auto value = static_cast<double>(metricValue(point.counts, metric_));
			ImGui::TableNextColumn();
			ImGui::Text("%d", point.size);
			ImGui::TableNextColumn();
			ImGui::TextUnformatted(withSeparators(metricValue(point.counts, metric_)).c_str());
			ImGui::TableNextColumn();
			ImGui::Text("%.2f", value / (n * std::log2(n)));
			ImGui::TableNextColumn();
			ImGui::Text("%.3f", value / (n * n));
		}
		ImGui::EndTable();
	}
	ui::paragraph("A column that settles to a constant shows the growth rate: e.g. merge sort's "
	              "comparisons / n log n stay near 1, bubble sort's / n\u00B2 near 0.5.");
	if (series->stoppedAt > 0) {
		ui::note(std::format("Stopped at n = {}: that run needed more than {} steps.", series->stoppedAt,
		                     shortCount(SortBenchmark::DEFAULT_LIMIT)));
	}
	ui::endSection();
}

void BenchmarkView::draw(sf::FloatRect area, const SortAlgorithm& highlighted) {
	ImGui::SetNextWindowPos({area.position.x, area.position.y});
	ImGui::SetNextWindowSize({area.size.x, area.size.y});
	constexpr ImGuiWindowFlags FLAGS = ImGuiWindowFlags_NoDecoration | ImGuiWindowFlags_NoMove |
	                                   ImGuiWindowFlags_NoBackground | ImGuiWindowFlags_NoSavedSettings |
	                                   ImGuiWindowFlags_NoBringToFrontOnFocus |
	                                   ImGuiWindowFlags_NoFocusOnAppearing;
	ImGui::Begin("##benchmark", nullptr, FLAGS);
	ImDrawList* draw = ImGui::GetWindowDrawList();
	const ui::Fonts& fonts = ui::fonts();
	ImFont* font = ImGui::GetFont();
	float fontSize = ImGui::GetFontSize();

	// Title
	std::string title = std::format("{} by input size  \u00B7  {} input", metricName(metric_),
	                                distributionName(benchmark_.distribution()));
	title[0] = static_cast<char>(std::toupper(static_cast<unsigned char>(title[0])));
	ImFont* titleFont = fonts.heading ? fonts.heading : font;
	draw->AddText(titleFont, titleFont->FontSize, {area.position.x + px(12.f), area.position.y + px(6.f)},
	              u32(theme::TEXT), title.c_str());

	const auto& allSeries = benchmark_.series();
	// Legend width: the longest name
	float legendWidth = px(120.f);
	for (const auto& s : allSeries) {
		legendWidth =
		    std::max(legendWidth, ImGui::CalcTextSize(std::string(s.algorithm->name).c_str()).x + px(40.f));
	}
	ImVec2 plotMin{area.position.x + px(64.f), area.position.y + px(48.f)};
	ImVec2 plotMax{area.position.x + area.size.x - legendWidth - px(24.f),
	               area.position.y + area.size.y - px(44.f)};
	if (plotMax.x - plotMin.x < px(120.f) || plotMax.y - plotMin.y < px(80.f)) {
		ImGui::End();
		return; // too small to draw anything useful
	}

	// Ranges: x over the sizes, y over the measured values (whole decades)
	const std::vector<int>& sizes = benchmark_.sizes();
	double xLo = std::log2(8.0);
	double xHi = std::log2(std::max(16.0, static_cast<double>(sizes.empty() ? 16 : sizes.back())));
	double maxValue = 10;
	double minValue = 1e18;
	for (const auto& s : allSeries) {
		for (const auto& point : s.points) {
			auto v = static_cast<double>(metricValue(point.counts, metric_));
			if (v > 0) {
				maxValue = std::max(maxValue, v);
				minValue = std::min(minValue, v);
			}
		}
	}
	minValue = std::min(minValue, 8.0);
	double yLo = std::floor(std::log10(minValue));
	double yHi = std::ceil(std::log10(maxValue * 1.5));
	if (yHi - yLo < 2) {
		yHi = yLo + 2;
	}
	auto toScreen = [&](double n, double value) {
		float fx = static_cast<float>((std::log2(n) - xLo) / (xHi - xLo));
		float fy = static_cast<float>((std::log10(value) - yLo) / (yHi - yLo));
		return ImVec2{plotMin.x + fx * (plotMax.x - plotMin.x), plotMax.y - fy * (plotMax.y - plotMin.y)};
	};

	// Grid and axis labels
	float small = fontSize * 0.85f;
	for (double decade = yLo; decade <= yHi + 1e-9; decade++) {
		float y = toScreen(8, std::pow(10.0, decade)).y;
		draw->AddLine({plotMin.x, y}, {plotMax.x, y}, gridColour());
		std::string label = shortCount(std::pow(10.0, decade));
		ImVec2 size = font->CalcTextSizeA(small, 1e9f, 0.f, label.c_str());
		draw->AddText(font, small, {plotMin.x - size.x - px(8.f), y - size.y / 2.f}, axisText(),
		              label.c_str());
	}
	for (double power = xLo; power <= xHi + 1e-9; power++) {
		double n = std::pow(2.0, power);
		float x = toScreen(n, 10).x;
		draw->AddLine({x, plotMin.y}, {x, plotMax.y}, gridColour());
		std::string label = std::format("{:.0f}", n);
		ImVec2 size = font->CalcTextSizeA(small, 1e9f, 0.f, label.c_str());
		draw->AddText(font, small, {x - size.x / 2.f, plotMax.y + px(6.f)}, axisText(), label.c_str());
	}
	draw->AddRect(plotMin, plotMax, u32(theme::colors().ink, 40));
	std::string xTitle = "n (input size)";
	ImVec2 xTitleSize = font->CalcTextSizeA(small, 1e9f, 0.f, xTitle.c_str());
	draw->AddText(font, small, {(plotMin.x + plotMax.x - xTitleSize.x) / 2.f, plotMax.y + px(24.f)},
	              axisText(), xTitle.c_str());

	draw->PushClipRect(plotMin, plotMax, true);
	// Reference curves, labelled where they leave the plot
	for (const Reference& reference : REFERENCES) {
		std::vector<ImVec2> points;
		for (int i = 0; i <= 40; i++) {
			double n = std::pow(2.0, xLo + (xHi - xLo) * i / 40.0);
			points.push_back(toScreen(n, reference.value(n)));
		}
		dashed(draw, points, referenceColour(), px(1.5f));
		// The label at the last point inside the plot
		ImVec2 at = points.front();
		for (const ImVec2& p : points) {
			if (p.y >= plotMin.y + px(4.f)) {
				at = p;
			}
		}
		draw->AddText(font, small,
		              {at.x - px(4.f) - font->CalcTextSizeA(small, 1e9f, 0.f, reference.label).x,
		               at.y - small - px(2.f)},
		              referenceColour(), reference.label);
	}
	// The series; the highlighted one last, on top
	std::vector<std::size_t> order;
	for (std::size_t i = 0; i < allSeries.size(); i++) {
		if (allSeries[i].algorithm != &highlighted) {
			order.push_back(i);
		}
	}
	for (std::size_t i = 0; i < allSeries.size(); i++) {
		if (allSeries[i].algorithm == &highlighted) {
			order.push_back(i);
		}
	}
	bool anyHighlight =
	    std::ranges::any_of(allSeries, [&](const auto& s) { return s.algorithm == &highlighted; });
	for (std::size_t i : order) {
		const auto& s = allSeries[i];
		bool strong = s.algorithm == &highlighted;
		ImU32 colour = anyHighlight && !strong ? faded(colourOf(i), 0.75f) : colourOf(i);
		std::vector<ImVec2> points;
		for (const auto& point : s.points) {
			auto v = static_cast<double>(metricValue(point.counts, metric_));
			if (v > 0) { // log axes: zero (e.g. counting sort's comparisons) is not drawn
				points.push_back(toScreen(point.size, v));
			}
		}
		if (points.size() > 1) {
			draw->AddPolyline(points.data(), static_cast<int>(points.size()), colour, ImDrawFlags_None,
			                  strong ? px(3.5f) : px(2.f));
		}
		for (const ImVec2& p : points) {
			draw->AddCircleFilled(p, strong ? px(4.f) : px(2.8f), colour);
		}
		if (s.stoppedAt > 0 && !points.empty()) {
			// An arrow up: the next size needed more steps than the limit
			ImVec2 p = points.back();
			draw->AddTriangleFilled({p.x, p.y - px(14.f)}, {p.x - px(5.f), p.y - px(6.f)},
			                        {p.x + px(5.f), p.y - px(6.f)}, colour);
		}
	}
	draw->PopClipRect();

	// Legend
	float y = plotMin.y;
	float x = plotMax.x + px(20.f);
	for (std::size_t i = 0; i < allSeries.size(); i++) {
		const auto& s = allSeries[i];
		bool strong = s.algorithm == &highlighted;
		draw->AddLine({x, y + fontSize / 2.f}, {x + px(18.f), y + fontSize / 2.f}, colourOf(i),
		              strong ? px(3.5f) : px(2.f));
		std::string name(s.algorithm->name);
		ImFont* nameFont = strong && fonts.heading ? fonts.heading : font;
		draw->AddText(nameFont, fontSize, {x + px(24.f), y},
		              strong ? u32(theme::colors().ink) : u32(theme::TEXT), name.c_str());
		y += fontSize + px(4.f);
		std::string note;
		if (s.stoppedAt > 0) {
			note = std::format("stops at n = {}", s.stoppedAt);
		} else if (!s.points.empty() && metricValue(s.points.back().counts, metric_) == 0) {
			note = std::format("no {}", metricName(metric_));
		}
		if (!note.empty()) {
			draw->AddText(font, small, {x + px(24.f), y}, axisText(), note.c_str());
			y += small + px(4.f);
		}
		y += px(4.f);
	}
	if (allSeries.empty()) {
		draw->AddText(font, fontSize, {plotMin.x + px(20.f), plotMin.y + px(20.f)}, axisText(),
		              "Tick some algorithms under Compare (left).");
	}

	// Hover: the numbers at the nearest size
	ImVec2 mouse = ImGui::GetMousePos();
	if (!sizes.empty() && ImGui::IsWindowHovered() && ImGui::IsMouseHoveringRect(plotMin, plotMax)) {
		int nearest = sizes.front();
		for (int n : sizes) {
			if (std::abs(toScreen(n, 10).x - mouse.x) < std::abs(toScreen(nearest, 10).x - mouse.x)) {
				nearest = n;
			}
		}
		float lineX = toScreen(nearest, 10).x;
		draw->AddLine({lineX, plotMin.y}, {lineX, plotMax.y}, u32(theme::colors().ink, 70), px(1.f));
		struct Row {
			std::size_t series;
			long long value;
		};
		std::vector<Row> rows;
		for (std::size_t i = 0; i < allSeries.size(); i++) {
			for (const auto& point : allSeries[i].points) {
				if (point.size == nearest) {
					rows.push_back({i, metricValue(point.counts, metric_)});
				}
			}
		}
		std::ranges::sort(rows, [](const Row& a, const Row& b) { return a.value > b.value; });
		ImGui::BeginTooltip();
		ImGui::Text("n = %d   (%s)", nearest, std::string(metricName(metric_)).c_str());
		ImGui::Separator();
		for (const Row& row : rows) {
			ImVec4 c = ui::markText(seriesColour(row.series)); // readable on the tooltip
			ImGui::TextColored(c, "%-22s %12s", std::string(allSeries[row.series].algorithm->name).c_str(),
			                   withSeparators(row.value).c_str());
		}
		if (rows.empty()) {
			ImGui::TextDisabled("not measured yet");
		}
		ImGui::Separator();
		for (const Reference& reference : REFERENCES) {
			ImGui::TextDisabled("%-22s %12s", reference.label,
			                    withSeparators(std::llround(reference.value(nearest))).c_str());
		}
		ImGui::EndTooltip();
	}
	ImGui::End();
}

void BenchmarkView::saveSettings(Settings& settings) const {
	std::string ids;
	auto all = sortAlgorithms();
	for (std::size_t i = 0; i < all.size(); i++) {
		if (selected_[i]) {
			ids += (ids.empty() ? "" : ",") + std::string(all[i].id);
		}
	}
	settings.set("benchmark.algorithms", ids);
	settings.setInt("benchmark.metric", static_cast<int>(metric_));
	settings.setInt("benchmark.order", orderIndex_);
	settings.setInt("benchmark.max_n", maxSize());
}

void BenchmarkView::loadSettings(const Settings& settings) {
	if (auto ids = settings.get("benchmark.algorithms")) {
		auto all = sortAlgorithms();
		for (std::size_t i = 0; i < all.size(); i++) {
			std::string id(all[i].id);
			std::string list = "," + *ids + ",";
			selected_[i] = list.find("," + id + ",") != std::string::npos;
		}
	}
	metric_ = ALL_METRICS[settings.getInt("benchmark.metric", static_cast<int>(metric_), 0,
	                                      static_cast<long long>(std::size(ALL_METRICS)) - 1)];
	orderIndex_ = static_cast<int>(settings.getInt("benchmark.order", orderIndex_, 0,
	                                               static_cast<long long>(std::size(ALL_DISTRIBUTIONS)) - 1));
	auto wanted = settings.getInt("benchmark.max_n", maxSize(), 0, 1'000'000);
	for (int i = 0; i < static_cast<int>(std::size(MAX_SIZES)); i++) {
		if (MAX_SIZES[i] == wanted) {
			maxSizeIndex_ = i;
		}
	}
	started_ = false; // measured again on the next visit
}
