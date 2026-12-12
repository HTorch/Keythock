#pragma once
#include <windows.h>

namespace keythock {
// Keep the Windows 8 build target. WM_DPICHANGED was introduced in Windows 8.1.
constexpr UINT dpi_changed = 0x02e0;
int monitor_dpi(HMONITOR monitor);
int window_dpi(HWND window);
void set_initial_size(HWND window, int width, int height);
void set_minimum_size(HWND window, MINMAXINFO& info, int width, int height);
void apply_dpi_bounds(HWND window, const RECT& suggested);
}
