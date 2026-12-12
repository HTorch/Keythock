#pragma once
#include "ui/visual_theme.hpp"
#include <commctrl.h>

namespace keythock {
class ControlColors {
public:
    ControlColors() = default;
    ControlColors(const ControlColors&) = delete;
    ControlColors& operator=(const ControlColors&) = delete;
    ~ControlColors();
    void apply(HWND parent, const VisualTheme& theme, HWND tooltip = nullptr);
    HBRUSH background() const { return background_; }
    HBRUSH color(UINT message, HDC dc, HWND control, const VisualTheme& theme) const;
private:
    HBRUSH background_ = nullptr;
    HBRUSH field_ = nullptr;
};

// Owns the popup (including its submenus) until the native menu loop returns.
UINT track_tray_menu(HWND owner, HMENU menu, POINT point, const VisualTheme& theme);
LRESULT draw_sound_item(NMLVCUSTOMDRAW& draw, const VisualTheme& theme);
}
