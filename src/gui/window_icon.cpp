#include "gui/window_icon.hpp"

#include "gui/icon_data.hpp"

#include <SFML/Graphics/Image.hpp>

#if defined(_WIN32)
#ifndef NOMINMAX
#define NOMINMAX
#endif
#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#include <windows.h>
#endif

namespace {

[[maybe_unused]] void setFromPng(sf::WindowBase& window) {
	sf::Image image;
	if (image.loadFromMemory(icon::PNG, sizeof icon::PNG)) {
		window.setIcon(image.getSize(), image.getPixelsPtr());
	}
}

} // namespace

void setWindowIcon(sf::WindowBase& window) {
#if defined(_WIN32)
	// IDI_APP is defined in cmake/algoviz.rc.in
	HWND handle = window.getNativeHandle();
	HINSTANCE instance = GetModuleHandleW(nullptr);
	auto load = [instance](int width, int height) {
		return static_cast<HICON>(
		    LoadImageW(instance, L"IDI_APP", IMAGE_ICON, width, height, LR_DEFAULTCOLOR));
	};
	HICON bigIcon = load(GetSystemMetrics(SM_CXICON), GetSystemMetrics(SM_CYICON));
	HICON smallIcon = load(GetSystemMetrics(SM_CXSMICON), GetSystemMetrics(SM_CYSMICON));
	if (!bigIcon || !smallIcon) {
		setFromPng(window);
		return;
	}
	SendMessageW(handle, WM_SETICON, ICON_BIG, reinterpret_cast<LPARAM>(bigIcon));
	SendMessageW(handle, WM_SETICON, ICON_SMALL, reinterpret_cast<LPARAM>(smallIcon));
#elif defined(__APPLE__)
	(void)window;
#else
	setFromPng(window);
#endif
}
