#pragma once

#include <filesystem>
#include <memory>
#include <optional>
#include <string>
#include <string_view>
#include <vector>

// The system's "open a file" dialog: the common dialog on Windows, osascript on macOS, zenity or kdialog
// on Linux when one is installed. It runs beside the window's loop (a thread of its own), so the window
// keeps drawing while the dialog stays open.
namespace file_dialog {

struct Request {
	std::string title;                   // "Open an edge list"
	std::string kind;                    // what the filter is called: "Edge lists"
	std::vector<std::string> extensions; // without the dot: {"txt", "csv"}
};

// Whether this system has a dialog (looked up once); without one, callers leave their button out
bool available();
// The window the dialog belongs to (Windows: its HWND; not used elsewhere)
void setOwner(void* window);
// Whether any dialog is open now: only one at a time
bool busy();

// One button's dialog: open() starts it, take() gives the chosen file once, on a later frame
class Dialog {
public:
	// Does nothing while a dialog is open or when there is none
	void open(Request request);
	// The file chosen since the last call; nothing while the dialog is open or when it was cancelled
	std::optional<std::filesystem::path> take();

private:
	struct Result;
	std::shared_ptr<Result> result_;
};

// Paths and the interface's UTF-8 text (path::string() and path(std::string) use the code page on Windows)
std::filesystem::path pathFromUtf8(std::string_view text);
std::string pathToUtf8(const std::filesystem::path& path);

} // namespace file_dialog
