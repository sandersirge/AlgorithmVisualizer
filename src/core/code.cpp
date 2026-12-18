// The code view's snippets: parsing the markers and the syntax colours (web/src/app/core/code.ts does
// the same, line for line)
#include "core/code.hpp"

#include <algorithm>
#include <array>
#include <cctype>
#include <ranges>

namespace {

constexpr std::array<std::string_view, 35> KEYWORDS = {
    "False", "None",   "True", "and",   "as",     "assert",   "break", "class", "continue",
    "def",   "del",    "elif", "else",  "except", "finally",  "for",   "from",  "global",
    "if",    "import", "in",   "is",    "lambda", "nonlocal", "not",   "or",    "pass",
    "raise", "return", "try",  "while", "with",   "yield",    "async", "await"};
constexpr std::array<std::string_view, 28> BUILTINS = {
    "abs",  "all",  "any",    "dict", "enumerate", "float", "frozenset", "int",   "isinstance", "iter",
    "len",  "list", "map",    "max",  "min",       "next",  "print",     "range", "reversed",   "round",
    "self", "set",  "sorted", "str",  "sum",       "super", "tuple",     "zip"};

bool identChar(char c) {
	return std::isalnum(static_cast<unsigned char>(c)) || c == '_';
}

// The marker at the end of a line: "  # @3" or "  # @2,3". Returns the line without it and fills
// `lines` (1-based numbers as written, made 0-based), or returns the line unchanged.
std::string_view stripMarker(std::string_view line, std::vector<int>& lines) {
	std::size_t at = line.rfind("# @");
	if (at == std::string_view::npos) {
		return line;
	}
	std::string_view rest = line.substr(at + 3);
	while (!rest.empty() && rest.back() == ' ') {
		rest.remove_suffix(1);
	}
	std::vector<int> numbers;
	int value = -1;
	for (char c : rest) {
		if (std::isdigit(static_cast<unsigned char>(c))) {
			value = (value < 0 ? 0 : value * 10) + (c - '0');
		} else if (c == ',' && value >= 0) {
			numbers.push_back(value);
			value = -1;
		} else {
			return line; // not a marker
		}
	}
	if (value < 0) {
		return line;
	}
	numbers.push_back(value);
	for (int n : numbers) {
		lines.push_back(n - 1);
	}
	std::string_view text = line.substr(0, at);
	while (!text.empty() && text.back() == ' ') {
		text.remove_suffix(1);
	}
	return text;
}

// Colours one line. `quote` is the triple quote of a string still open from an earlier line ("" =
// none); it is updated for the next line.
std::vector<CodeSpan> colour(std::string_view line, std::string& quote) {
	std::vector<CodeSpan> spans;
	int n = static_cast<int>(line.size());
	int i = 0;
	auto add = [&](int begin, int end, CodeToken kind) { spans.push_back({begin, end, kind}); };
	if (!quote.empty()) {
		std::size_t close = line.find(quote);
		int end = close == std::string_view::npos ? n : static_cast<int>(close + quote.size());
		add(0, end, CodeToken::String);
		if (close != std::string_view::npos) {
			quote.clear();
		}
		i = end;
	}
	while (i < n) {
		char c = line[static_cast<std::size_t>(i)];
		if (c == '#') {
			add(i, n, CodeToken::Comment);
			break;
		}
		if (c == '"' || c == '\'') {
			std::string triple(3, c);
			if (line.substr(static_cast<std::size_t>(i), 3) == triple) {
				std::size_t close = line.find(triple, static_cast<std::size_t>(i) + 3);
				int end = close == std::string_view::npos ? n : static_cast<int>(close + 3);
				if (close == std::string_view::npos) {
					quote = triple;
				}
				add(i, end, CodeToken::String);
				i = end;
				continue;
			}
			int j = i + 1;
			while (j < n && line[static_cast<std::size_t>(j)] != c) {
				j += line[static_cast<std::size_t>(j)] == '\\' ? 2 : 1;
			}
			int end = std::min(j + 1, n);
			add(i, end, CodeToken::String);
			i = end;
			continue;
		}
		if (identChar(c)) {
			int j = i;
			while (j < n && identChar(line[static_cast<std::size_t>(j)])) {
				j++;
			}
			std::string_view word = line.substr(static_cast<std::size_t>(i), static_cast<std::size_t>(j - i));
			if (std::isdigit(static_cast<unsigned char>(c))) {
				add(i, j, CodeToken::Number);
			} else if (std::ranges::find(KEYWORDS, word) != KEYWORDS.end()) {
				add(i, j, CodeToken::Keyword);
			} else if (std::ranges::find(BUILTINS, word) != BUILTINS.end()) {
				add(i, j, CodeToken::Builtin);
			}
			i = j;
			continue;
		}
		i++;
	}
	return spans;
}

} // namespace

CodeSnippet parseCodeSnippet(std::string_view name, std::string_view text) {
	CodeSnippet snippet;
	snippet.name = std::string(name);
	snippet.ids.push_back(snippet.name);
	std::string quote;
	bool first = true;
	for (auto part : std::views::split(text, '\n')) {
		std::string_view line(part.begin(), part.end());
		if (!line.empty() && line.back() == '\r') {
			line.remove_suffix(1);
		}
		if (first && line.starts_with("# also:")) {
			std::string_view ids = line.substr(7);
			for (auto id : std::views::split(ids, ' ')) {
				if (!id.empty()) {
					snippet.ids.emplace_back(id.begin(), id.end());
				}
			}
			first = false;
			continue;
		}
		first = false;
		CodeLine code;
		code.text = std::string(stripMarker(line, code.pseudocode));
		code.spans = colour(code.text, quote);
		snippet.lines.push_back(std::move(code));
	}
	// The text ends with a newline: no empty last line
	while (!snippet.lines.empty() && snippet.lines.back().text.empty()) {
		snippet.lines.pop_back();
	}
	return snippet;
}

std::span<const CodeSnippet> codeSnippets() {
	static const std::vector<CodeSnippet> all = [] {
		std::vector<CodeSnippet> parsed;
		for (const RawCodeSnippet& raw : rawCodeSnippets()) {
			parsed.push_back(parseCodeSnippet(raw.name, raw.text));
		}
		return parsed;
	}();
	return all;
}

const CodeSnippet* findCode(std::string_view algorithmId) {
	for (const CodeSnippet& snippet : codeSnippets()) {
		if (std::ranges::find(snippet.ids, algorithmId) != snippet.ids.end()) {
			return &snippet;
		}
	}
	return nullptr;
}

std::vector<int> codeLinesFor(const CodeSnippet& snippet, int pseudocodeLine) {
	std::vector<int> result;
	for (int i = 0; i < static_cast<int>(snippet.lines.size()); i++) {
		const std::vector<int>& lines = snippet.lines[static_cast<std::size_t>(i)].pseudocode;
		if (std::ranges::find(lines, pseudocodeLine) != lines.end()) {
			result.push_back(i);
		}
	}
	return result;
}
