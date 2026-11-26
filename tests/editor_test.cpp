// Editor support without a window: undo/redo history, saved settings, typed numbers, and the
// equality of grids and graphs that the editors use to notice changes.
#include "check.hpp"
#include "core/edit_history.hpp"
#include "core/graph.hpp"
#include "core/grid.hpp"
#include "core/number_input.hpp"
#include "core/settings.hpp"

#include <filesystem>
#include <limits>
#include <string>
#include <vector>

using test::check;

namespace {

void testEditHistory() {
	EditHistory<int> history;
	int value = 1;
	check(!history.canUndo() && !history.canRedo(), "a new history has nothing to undo or redo");
	check(!history.undo(value) && value == 1, "undo without history changes nothing");

	history.record(value);
	value = 2;
	history.record(value);
	value = 3;
	check(history.undo(value) && value == 2, "undo goes back one change");
	check(history.undo(value) && value == 1, "undo goes back two changes");
	check(!history.undo(value) && value == 1, "no more undo at the start");
	check(history.redo(value) && value == 2, "redo repeats the first change");
	check(history.canRedo(), "the second change can still be redone");

	history.record(value);
	value = 10;
	check(!history.canRedo(), "a new change forgets what could be redone");
	check(history.undo(value) && value == 2, "undo of the new change");
	check(history.undo(value) && value == 1 && !history.canUndo(), "back at the start");

	EditHistory<int> limited(3);
	int x = 0;
	for (int i = 1; i <= 10; i++) {
		limited.record(x);
		x = i;
	}
	check(limited.undoCount() == 3, "the history keeps only the last changes");
	while (limited.undo(x)) {
	}
	check(x == 7, "the oldest kept snapshot is the value before the third last change");
}

void testSettings() {
	Settings s;
	s.set("sort.algorithm", "merge");
	s.setInt("sort.size", 42);
	s.setDouble("sort.speed", 12.5);
	s.setBool("view.numbers", false);
	s.set(" key with = sign ", "value\nwith newline");
	Settings back = Settings::parse(s.serialize());
	check(back == s, "settings survive serialize and parse");
	check(back.getString("sort.algorithm", "") == "merge", "string value");
	check(back.getInt("sort.size", 0, 0, 1000) == 42, "integer value");
	check(back.getDouble("sort.speed", 0, 0, 100) == 12.5, "decimal value");
	check(!back.getBool("view.numbers", true), "boolean value");
	check(back.getString("key with   sign", "") == "value with newline", "keys and values stay on one line");

	Settings parsed =
	    Settings::parse("# comment\n  a = 1 \r\nbroken line\n=nokey\nb=x\nc = 99999\nd = 1e400\n");
	check(parsed.getInt("a", 0, 0, 10) == 1, "spaces and CRLF around values are ignored");
	check(parsed.getInt("b", 7, 0, 10) == 7, "a value that is not a number gives the default");
	check(parsed.getInt("c", 7, 0, 10) == 10, "numbers are clamped to the allowed range");
	check(parsed.getInt("missing", 5, 0, 10) == 5, "a missing key gives the default");
	check(parsed.getDouble("d", 2.0, 0, 100) == 2.0, "an out-of-range decimal gives the default");
	check(parsed.getBool("b", true), "a value that is not a boolean gives the default");
	check(!parsed.get("broken line") && !parsed.get(""), "lines without a key are skipped");

	std::filesystem::path folder = std::filesystem::temp_directory_path() / "algoviz-settings-test";
	std::filesystem::remove_all(folder);
	std::filesystem::path file = folder / "nested" / "settings.ini";
	check(s.save(file), "settings are saved (creating the folders)");
	check(Settings::load(file) == s, "saved settings load back");
	s.setInt("sort.size", 7);
	check(s.save(file) && Settings::load(file).getInt("sort.size", 0, 0, 100) == 7, "saving again replaces");
	check(Settings::load(folder / "missing.ini").empty(), "a missing file gives empty settings");
	std::filesystem::remove_all(folder);
}

void testParseNumbers() {
	ParsedNumbers p = parseNumbers("42 7,19;3  25", 999);
	check(p.values == std::vector<int>{42, 7, 19, 3, 25} && !p.clamped && !p.negative, "separators");
	p = parseNumbers("-5 1000 12", 999);
	check(p.values == std::vector<int>{5, 999, 12} && p.clamped && p.negative, "minus and too large");
	p = parseNumbers("a - b 3-4", 999);
	check(p.values == std::vector<int>{3, 4} && p.negative, "a dash between numbers counts as a minus");
	p = parseNumbers("99999999999999999999999 1", 999);
	check(p.values == std::vector<int>{999, 1} && p.clamped, "very long digit runs do not overflow");
	check(parseNumbers("no numbers", 999).values.empty(), "text without digits");
	check(parseNumbers("", 999).values.empty(), "empty text");
}

void testEquality() {
	Grid a(10, 8);
	Grid b = a;
	check(a == b, "copied grids are equal");
	b.setWeight(b.index(1, 1), Grid::WALL);
	check(!(a == b), "a wall makes grids different");
	b.setWeight(b.index(1, 1), 1);
	check(a == b, "removing the wall makes them equal again");
	b.setDiagonal(!b.diagonal());
	check(!(a == b), "the diagonal setting counts");
	check(!(Grid(10, 8) == Grid(8, 10)), "the size counts");

	Graph g = makeGraph(GraphPreset::Random, 8, false, 3);
	Graph h = g;
	check(g == h, "copied graphs are equal");
	h.moveNode(0, 0.5f, 0.5f);
	check(!(g == h), "moving a node changes the graph");
	h = g;
	h.setWeight(0, h.edges()[0].weight + 1);
	check(!(g == h), "a weight changes the graph");
	h = g;
	h.setDirected(!h.directed());
	check(!(g == h), "the direction counts");
}

} // namespace

int main() {
	testEditHistory();
	testSettings();
	testParseNumbers();
	testEquality();
	return test::report("editor_test");
}
