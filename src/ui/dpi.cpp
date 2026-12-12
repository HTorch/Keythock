#include "ui/dpi.hpp"
#include <algorithm>

namespace keythock {
namespace {
RECT work_area(HMONITOR monitor) {
    MONITORINFO info{sizeof(info)};
    if (!GetMonitorInfoW(monitor, &info))
        SystemParametersInfoW(SPI_GETWORKAREA, 0, &info.rcWork, 0);
    return info.rcWork;
}
}

int monitor_dpi(HMONITOR monitor) {
    // On Windows 8.1 a monitor still has an effective DPI, but GetDpiForWindow
    // is unavailable. Do not make SHCore a load-time dependency on Windows 8.
    using GetMonitorDpi = HRESULT(WINAPI*)(HMONITOR, int, UINT*, UINT*);
    static const auto query = []() -> GetMonitorDpi {
        const auto library = LoadLibraryExW(L"shcore.dll", nullptr, LOAD_LIBRARY_SEARCH_SYSTEM32);
        if(!library)return nullptr;
        return reinterpret_cast<GetMonitorDpi>(reinterpret_cast<void*>(GetProcAddress(library,"GetDpiForMonitor")));
    }();
    UINT x=0,y=0;
    if (monitor && query && SUCCEEDED(query(monitor,0,&x,&y)) && x) return static_cast<int>(x);
    const auto dc = GetDC(nullptr);
    const int dpi = dc ? GetDeviceCaps(dc, LOGPIXELSX) : 96;
    if (dc) ReleaseDC(nullptr, dc);
    return dpi > 0 ? dpi : 96;
}

int window_dpi(HWND window) {
    // GetDpiForWindow is available on Windows 10 1607 and newer.
    using GetDpi = UINT(WINAPI*)(HWND);
    static const auto get_dpi = reinterpret_cast<GetDpi>(
        reinterpret_cast<void*>(GetProcAddress(GetModuleHandleW(L"user32.dll"), "GetDpiForWindow")));
    if (get_dpi && window) {
        if (const auto dpi = get_dpi(window)) return static_cast<int>(dpi);
    }
    return monitor_dpi(MonitorFromWindow(window,MONITOR_DEFAULTTONEAREST));
}

void apply_dpi_bounds(HWND window, const RECT& suggested) {
    const auto area = work_area(MonitorFromRect(&suggested, MONITOR_DEFAULTTONEAREST));
    const LONG width = std::min(suggested.right - suggested.left, area.right - area.left);
    const LONG height = std::min(suggested.bottom - suggested.top, area.bottom - area.top);
    if (width <= 0 || height <= 0) return;
    SetWindowPos(window, nullptr, std::clamp(suggested.left, area.left, area.right - width),
        std::clamp(suggested.top, area.top, area.bottom - height), width, height, SWP_NOZORDER | SWP_NOACTIVATE);
}

void set_initial_size(HWND window, int width, int height) {
    RECT bounds{};
    if (!GetWindowRect(window, &bounds)) return;
    const int dpi = window_dpi(window);
    bounds.right = bounds.left + MulDiv(width, dpi, 96);
    bounds.bottom = bounds.top + MulDiv(height, dpi, 96);
    apply_dpi_bounds(window, bounds);
}

void set_minimum_size(HWND window, MINMAXINFO& info, int width, int height) {
    const int dpi = window_dpi(window);
    const auto area = work_area(MonitorFromWindow(window, MONITOR_DEFAULTTONEAREST));
    info.ptMinTrackSize.x = std::min<LONG>(MulDiv(width, dpi, 96), area.right - area.left);
    info.ptMinTrackSize.y = std::min<LONG>(MulDiv(height, dpi, 96), area.bottom - area.top);
}
}
