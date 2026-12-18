// The code view (core/code.hpp): every algorithm and data structure has a Python snippet, its markers
// point at existing pseudocode lines, every pseudocode line a run uses is carried out by some code
// line, and the web version's copy of the snippets (web/src/app/core/code-snippets.ts) equals code/*.py.
// The snippets themselves are run by tests/code_snippets_test.py.
#include "check.hpp"
#include "core/code.hpp"
#include "core/graph.hpp"
#include "core/graph_algorithms.hpp"
#include "core/graph_tracer.hpp"
#include "core/grid.hpp"
#include "core/grid_graph.hpp"
#include "core/mazes.hpp"
#include "core/paths.hpp"
#include "core/random.hpp"
#include "core/sort_tracer.hpp"
#include "core/sorts.hpp"
#include "core/structure_state.hpp"
#include "core/structures.hpp"

#include <algorithm>
#include <format>
#include <fstream>
#include <map>
#include <set>
#include <sstream>
#include <string>
#include <utility>
#include <vector>

using test::check;

namespace {

// An algorithm of any registry: its pseudocode and the lines its runs use on small inputs
struct Entry {
	std::string id;
	const std::vector<std::string_view>* pseudocode;
	std::set<int> used;
};

void addLines(std::set<int>& used, Generator<Event> run) {
	long long count = 0;
	for (const Event& e : run) {
		if (e.line >= 0) {
			used.insert(e.line);
		}
		if (++count >= 200'000) {
			break; // bogo sort
		}
	}
}

// The same inputs as the parity test: every distribution, maze and graph preset; the data structures
// run random operation lists of several sizes and seeds, and a few typed ones for the rarer cases
std::vector<Entry> allEntries() {
	std::vector<Entry> entries;
	for (const SortAlgorithm& a : sortAlgorithms()) {
		Entry entry{std::string(a.id), &a.pseudocode, {}};
		for (Distribution d : ALL_DISTRIBUTIONS) {
			SortTracer tracer(makeData(std::min(16, a.maxSize), d, 3));
			addLines(entry.used, a.run(tracer));
		}
		entries.push_back(std::move(entry));
	}
	for (const PathAlgorithm& a : gridAlgorithms()) {
		Entry entry{std::string(a.id), &a.pseudocode, {}};
		for (MazeKind maze : ALL_MAZES) {
			for (bool diagonal : {true, false}) {
				Grid grid(15, 11);
				grid.setDiagonal(diagonal);
				generateMaze(grid, maze, 5);
				GridGraph cells(grid);
				GraphTracer tracer(grid.nodeCount(), a.cellGraph ? cells.edgeCount() : 0);
				SearchProblem problem{grid, &grid, grid.start(), grid.goal()};
				addLines(entry.used, a.run(tracer, problem));
			}
		}
		if (findPath(a.id) && !a.gridOnly) {
			for (GraphPreset preset : ALL_PRESETS) {
				for (bool directed : {false, true}) {
					Graph graph = makeGraph(preset, 8, directed, 2);
					GraphTracer tracer(graph.nodeCount(), graph.edgeCount(), false);
					SearchProblem problem{graph, nullptr, graph.start(), graph.goal()};
					addLines(entry.used, a.run(tracer, problem));
				}
			}
		}
		entries.push_back(std::move(entry));
	}
	for (const GraphAlgorithm& a : graphAlgorithms()) {
		Entry entry{std::string(a.id), &a.pseudocode, {}};
		for (GraphPreset preset : ALL_PRESETS) {
			for (bool directed : {false, true}) {
				Graph graph = makeGraph(preset, 8, directed, 2);
				GraphTracer tracer(graph.nodeCount(), graph.edgeCount(), a.usesMatrix);
				addLines(entry.used, a.run(tracer, graph));
			}
		}
		entries.push_back(std::move(entry));
	}
	for (MazeKind kind : ALL_MAZES) {
		const MazeInfo& info = mazeInfo(kind);
		Entry entry{std::string(info.id), &info.pseudocode, {}};
		for (auto [width, height] : {std::pair{15, 11}, std::pair{20, 13}}) {
			Grid grid(width, height);
			prepareMaze(grid, kind);
			MazeTracer tracer(grid);
			addLines(entry.used, mazeRun(tracer, grid, kind, 5));
		}
		entries.push_back(std::move(entry));
	}
	for (const DataStructure& s : dataStructures()) {
		Entry entry{std::string(s.id), &s.pseudocode, {}};
		for (int size : {2, 6, 16, 24}) {
			for (std::uint64_t seed = 1; seed <= 8; seed++) {
				StructureTracer tracer;
				// The run keeps a reference to the operations
				std::vector<Operation> ops = randomOperations(s.kind, size, seed);
				addLines(entry.used, s.run(tracer, ops));
			}
		}
		for (std::string_view text : {"extract, insert 5, extract, extract",
		                              "1 2 3 4 5 6 7, delete 4, find 9", "union 0 1, union 1 0, find 1"}) {
			StructureTracer tracer;
			std::vector<Operation> ops = parseOperations(text, s.kind).operations;
			addLines(entry.used, s.run(tracer, ops));
		}
		entries.push_back(std::move(entry));
	}
	return entries;
}

void testRegistries() {
	std::vector<Entry> entries = allEntries();
	std::set<std::string> ids;
	for (const Entry& entry : entries) {
		ids.insert(entry.id);
		const CodeSnippet* snippet = findCode(entry.id);
		if (!check(snippet != nullptr, entry.id + ": has a snippet (code/" + entry.id + ".py or # also:)")) {
			continue;
		}
		int size = static_cast<int>(entry.pseudocode->size());
		bool anyMarker = false;
		for (std::size_t i = 0; i < snippet->lines.size(); i++) {
			for (int line : snippet->lines[i].pseudocode) {
				anyMarker = true;
				check(line >= 0 && line < size, std::format("{}: code line {} marks pseudocode line {} of {}",
				                                            entry.id, i + 1, line + 1, size));
			}
		}
		check(anyMarker, entry.id + ": the snippet has markers");
		for (int line : entry.used) {
			check(!codeLinesFor(*snippet, line).empty(),
			      std::format("{}: pseudocode line {} (used by the run) has code", entry.id, line + 1));
		}
	}
	// Every snippet and every id it names belongs to an algorithm
	for (const CodeSnippet& snippet : codeSnippets()) {
		for (const std::string& id : snippet.ids) {
			check(ids.contains(id), "code/" + snippet.name + ".py: " + id + " is a registry id");
		}
	}
	check(entries.size() >= 92, std::format("{} algorithms", entries.size()));
}

void testParsing() {
	CodeSnippet s = parseCodeSnippet("demo", "# also: one two\r\n"
	                                         "def f(a):  # @1\n"
	                                         "    x = 'b # @9'  # see # @2,3\n"
	                                         "    \"\"\"doc\n"
	                                         "    more\"\"\" + 12\n"
	                                         "    return len(a)  # done\n");
	check(s.ids == std::vector<std::string>{"demo", "one", "two"}, "the also line adds ids");
	check(s.lines.size() == 5, "the also line is not shown");
	check(s.lines[0].text == "def f(a):" && s.lines[0].pseudocode == std::vector<int>{0}, "a marker");
	check(s.lines[1].text == "    x = 'b # @9'  # see" && s.lines[1].pseudocode == std::vector<int>{1, 2},
	      "two lines in one marker, after a comment");
	check(s.lines[4].pseudocode.empty() && s.lines[4].text == "    return len(a)  # done", "no marker");
	auto parts = [](const CodeLine& line) {
		std::vector<std::pair<std::string, CodeToken>> out;
		out.reserve(line.spans.size());
		for (const CodeSpan& span : line.spans) {
			out.emplace_back(line.text.substr(static_cast<std::size_t>(span.begin),
			                                  static_cast<std::size_t>(span.end - span.begin)),
			                 span.kind);
		}
		return out;
	};
	using P = std::pair<std::string, CodeToken>;
	check(parts(s.lines[0]) == std::vector<P>{{"def", CodeToken::Keyword}}, "a keyword");
	check(parts(s.lines[1]) == std::vector<P>{{"'b # @9'", CodeToken::String}, {"# see", CodeToken::Comment}},
	      "a string with a hash, then a comment");
	check(parts(s.lines[2]) == std::vector<P>{{"\"\"\"doc", CodeToken::String}}, "a docstring opens");
	check(parts(s.lines[3]) ==
	          std::vector<P>{{"    more\"\"\"", CodeToken::String}, {"12", CodeToken::Number}},
	      "a docstring closes on the next line");
	check(parts(s.lines[4]) == std::vector<P>{{"return", CodeToken::Keyword},
	                                          {"len", CodeToken::Builtin},
	                                          {"# done", CodeToken::Comment}},
	      "builtins and comments");
	check(codeLinesFor(s, 1) == std::vector<int>{1} && codeLinesFor(s, 7).empty(),
	      "the code lines of a pseudocode line");
	check(findCode("weighted_astar") == findCode("astar") && findCode("astar") != nullptr, "an alias");
	check(findCode("no such algorithm") == nullptr, "unknown ids have no code");
}

// The template literals of code-snippets.ts: name -> text
std::map<std::string, std::string> readWebSnippets(const std::string& file) {
	std::ifstream in(file, std::ios::binary);
	std::stringstream buffer;
	buffer << in.rdbuf();
	std::string text = buffer.str();
	std::erase(text, '\r');
	std::map<std::string, std::string> result;
	const std::string open = ": String.raw`";
	for (std::size_t at = text.find(open); at != std::string::npos; at = text.find(open, at + 1)) {
		std::size_t lineStart = text.rfind('\n', at) + 1;
		std::string name = text.substr(lineStart, at - lineStart);
		std::erase(name, ' ');
		std::erase(name, '\'');
		std::size_t begin = at + open.size();
		std::size_t end = text.find('`', begin);
		result[name] = text.substr(begin, end - begin);
	}
	return result;
}

void testWebCopy() {
	std::string file = ALGOVIZ_SOURCE_DIR "/web/src/app/core/code-snippets.ts";
	std::map<std::string, std::string> web = readWebSnippets(file);
	check(web.size() == rawCodeSnippets().size(),
	      std::format("{} has {} snippets, code/ {} (regenerate it: cd web; npm run code)", file, web.size(),
	                  rawCodeSnippets().size()));
	for (const RawCodeSnippet& raw : rawCodeSnippets()) {
		auto it = web.find(std::string(raw.name));
		check(it != web.end() && it->second == raw.text,
		      std::format("code-snippets.ts: {} equals code/{}.py (regenerate it: cd web; npm run code)",
		                  raw.name, raw.name));
	}
}

} // namespace

int main() {
	testParsing();
	testRegistries();
	testWebCopy();
	return test::report("code_test");
}
