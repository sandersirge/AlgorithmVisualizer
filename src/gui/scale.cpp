#include "gui/scale.hpp"

#include <algorithm>
#include <cmath>
#include <cstdlib>

#if defined(_WIN32)
#ifndef NOMINMAX
#define NOMINMAX
#endif
#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#include <windows.h>
#endif

namespace scale {
namespace {

float current = 1.f;

float rounded(float value) {
	if (!(value > 0.f)) {
		return 1.f;
	}
	return std::clamp(std::round(value * 4.f) / 4.f, MIN, MAX);
}

#if !defined(_WIN32) && !defined(__APPLE__)
float environmentNumber(const char* name) {
	const char* text = std::getenv(name);
	if (!text || !*text) {
		return 0.f;
	}
	char* end = nullptr;
	float value = std::strtof(text, &end);
	return end != text && value > 0.f ? value : 0.f;
}
#endif

} // namespace

float factor() {
	return current;
}

void setFactor(float factor) {
	current = std::clamp(factor, MIN, MAX);
}

float detect([[maybe_unused]] sf::WindowHandle window) {
#if defined(_WIN32)
	// SFML makes the process per-monitor DPI aware, so this is the DPI of the window's monitor.
	// GetDpiForWindow needs Windows 10 1607; older systems use the screen's DPI.
	using GetDpiForWindowFunction = UINT(WINAPI*)(HWND);
	static const auto getDpiForWindow = reinterpret_cast<GetDpiForWindowFunction>(
	    reinterpret_cast<void*>(GetProcAddress(GetModuleHandleW(L"user32.dll"), "GetDpiForWindow")));
	UINT dpi = 0;
	if (getDpiForWindow && window) {
		dpi = getDpiForWindow(window);
	}
	if (dpi == 0) {
		HDC screen = GetDC(nullptr);
		dpi = static_cast<UINT>(GetDeviceCaps(screen, LOGPIXELSX));
		ReleaseDC(nullptr, screen);
	}
	return rounded(static_cast<float>(dpi) / 96.f);
#elif defined(__APPLE__)
	return 1.f;
#else
	float gdk = environmentNumber("GDK_SCALE");
	float gdkDpi = environmentNumber("GDK_DPI_SCALE");
	if (gdk > 0.f || gdkDpi > 0.f) {
		return rounded((gdk > 0.f ? gdk : 1.f) * (gdkDpi > 0.f ? gdkDpi : 1.f));
	}
	float qt = environmentNumber("QT_SCALE_FACTOR");
	return rounded(qt > 0.f ? qt : 1.f);
#endif
}

} // namespace scale
