#include "core/edge_list.hpp"

#include "core/graph_layout.hpp"

#include <algorithm>
#include <format>
#include <optional>

namespace {

// The seed of the scattered start of an imported graph's layout
constexpr std::uint64_t LAYOUT_SEED = 1;

bool isDigits(std::string_view s) {
	return !s.empty() && std::ranges::all_of(s, [](char c) { return c >= '0' && c <= '9'; });
}

std::string lower(std::string_view s) {
	std::string out(s);
	for (char& c : out) {
		c = c >= 'A' && c <= 'Z' ? static_cast<char>(c - 'A' + 'a') : c;
	}
	return out;
}

std::vector<std::string_view> tokens(std::string_view line) {
	std::vector<std::string_view> out;
	std::size_t i = 0;
	auto separator = [](char c) { return c == ' ' || c == '\t' || c == ',' || c == '\r'; };
	while (i < line.size()) {
		while (i < line.size() && separator(line[i])) {
			i++;
		}
		std::size_t start = i;
		while (i < line.size() && !separator(line[i])) {
			i++;
		}
		if (i > start) {
			out.push_back(line.substr(start, i - start));
		}
	}
	return out;
}

// A node name or number, or the reason it is not one
struct NodeToken {
	int node = -1;
	std::string error;
};

NodeToken readNode(std::string_view token) {
	if (isDigits(token)) {
		long long number = token.size() > 6 ? 1'000'000 : std::stoll(std::string(token));
		if (number < 1) {
			return {-1, "node numbers start at 1 (1 = A)"};
		}
		if (number > Graph::MAX_NODES) {
			return {-1, std::format("node {} is past the limit of {} nodes", token, Graph::MAX_NODES)};
		}
		return {static_cast<int>(number - 1), {}};
	}
	int node = Graph::nodeIndex(token);
	if (node < 0) {
		return {-1, std::format("\"{}\" is not a node: use names (A, B, ..., AA) or numbers from 1", token)};
	}
	if (node >= Graph::MAX_NODES) {
		return {-1, std::format("node {} is past the limit of {} nodes", token, Graph::MAX_NODES)};
	}
	return {node, {}};
}

std::optional<long long> readWeight(std::string_view token) {
	bool negative = !token.empty() && token[0] == '-';
	std::string_view digits = negative ? token.substr(1) : token;
	if (!isDigits(digits)) {
		return std::nullopt;
	}
	// Longer numbers are out of range anyway (and could overflow)
	long long value = digits.size() > 7 ? 10'000'000 : std::stoll(std::string(digits));
	return negative ? -value : value;
}

} // namespace

EdgeList parseEdgeList(std::string_view text, bool directed) {
	EdgeList result;
	struct Edge {
		int from, to;
		long long weight;
	};
	std::vector<Edge> edges;
	int count = 0; // nodes: the highest one named + 1
	int start = -1;
	int goal = -1;
	int lineNumber = 0;
	std::size_t at = 0;
	while (at <= text.size()) {
		std::size_t end = std::min(text.find('\n', at), text.size());
		std::string_view line = text.substr(at, end - at);
		at = end + 1;
		lineNumber++;
		line = line.substr(0, std::min(line.find('#'), line.size()));
		std::vector<std::string_view> words = tokens(line);
		if (words.empty()) {
			continue;
		}
		auto error = [&](std::string message) { result.errors.push_back({lineNumber, std::move(message)}); };
		std::string keyword = lower(words[0]);
		if (words.size() == 1 && (keyword == "directed" || keyword == "undirected")) {
			directed = keyword == "directed";
			continue;
		}
		if (keyword == "start" || keyword == "goal") {
			if (words.size() != 2) {
				error(std::format("write \"{} A\": one node", keyword));
				continue;
			}
			NodeToken node = readNode(words[1]);
			if (node.node < 0) {
				error(node.error);
				continue;
			}
			(keyword == "start" ? start : goal) = node.node;
			count = std::max(count, node.node + 1);
			continue;
		}
		if (words.size() > 3) {
			error("too many values: write \"from to\" or \"from to weight\"");
			continue;
		}
		NodeToken from = readNode(words[0]);
		NodeToken to = words.size() > 1 ? readNode(words[1]) : NodeToken{0, {}};
		if (from.node < 0 || to.node < 0) {
			error(from.node < 0 ? from.error : to.error);
			continue;
		}
		if (words.size() == 1) {
			count = std::max(count, from.node + 1); // a node without edges
			continue;
		}
		long long weight = 1;
		if (words.size() == 3) {
			std::optional<long long> w = readWeight(words[2]);
			if (!w) {
				error(std::format("the weight \"{}\" is not a whole number", words[2]));
				continue;
			}
			if (*w < -MAX_LIST_WEIGHT || *w > MAX_LIST_WEIGHT) {
				error(std::format("the weight {} is out of range ({} to {})", *w, -MAX_LIST_WEIGHT,
				                  MAX_LIST_WEIGHT));
				continue;
			}
			weight = *w;
		}
		if (from.node == to.node) {
			error(std::format("an edge from {} to itself is not allowed", Graph::nodeName(from.node)));
			continue;
		}
		edges.push_back({from.node, to.node, weight});
		count = std::max({count, from.node + 1, to.node + 1});
	}
	if (count == 0 && result.errors.empty()) {
		result.errors.push_back({0, "no edges or nodes found"});
	}
	Graph& g = result.graph;
	g.setDirected(directed);
	for (int i = 0; i < count; i++) {
		g.addNode(0.f, 0.f);
	}
	for (const Edge& e : edges) {
		g.addEdge(e.from, e.to, e.weight);
	}
	g.setStart(start >= 0 ? start : 0);
	g.setGoal(goal >= 0 ? goal : std::max(0, count - 1));
	scatterAndLayout(g, LAYOUT_SEED);
	return result;
}

std::string formatEdgeList(const Graph& graph) {
	std::string out = "# Algorithm Visualizer graph: one edge per line, \"from to weight\"\n";
	out += graph.directed() ? "directed\n" : "undirected\n";
	if (graph.nodeCount() > 0) {
		out +=
		    std::format("start {}\ngoal {}\n", Graph::nodeName(graph.start()), Graph::nodeName(graph.goal()));
	}
	std::vector<bool> joined(static_cast<std::size_t>(graph.nodeCount()), false);
	for (const GraphEdge& e : graph.edges()) {
		out += std::format("{} {} {}\n", Graph::nodeName(e.from), Graph::nodeName(e.to), e.weight);
		joined[static_cast<std::size_t>(e.from)] = joined[static_cast<std::size_t>(e.to)] = true;
	}
	for (int v = 0; v < graph.nodeCount(); v++) {
		if (!joined[static_cast<std::size_t>(v)]) {
			out += Graph::nodeName(v) + "\n";
		}
	}
	return out;
}
