#include "gui/file_dialog.hpp"

#include <algorithm>
#include <array>
#include <atomic>
#include <cstddef>
#include <format>
#include <system_error>
#include <thread>
#include <utility>

#ifdef _WIN32
#ifndef NOMINMAX
#define NOMINMAX
#endif
#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#include <windows.h>

#include <commdlg.h>
#include <objbase.h>
#else
#include <cerrno>
#include <cstdlib>
#include <fcntl.h>
#include <spawn.h>
#include <sys/wait.h>
#include <unistd.h>

extern char** environ; // NOLINT(readability-redundant-declaration): not in every system's unistd.h
#endif

namespace file_dialog {

std::filesystem::path pathFromUtf8(std::string_view text) {
	return {std::u8string(text.begin(), text.end())};
}

std::string pathToUtf8(const std::filesystem::path& path) {
	std::u8string text = path.u8string();
	return {text.begin(), text.end()};
}

// Written by the dialog's thread, read by the window's once done is set
struct Dialog::Result {
	std::atomic<bool> done = false;
	std::filesystem::path file; // empty: cancelled
};

namespace {

std::atomic<bool> dialogOpen = false;
void* owner = nullptr;

#ifdef _WIN32

// Shows the dialog and waits for it; an empty path when it was cancelled
std::filesystem::path ask(const Request& request) {
	std::wstring title = pathFromUtf8(request.title).wstring();
	// "Edge lists\0*.txt;*.csv\0All files\0*.*\0" (the string's own end is the second terminator)
	std::wstring filter = pathFromUtf8(request.kind).wstring();
	filter += L'\0';
	for (const std::string& extension : request.extensions) {
		filter += (filter.back() == L'\0' ? L"*." : L";*.") + pathFromUtf8(extension).wstring();
	}
	filter += L'\0';
	filter += L"All files";
	filter += L'\0';
	filter += L"*.*";
	filter += L'\0';
	std::vector<wchar_t> name(32'768, L'\0');
	OPENFILENAMEW dialog{};
	dialog.lStructSize = sizeof(dialog);
	dialog.hwndOwner = static_cast<HWND>(owner);
	dialog.lpstrFilter = filter.c_str();
	dialog.lpstrFile = name.data();
	dialog.nMaxFile = static_cast<DWORD>(name.size());
	dialog.lpstrTitle = title.c_str();
	// NOCHANGEDIR: the dialog must not move the program's working folder
	dialog.Flags = OFN_EXPLORER | OFN_FILEMUSTEXIST | OFN_PATHMUSTEXIST | OFN_HIDEREADONLY | OFN_NOCHANGEDIR;
	HRESULT com = CoInitializeEx(nullptr, COINIT_APARTMENTTHREADED | COINIT_DISABLE_OLE1DDE);
	bool chosen = GetOpenFileNameW(&dialog) != 0;
	if (SUCCEEDED(com)) {
		CoUninitialize();
	}
	return chosen ? std::filesystem::path(name.data()) : std::filesystem::path{};
}

bool findDialog() {
	return true;
}

#else

// Runs a program without a shell (the arguments go to it as they are) and returns what it printed;
// empty when it could not start or ended with an error (a cancelled dialog does)
std::string output(const std::vector<std::string>& command) {
	std::array<int, 2> ends{};
	if (pipe(ends.data()) != 0) {
		return {};
	}
	fcntl(ends[0], F_SETFD, FD_CLOEXEC);
	fcntl(ends[1], F_SETFD, FD_CLOEXEC); // dup2's copy stays open in the program
	std::vector<char*> arguments;
	arguments.reserve(command.size() + 1);
	for (const std::string& argument : command) {
		arguments.push_back(const_cast<char*>(argument.c_str())); // posix_spawn does not write to them
	}
	arguments.push_back(nullptr);
	posix_spawn_file_actions_t actions;
	posix_spawn_file_actions_init(&actions);
	posix_spawn_file_actions_adddup2(&actions, ends[1], STDOUT_FILENO);
	posix_spawn_file_actions_addopen(&actions, STDERR_FILENO, "/dev/null", O_WRONLY, 0);
	pid_t child = 0;
	int failed = posix_spawn(&child, arguments[0], &actions, nullptr, arguments.data(), environ);
	posix_spawn_file_actions_destroy(&actions);
	close(ends[1]);
	std::string text;
	std::array<char, 4096> buffer{};
	while (failed == 0) {
		ssize_t count = read(ends[0], buffer.data(), buffer.size());
		if (count > 0) {
			text.append(buffer.data(), static_cast<std::size_t>(count));
		} else if (count == 0 || errno != EINTR) {
			break;
		}
	}
	close(ends[0]);
	if (failed != 0) {
		return {};
	}
	int status = 0;
	while (waitpid(child, &status, 0) < 0) {
		if (errno != EINTR) {
			return {};
		}
	}
	if (!WIFEXITED(status) || WEXITSTATUS(status) != 0) {
		return {};
	}
	if (text.ends_with('\n')) {
		text.pop_back(); // the one the program adds; a file's name may end with its own
	}
	return text;
}

#ifdef __APPLE__

const std::string& program() {
	static const std::string FOUND =
	    access("/usr/bin/osascript", X_OK) == 0 ? "/usr/bin/osascript" : std::string{};
	return FOUND;
}

// The texts in a Request are the program's own, without quotes or backslashes to escape
std::vector<std::string> command(const Request& request) {
	std::string types;
	for (const std::string& extension : request.extensions) {
		types += std::format("{}\"{}\"", types.empty() ? "" : ", ", extension);
	}
	return {
	    program(), "-e",
	    std::format("POSIX path of (choose file with prompt \"{}\" of type {{{}}})", request.title, types)};
}

#else

// A program in the PATH's folders; empty when there is none
std::string findProgram(std::string_view name) {
	const char* variable = std::getenv("PATH");
	std::string_view folders = variable ? variable : "";
	while (!folders.empty()) {
		std::size_t end = std::min(folders.find(':'), folders.size());
		std::string file = std::format("{}/{}", folders.substr(0, end), name);
		folders.remove_prefix(std::min(end + 1, folders.size()));
		if (file.starts_with('/') && access(file.c_str(), X_OK) == 0) {
			return file;
		}
	}
	return {};
}

const std::string& program() {
	static const std::string FOUND = [] {
		std::string zenity = findProgram("zenity");
		return zenity.empty() ? findProgram("kdialog") : zenity;
	}();
	return FOUND;
}

std::vector<std::string> command(const Request& request) {
	std::string patterns;
	for (const std::string& extension : request.extensions) {
		patterns += std::format("{}*.{}", patterns.empty() ? "" : " ", extension);
	}
	if (program().ends_with("kdialog")) {
		return {program(),     "--title",
		        request.title, "--getopenfilename",
		        ".",           std::format("{} ({})\nAll files (*)", request.kind, patterns)};
	}
	return {program(), "--file-selection", "--title=" + request.title,
	        std::format("--file-filter={} | {}", request.kind, patterns), "--file-filter=All files | *"};
}

#endif

std::filesystem::path ask(const Request& request) {
	return {output(command(request))};
}

bool findDialog() {
	return !program().empty();
}

#endif

} // namespace

bool available() {
	static const bool FOUND = findDialog();
	return FOUND;
}

void setOwner(void* window) {
	owner = window;
}

bool busy() {
	return dialogOpen;
}

void Dialog::open(Request request) {
	if (!available() || dialogOpen.exchange(true)) {
		return;
	}
	auto result = std::make_shared<Result>();
	try {
		// Detached: the program may end while the dialog is open, and the thread only touches what it
		// shares with this object
		std::thread([result, request = std::move(request)] {
			result->file = ask(request);
			dialogOpen = false;
			result->done = true;
		}).detach();
	} catch (const std::system_error&) {
		dialogOpen = false; // no thread to be had: as if cancelled
		return;
	}
	result_ = std::move(result);
}

std::optional<std::filesystem::path> Dialog::take() {
	if (!result_ || !result_->done) {
		return std::nullopt;
	}
	std::filesystem::path file = std::move(result_->file);
	result_.reset();
	return file.empty() ? std::nullopt : std::optional(std::move(file));
}

} // namespace file_dialog
