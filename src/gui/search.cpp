#include "gui/search.hpp"

#include "core/graph_algorithms.hpp"
#include "core/mazes.hpp"
#include "core/paths.hpp"
#include "core/settings.hpp"
#include "core/sorts.hpp"
#include "core/structures.hpp"

#include <algorithm>
#include <array>
#include <format>
#include <iterator>
#include <optional>

namespace search {
using toolbar::App;

namespace {

struct Tab {
	std::string_view id, name;
};
constexpr Tab TABS[] = {
    {"sort", "Sorting"}, {"grid", "Grid"}, {"graph", "Graph"}, {"structures", "Data structures"}};

// The family the graph tab lists the path searches in
constexpr std::string_view PATH_FAMILY = "Shortest path (start to goal)";

// Other words for a family (first) or an algorithm: abbreviations and common names that its name, family
// and description do not have
struct Alias {
	std::string_view of, words;
};
constexpr Alias ALIASES[] = {
    {"Uninformed", "shortest path pathfinding"},
    {"Informed (heuristic)", "shortest path pathfinding"},
    {"Grid only", "shortest path pathfinding"},
    {"Incremental (dynamic)", "shortest path pathfinding replanning"},
    {"Maze solvers", "pathfinding labyrinth"},
    {"Shortest path (start to goal)", "shortest path pathfinding"},
    {"All pairs", "shortest path apsp"},
    {"Minimum spanning tree", "mst"},
    {"Directed graphs", "digraph"},
    {"Walks and tours", "route"},
    {"Colouring", "coloring chromatic"},
    {"Flow and matching", "network"},
    {"Heaps", "priority queue"},
    {"Search trees", "ordered set map"},
    {"Hash tables", "hash map dictionary set"},
    {"Disjoint sets", "dsu disjoint set"},
    {"Slow on purpose", "joke"},
    {"bfs", "bfs"},
    {"dfs", "dfs"},
    {"greedy", "gbfs"},
    {"jps", "jps"},
    {"idastar", "iterative deepening"},
    {"grid_prim", "mst minimum"},
    {"grid_kruskal", "mst minimum"},
    {"grid_boruvka", "mst minimum"},
    {"grid_components", "flood fill"},
    {"tarjan", "strongly connected components"},
    {"kosaraju", "strongly connected components"},
    {"topological", "dag order"},
    {"articulation", "cut vertex"},
    {"hierholzer", "eulerian circuit"},
    {"bipartite", "two coloring"},
    {"edmonds_karp", "maximum flow min cut ford fulkerson"},
    {"dinic", "maximum flow min cut"},
    {"hopcroft_karp", "maximum"},
    {"tsp_nearest", "travelling traveling salesman"},
    {"tsp_2opt", "travelling traveling salesman two opt"},
    {"pdq", "pdq"},
    {"intro", "introspective"},
    {"cocktail", "bidirectional bubble"},
};

// The actions, in the order they are listed; app.cpp and web/src/app/shared/search-palette.ts do them
struct Action {
	std::string_view id, name, aliases, key;
	App app = App::Both;
};
constexpr Action ACTIONS[] = {
    {"tab_sort", "Go to Sorting", "tab switch", ""},
    {"tab_grid", "Go to Grid", "tab switch pathfinding", ""},
    {"tab_graph", "Go to Graph", "tab switch", ""},
    {"tab_structures", "Go to Data structures", "tab switch", ""},
    {"play", "Play or pause", "start stop run", "Space"},
    {"restart", "Restart", "start beginning first rewind", "Home"},
    {"end", "Jump to the end", "finish last skip", "End"},
    {"random", "New random input", "shuffle seed generate", "R"},
    {"view_animation", "Animation view", "steps single", ""},
    {"view_race", "Race view", "compare side by side", ""},
    {"view_benchmark", "Benchmark view", "compare measure chart plot", ""},
    {"undo", "Undo", "back", "Ctrl+Z"},
    {"redo", "Redo", "again", "Ctrl+Y"},
    {"theme_dark", "Dark theme", "appearance night mode colours colors", ""},
    {"theme_light", "Light theme", "appearance day mode colours colors", ""},
    {"palette_safe", "Colour-blind safe palette", "colorblind colors accessibility", ""},
    {"palette_standard", "Standard palette", "colours colors", ""},
    {"motion_off", "Reduce motion", "reduced animation accessibility off", ""},
    {"motion_on", "Full motion", "animation reduce on", ""},
    {"focus_on", "Focus mode", "full screen fullscreen hide panels zen", "Z"},
    {"focus_off", "Leave focus mode", "full screen fullscreen show panels zen exit", "Z"},
    {"fold", "Collapse all sections", "fold cards close", ""},
    {"unfold", "Expand all sections", "unfold cards open", ""},
    {"link", "Copy link to this view", "share url address", "", App::Web},
    {"help", "Keyboard shortcuts", "keys help hotkeys", "?"},
    {"tour", "Show the tour", "introduction guide tutorial walkthrough", ""},
    {"about", "About and view settings", "version help preferences options text size", "F1", App::Desktop},
    {"about", "View settings", "preferences options text size status bar", "", App::Web},
};

bool applies(std::string_view id, const Context& c) {
	bool views = c.tab == "sort" || c.tab == "grid";
	bool run = c.view != "benchmark";
	if (id.starts_with("tab_")) {
		return id.substr(4) != c.tab;
	}
	if (id.starts_with("view_")) {
		return views && id.substr(5) != c.view && (id != "view_benchmark" || c.tab == "sort");
	}
	if (id == "restart" || id == "end" || id == "random") {
		return run;
	}
	if (id == "undo" || id == "redo") {
		return id == "undo" ? c.canUndo : c.canRedo;
	}
	if (id.starts_with("theme_")) {
		return (id == "theme_dark") != c.dark;
	}
	if (id.starts_with("palette_")) {
		return (id == "palette_standard") != c.standardPalette;
	}
	if (id.starts_with("motion_")) {
		return (id == "motion_off") != c.reducedMotion;
	}
	if (id.starts_with("focus_")) {
		return (id == "focus_on") != c.focus;
	}
	if (id == "fold" || id == "unfold") {
		return !c.focus; // the panels are hidden
	}
	return true;
}

std::string_view tabName(std::string_view tab) {
	const auto* found = std::ranges::find(TABS, tab, &Tab::id);
	return found == std::end(TABS) ? "" : found->name;
}

std::string aliasesOf(std::string_view family, std::string_view id) {
	std::string words;
	for (const Alias& a : ALIASES) {
		if (a.of == family || a.of == id) {
			words += words.empty() ? "" : " ";
			words += a.words;
		}
	}
	return words;
}

Entry algorithm(std::string_view tab, std::string_view id, std::string_view name, std::string_view family,
                std::string_view description) {
	return {.id = std::format("{}/{}", tab, id),
	        .kind = Kind::Algorithm,
	        .tab = std::string(tab),
	        .name = std::string(name),
	        .detail = std::format("{} \u00B7 {}", tabName(tab), family),
	        .aliases = aliasesOf(family, id),
	        .text = std::string(description),
	        .key = {}};
}

// The algorithms of a tab from its registry, as its combo box lists them
void addAlgorithms(std::vector<Entry>& out, std::string_view tab) {
	auto add = [&](const auto& registry) {
		for (const auto& a : registry) {
			out.push_back(algorithm(tab, a.id, a.name, a.family, a.description));
		}
	};
	if (tab == "sort") {
		add(sortAlgorithms());
	} else if (tab == "grid") {
		add(gridAlgorithms());
	} else if (tab == "graph") {
		for (const PathAlgorithm& a : pathAlgorithms()) {
			if (!a.gridOnly) {
				out.push_back(algorithm(tab, a.id, a.name, PATH_FAMILY, a.description));
			}
		}
		add(graphAlgorithms());
	} else {
		add(dataStructures());
	}
}

// Letters without accents for U+00C0 to U+017F ('.': none)
constexpr std::string_view BASE_LETTERS = "aaaaaaaceeeeiiiidnooooo.ouuuuytsaaaaaaaceeeeiiiidnooooo.ouuuuyty"
                                          "aaaaaaccccccccddddeeeeeeeeeegggggggghhhhiiiiiiiiiiiijjkkklllllll"
                                          "lllnnnnnnnnnoooooooorrrrrrssssssssttttttuuuuuuuuuuuuwwyyyzzzzzzs";
static_assert(BASE_LETTERS.size() == 192);

// A text ready to be searched: the folded letters without the gaps, where each came from and which start
// a word
struct Folded {
	std::string letters;
	std::vector<Mark> from;
	std::vector<bool> starts;

	bool startsAt(std::size_t i) const { return i >= starts.size() || starts[i]; }
};

Folded folded(std::string_view text) {
	Folded out;
	bool gap = true;
	for (std::size_t i = 0; i < text.size();) {
		auto lead = static_cast<unsigned char>(text[i]);
		std::size_t length = lead < 0x80 ? 1 : lead < 0xE0 ? 2 : lead < 0xF0 ? 3 : 4;
		char letter = '.';
		if (length == 1) {
			bool upper = lead >= 'A' && lead <= 'Z';
			bool kept = (lead >= 'a' && lead <= 'z') || (lead >= '0' && lead <= '9') || lead == '*';
			letter = upper ? static_cast<char>(lead - 'A' + 'a') : kept ? static_cast<char>(lead) : '.';
		} else if (length == 2 && i + 1 < text.size()) {
			unsigned code = ((lead & 0x1FU) << 6U) | (static_cast<unsigned char>(text[i + 1]) & 0x3FU);
			if (code >= 0xC0 && code - 0xC0 < BASE_LETTERS.size()) {
				letter = BASE_LETTERS[code - 0xC0];
			}
		}
		if (letter != '.') {
			out.letters += letter;
			out.from.push_back({i, length});
			out.starts.push_back(gap);
		}
		gap = letter == '.';
		i += length;
	}
	return out;
}

// The words of a query. "star" alone belongs to the word before it: "theta star" is "Theta*".
std::vector<std::string> words(std::string_view query) {
	Folded all = folded(query);
	std::vector<std::string> out;
	for (std::size_t i = 0; i < all.letters.size(); i++) {
		if (all.starts[i]) {
			out.emplace_back();
		}
		out.back() += all.letters[i];
	}
	for (std::size_t i = 1; i < out.size();) {
		if (out[i] == "star") {
			out[i - 1] += out[i];
			out.erase(out.begin() + static_cast<std::ptrdiff_t>(i));
		} else {
			i++;
		}
	}
	return out;
}

// How a word fits a field, worst first
enum class Fit { None, Inside, Start, Word };
struct Found {
	Fit fit = Fit::None;
	std::size_t at = 0;
};

// The best place of a word in a text. Words of the text count as joined, so "quicksort" is found in
// "Quick sort".
Found findWord(const Folded& text, std::string_view word) {
	Found best;
	for (std::size_t at = text.letters.find(word); at != std::string::npos;
	     at = text.letters.find(word, at + 1)) {
		Fit fit = !text.startsAt(at) ? Fit::Inside : text.startsAt(at + word.size()) ? Fit::Word : Fit::Start;
		if (fit > best.fit) {
			best = {fit, at};
		}
	}
	return best;
}

// The letters of a word in order in a text, the first at the start of a word (empty: they are not there)
std::vector<std::size_t> inOrder(const Folded& text, std::string_view word) {
	for (std::size_t start = 0; start < text.letters.size(); start++) {
		if (!text.starts[start] || text.letters[start] != word[0]) {
			continue;
		}
		std::vector<std::size_t> at{start};
		for (std::size_t i = start + 1; i < text.letters.size() && at.size() < word.size(); i++) {
			if (text.letters[i] == word[at.size()]) {
				at.push_back(i);
			}
		}
		if (at.size() == word.size()) {
			return at;
		}
	}
	return {};
}

// Scores of one word, by where it was found
constexpr int NAME_WORD = 90;
constexpr int NAME_START = 80;
constexpr int NAME_INSIDE = 60;
constexpr int NAME_FIRST = 5;  // more when the name starts with it
constexpr int ALIAS_WORD = 92; // "bfs" is Breadth-first search before Bidirectional BFS
constexpr int ALIAS_START = 65;
constexpr int FAMILY = 50;
constexpr int TAB = 40;
constexpr int TEXT = 20;
constexpr int IN_ORDER = 10;
constexpr int WHOLE_NAME = 50;  // more when the query is the whole name
constexpr int CURRENT_TAB = 60; // more for the algorithms of the tab shown now
// Shorter words are not looked for in descriptions
constexpr std::size_t TEXT_LETTERS = 4;

struct WordMatch {
	int score = 0;
	std::vector<std::size_t> name, detail; // matched letters
};

std::vector<std::size_t> run(std::size_t at, std::size_t length) {
	std::vector<std::size_t> out;
	out.reserve(length);
	for (std::size_t i = 0; i < length; i++) {
		out.push_back(at + i);
	}
	return out;
}

WordMatch matchName(const Folded& name, std::string_view word) {
	Found found = findWord(name, word);
	if (found.fit == Fit::None || (found.fit == Fit::Inside && word.size() < 2)) {
		return {};
	}
	int score = found.fit == Fit::Word ? NAME_WORD : found.fit == Fit::Start ? NAME_START : NAME_INSIDE;
	return {score + (found.at == 0 ? NAME_FIRST : 0), run(found.at, word.size()), {}};
}

// The source ranges of matched letters, neighbours joined
std::vector<Mark> marks(const Folded& text, std::vector<std::size_t> letters) {
	std::ranges::sort(letters);
	std::vector<Mark> out;
	for (std::size_t letter : letters) {
		const Mark& from = text.from[letter];
		if (!out.empty() && out.back().at + out.back().length >= from.at) {
			out.back().length = std::max(out.back().length, from.at + from.length - out.back().at);
		} else {
			out.push_back(from);
		}
	}
	return out;
}

} // namespace

std::string fold(std::string_view text) {
	std::string out;
	const Folded all = folded(text);
	for (std::size_t i = 0; i < all.letters.size(); i++) {
		out += i > 0 && all.starts[i] ? " " : "";
		out += all.letters[i];
	}
	return out;
}

std::vector<Entry> entries(const Context& context) {
	std::vector<Entry> out;
	addAlgorithms(out, context.tab);
	for (const Tab& tab : TABS) {
		if (tab.id != context.tab) {
			addAlgorithms(out, tab.id);
		}
	}
	for (std::size_t i = 0; i < std::size(ALL_MAZES); i++) {
		out.push_back({.id = std::format("maze/{}", i),
		               .kind = Kind::Maze,
		               .tab = "grid",
		               .name = std::string(mazeName(ALL_MAZES[i])),
		               .detail = "Grid \u00B7 Maze generator",
		               .aliases = "labyrinth",
		               .text = {},
		               .key = {}});
	}
	for (std::size_t i = 0; i < std::size(ALL_PRESETS); i++) {
		out.push_back({.id = std::format("preset/{}", i),
		               .kind = Kind::Preset,
		               .tab = "graph",
		               .name = std::string(presetName(ALL_PRESETS[i])),
		               .detail = "Graph \u00B7 Preset",
		               .aliases = "example generate",
		               .text = {},
		               .key = {}});
	}
	for (const Action& a : ACTIONS) {
		if ((a.app == App::Both || a.app == context.app) && applies(a.id, context)) {
			out.push_back({.id = std::format("action/{}", a.id),
			               .kind = Kind::Action,
			               .tab = {},
			               .name = std::string(a.name),
			               .detail = "Action",
			               .aliases = std::string(a.aliases),
			               .text = {},
			               .key = a.key});
		}
	}
	return out;
}

Result match(const Entry& entry, std::string_view query) {
	Result result;
	const std::vector<std::string> wanted = words(query);
	if (wanted.empty()) {
		return result;
	}
	const Folded name = folded(entry.name);
	const Folded detail = folded(entry.detail);
	const Folded aliases = folded(entry.aliases);
	const Folded text = folded(entry.text);
	const std::size_t tabLetters = folded(tabName(entry.tab)).letters.size();
	std::vector<std::size_t> nameLetters;
	std::vector<std::size_t> detailLetters;
	int worst = 1000;
	int sum = 0;
	std::string joined;
	for (const std::string& word : wanted) {
		WordMatch best = matchName(name, word);
		if (word.ends_with("star")) {
			// "dstar" for "D*"
			std::string star = word.substr(0, word.size() - 4) + "*";
			if (WordMatch other = matchName(name, star); other.score > best.score) {
				best = std::move(other);
				joined += star;
			} else {
				joined += word;
			}
		} else {
			joined += word;
		}
		// The letters found in the name stay marked
		auto consider = [&](int score) { best.score = std::max(best.score, score); };
		Fit alias = findWord(aliases, word).fit;
		consider(alias == Fit::Word ? ALIAS_WORD : alias == Fit::Start ? ALIAS_START : 0);
		if (Found found = findWord(detail, word); found.fit >= Fit::Start && best.name.empty()) {
			consider(found.at >= tabLetters ? FAMILY : TAB);
			best.detail = run(found.at, word.size()); // also when an alias counts more
		}
		if (word.size() >= TEXT_LETTERS && findWord(text, word).fit >= Fit::Start) {
			consider(TEXT);
		}
		if (best.score == 0 && word.size() >= 2) {
			if (std::vector<std::size_t> letters = inOrder(name, word); !letters.empty()) {
				best = {IN_ORDER, std::move(letters), {}};
			}
		}
		if (best.score == 0) {
			return result;
		}
		worst = std::min(worst, best.score);
		sum += best.score;
		std::ranges::copy(best.name, std::back_inserter(nameLetters));
		std::ranges::copy(best.detail, std::back_inserter(detailLetters));
	}
	result.score =
	    10 * worst + sum / static_cast<int>(wanted.size()) + (joined == name.letters ? WHOLE_NAME : 0);
	result.name = marks(name, std::move(nameLetters));
	result.detail = marks(detail, std::move(detailLetters));
	return result;
}

std::vector<Result> find(std::span<const Entry> entries, std::string_view query,
                         std::span<const std::string> recent, std::string_view tab) {
	std::vector<Result> out;
	if (words(query).empty()) {
		for (const std::string& id : recent) {
			auto found = std::ranges::find(entries, id, &Entry::id);
			if (found != entries.end()) {
				out.push_back({.entry = static_cast<std::size_t>(found - entries.begin()),
				               .score = 0,
				               .name = {},
				               .detail = {},
				               .heading = out.empty() ? "Recent" : ""});
			}
		}
		std::size_t recents = out.size();
		for (std::size_t i = 0; i < entries.size(); i++) {
			if (entries[i].kind == Kind::Algorithm && entries[i].tab == tab &&
			    std::ranges::find(recent, entries[i].id) == recent.end()) {
				out.push_back({.entry = i,
				               .score = 0,
				               .name = {},
				               .detail = {},
				               .heading = out.size() == recents ? tabName(tab) : ""});
			}
		}
		return out;
	}
	for (std::size_t i = 0; i < entries.size(); i++) {
		if (Result result = match(entries[i], query); result.score > 0) {
			result.entry = i;
			bool here = entries[i].kind == Kind::Algorithm && entries[i].tab == tab;
			result.score += here ? CURRENT_TAB : 0;
			out.push_back(std::move(result));
		}
	}
	std::ranges::stable_sort(out, std::ranges::greater{}, &Result::score);
	return out;
}

std::vector<std::string> loadRecent(const Settings& settings) {
	std::vector<std::string> out;
	std::string text = settings.getString("search.recent", "");
	std::string_view rest = text;
	while (!rest.empty() && out.size() < MAX_RECENT) {
		std::string_view id = rest.substr(0, rest.find(','));
		rest.remove_prefix(std::min(rest.size(), id.size() + 1));
		if (!id.empty() && std::ranges::find(out, id) == out.end()) {
			out.emplace_back(id);
		}
	}
	return out;
}

void saveRecent(std::span<const std::string> recent, Settings& settings) {
	std::string text;
	for (const std::string& id : recent) {
		text += text.empty() ? "" : ",";
		text += id;
	}
	settings.set("search.recent", text);
}

void remember(std::vector<std::string>& recent, std::string_view id) {
	std::erase(recent, id);
	recent.emplace(recent.begin(), id);
	recent.resize(std::min(recent.size(), MAX_RECENT));
}

int move(int selected, int step, int count) {
	if (count <= 0) {
		return 0;
	}
	if (step == 1 || step == -1) {
		return (selected + step + count) % count;
	}
	return std::clamp(selected + step, 0, count - 1);
}

std::string listing() {
	std::string text;
	for (const Alias& a : ALIASES) {
		text += std::format("{}|{}\n", a.of, a.words);
	}
	for (const Action& a : ACTIONS) {
		std::string_view app = a.app == App::Both ? "both" : a.app == App::Web ? "web" : "desktop";
		text += std::format("{}|{}|{}|{}|{}\n", a.id, a.name, a.aliases, a.key, app);
	}
	return text;
}

std::uint32_t listingHash() {
	std::uint32_t hash = 0x811C9DC5U;
	for (char c : listing()) {
		hash = (hash ^ static_cast<unsigned char>(c)) * 0x01000193U;
	}
	return hash;
}

} // namespace search
