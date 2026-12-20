#pragma once

#include "gui/toolbar.hpp"

#include <cstddef>
#include <cstdint>
#include <span>
#include <string>
#include <string_view>
#include <vector>

class Settings;

// The search palette (Ctrl+K): what can be found (every registered algorithm, the maze generators, the
// graph presets and the app's actions), how a query matches and ranks it, and the recently chosen
// algorithms. No window or ImGui here, so gui_logic_test checks it; the web app has the same tables and
// rules in web/src/app/shared/search.ts (search.spec.ts mirrors the tests).
namespace search {

enum class Kind { Algorithm, Maze, Preset, Action };

struct Entry {
	// "sort/quick", "grid/astar", "maze/3", "preset/0", "action/focus"
	std::string id;
	Kind kind = Kind::Action;
	std::string tab;      // "sort", "grid", "graph", "structures"; empty: an action
	std::string name;     // "A*"
	std::string detail;   // the tab's name and the family: "Grid · Informed (heuristic)"
	std::string aliases;  // other words it is found by: "mst"
	std::string text;     // its description, searched last
	std::string_view key; // the shortcut that does the same
	// The part after the '/'
	std::string_view key_id() const { return std::string_view(id).substr(id.find('/') + 1); }
};

// The app's state that decides which actions make sense now
struct Context {
	std::string_view tab = "sort";
	std::string_view view = "animation"; // or "race", "benchmark"
	bool dark = true;
	bool standardPalette = true;
	bool reducedMotion = false;
	bool focus = false;
	bool canUndo = false;
	bool canRedo = false;
	toolbar::App app = toolbar::App::Desktop;
};

// Every entry: the algorithms of the current tab, then those of the other tabs, the maze generators, the
// graph presets and the actions that apply
std::vector<Entry> entries(const Context& context);

// A run of letters to highlight: where it starts and how long it is (bytes)
struct Mark {
	std::size_t at = 0;
	std::size_t length = 0;
	bool operator==(const Mark&) const = default;
};
struct Result {
	std::size_t entry = 0; // index into the entries
	int score = 0;
	std::vector<Mark> name; // the matched letters of the name and of the detail line
	std::vector<Mark> detail;
	std::string_view heading = {}; // above this result (an empty query lists in groups)
};

// Text as it is compared: lower case, without accents, only letters, digits and '*'. Everything else
// separates words.
std::string fold(std::string_view text);

// How well an entry matches a query, 0 = not. Every word of the query must match somewhere: the name
// (a word, the start of one, inside one), an alias, the family, the tab, the description, or the letters
// of the name in order. The worst word counts most. "star" at the end of a word, or as a word of its own,
// also means "*".
Result match(const Entry& entry, std::string_view query);

// The results for a query, best first (equal scores keep the order of the entries); the current tab's
// algorithms go before equally good ones of other tabs. An empty query: the recently chosen algorithms,
// then the current tab's.
std::vector<Result> find(std::span<const Entry> entries, std::string_view query,
                         std::span<const std::string> recent, std::string_view tab);

// The recently chosen algorithms, newest first (setting search.recent: "grid/astar,sort/quick")
inline constexpr std::size_t MAX_RECENT = 5;
std::vector<std::string> loadRecent(const Settings& settings);
void saveRecent(std::span<const std::string> recent, Settings& settings);
void remember(std::vector<std::string>& recent, std::string_view id);

// The list's keys: the selection after moving by `step` (one line wraps around, a page stops at the ends)
int move(int selected, int step, int count);

// The alias and action tables as text, and its FNV-1a hash: the same as the web app's
std::string listing();
std::uint32_t listingHash();

} // namespace search
