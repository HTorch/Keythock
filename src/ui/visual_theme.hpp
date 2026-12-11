#pragma once
#include <windows.h>
#include <filesystem>
#include <string>
#include <memory>
#include <array>

namespace keythock {
struct VisualTheme {
    std::wstring name = L"Default";
    std::wstring font = L"Segoe UI";
    COLORREF background = RGB(255, 255, 255);
    COLORREF foreground = RGB(30, 40, 55);
    COLORREF key = RGB(237, 241, 246);
    std::array<COLORREF,3> layers{RGB(184,219,252),RGB(180,224,195),RGB(222,202,248)};
    std::array<COLORREF,3> brushes{RGB(128,189,247),RGB(129,202,159),RGB(194,158,235)};
    std::filesystem::path icon;
    std::shared_ptr<void> background_bitmap;
};

// An empty path selects the built-in appearance. Invalid themes throw before
// they can replace the currently active one.
VisualTheme load_visual_theme(const std::filesystem::path& manifest);
void draw_visual_background(HDC dc, const RECT& bounds, const VisualTheme& theme);
}
