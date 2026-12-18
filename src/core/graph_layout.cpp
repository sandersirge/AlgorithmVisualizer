#include "core/graph_layout.hpp"

#include "core/random.hpp"

#include <algorithm>
#include <cmath>

// No fused multiply-adds: they round differently from the web version's separate steps
#ifdef __clang__
#pragma STDC FP_CONTRACT OFF
#endif

namespace {

// Rounds to 1e-9, so a last-bit difference between platforms cannot grow over the rounds
double quantize(double v) {
	return std::floor(v * 1e9 + 0.5) / 1e9;
}

} // namespace

std::vector<GraphNode> forceLayout(const Graph& graph) {
	int n = graph.nodeCount();
	if (n == 0) {
		return {};
	}
	if (n == 1) {
		return {{0.5f, 0.5f}};
	}
	auto count = static_cast<std::size_t>(n);
	std::vector<double> x(count);
	std::vector<double> y(count);
	for (std::size_t i = 0; i < count; i++) {
		x[i] = graph.nodes()[i].x;
		y[i] = graph.nodes()[i].y;
	}
	double k = std::sqrt(1.0 / n); // the ideal distance between nodes in the unit square
	std::vector<double> dx(count);
	std::vector<double> dy(count);
	for (int round = 0; round < LAYOUT_ROUNDS; round++) {
		double temperature = 0.1 * (LAYOUT_ROUNDS - round) / LAYOUT_ROUNDS; // the longest step
		std::ranges::fill(dx, 0.0);
		std::ranges::fill(dy, 0.0);
		// Every pair pushes apart with k^2 / distance
		for (std::size_t i = 0; i < count; i++) {
			for (std::size_t j = i + 1; j < count; j++) {
				double ddx = x[i] - x[j];
				double ddy = y[i] - y[j];
				double d2 = ddx * ddx + ddy * ddy;
				if (d2 < 1e-12) {
					// Nodes on the same spot: a fixed nudge apart
					ddx = 1e-4 * static_cast<double>(j - i);
					ddy = 1e-4;
					d2 = ddx * ddx + ddy * ddy;
				}
				double push = k * k / d2;
				dx[i] += ddx * push;
				dy[i] += ddy * push;
				dx[j] -= ddx * push;
				dy[j] -= ddy * push;
			}
		}
		// Every edge pulls with distance^2 / k
		for (const GraphEdge& edge : graph.edges()) {
			auto a = static_cast<std::size_t>(edge.from);
			auto b = static_cast<std::size_t>(edge.to);
			double ddx = x[a] - x[b];
			double ddy = y[a] - y[b];
			double pull = std::sqrt(ddx * ddx + ddy * ddy) / k;
			dx[a] -= ddx * pull;
			dy[a] -= ddy * pull;
			dx[b] += ddx * pull;
			dy[b] += ddy * pull;
		}
		// A weak pull to the middle, so separate parts do not drift apart; then a step of at most the
		// temperature
		for (std::size_t i = 0; i < count; i++) {
			dx[i] += (0.5 - x[i]) * k;
			dy[i] += (0.5 - y[i]) * k;
			double length = std::sqrt(dx[i] * dx[i] + dy[i] * dy[i]);
			if (length > 0.0) {
				double step = std::min(length, temperature) / length;
				x[i] = quantize(x[i] + dx[i] * step);
				y[i] = quantize(y[i] + dy[i] * step);
			}
		}
	}
	// Scaled to fill the view, each axis on its own
	auto [minX, maxX] = std::ranges::minmax(x);
	auto [minY, maxY] = std::ranges::minmax(y);
	std::vector<GraphNode> result(count);
	for (std::size_t i = 0; i < count; i++) {
		double px = maxX - minX > 1e-9 ? 0.06 + 0.88 * (x[i] - minX) / (maxX - minX) : 0.5;
		double py = maxY - minY > 1e-9 ? 0.06 + 0.88 * (y[i] - minY) / (maxY - minY) : 0.5;
		result[i] = {static_cast<float>(px), static_cast<float>(py)};
	}
	return result;
}

void moveNodes(Graph& graph, const std::vector<GraphNode>& positions) {
	for (int i = 0; i < graph.nodeCount() && i < static_cast<int>(positions.size()); i++) {
		graph.moveNode(i, positions[static_cast<std::size_t>(i)].x, positions[static_cast<std::size_t>(i)].y);
	}
}

void scatterAndLayout(Graph& graph, std::uint64_t seed) {
	Rng rng(seed);
	for (int i = 0; i < graph.nodeCount(); i++) {
		// One random number per statement: the order of function arguments differs between compilers
		double x = rng.uniform(0, 10'000) / 10'000.0;
		double y = rng.uniform(0, 10'000) / 10'000.0;
		graph.moveNode(i, static_cast<float>(x), static_cast<float>(y));
	}
	moveNodes(graph, forceLayout(graph));
}
