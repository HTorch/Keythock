#include "ui/dpi.hpp"
#include "ui/themed_controls.hpp"

#include <iostream>
#include <stdexcept>

namespace {
using namespace keythock;
void require(bool success, const char* message) {
    if (!success) throw std::runtime_error(message);
}

// Exercise the actual controls without a visible window or a running Keythock instance.
struct Fixture {
    VisualTheme theme;
    ControlColors colors;
    HWND window = CreateWindowExW(0, L"STATIC", L"", WS_POPUP, 0, 0, 360, 320,
        nullptr, nullptr, GetModuleHandleW(nullptr), nullptr);
    HDC dc = CreateCompatibleDC(nullptr);
    HBITMAP pixels = CreateBitmap(320, 120, 1, 32, nullptr);
    HGDIOBJ previous = SelectObject(dc, pixels);

    ~Fixture() {
        if (window) DestroyWindow(window);
        SelectObject(dc, previous);
        DeleteObject(pixels);
        DeleteDC(dc);
    }

    HWND add(const wchar_t* cls, DWORD style, const wchar_t* text = L"") const {
        auto child = CreateWindowExW(0, cls, text, WS_CHILD | WS_VISIBLE | style,
            0, 0, 240, 32, window, nullptr, GetModuleHandleW(nullptr), nullptr);
        require(child != nullptr, "create child control");
        return child;
    }
    void paint(HWND control) const {
        PatBlt(dc, 0, 0, 320, 120, WHITENESS);
        SendMessageW(control, WM_PRINTCLIENT, reinterpret_cast<WPARAM>(dc), PRF_CLIENT);
    }
    bool contains(COLORREF color) const {
        for (int y = 0; y < 32; ++y)
            for (int x = 0; x < 240; ++x)
                if (GetPixel(dc,x,y) == color) return true;
        return false;
    }
};

void verify_controls() {
    Fixture f;
    require(f.window && f.dc && f.pixels && f.previous, "create test surface");
    const auto button=f.add(L"BUTTON",BS_PUSHBUTTON,L"Apply");
    const auto checkbox=f.add(L"BUTTON",BS_AUTOCHECKBOX,L"Enabled");
    const auto radio=f.add(L"BUTTON",BS_AUTORADIOBUTTON,L"Press");
    const auto combo=f.add(L"COMBOBOX",CBS_DROPDOWNLIST|WS_VSCROLL);
    const auto slider=f.add(TRACKBAR_CLASSW,TBS_NOTICKS);
    const auto edit=f.add(L"EDIT",ES_AUTOHSCROLL);
    const auto tree=f.add(WC_TREEVIEWW,TVS_HASBUTTONS);
    const auto list=f.add(WC_LISTVIEWW,LVS_REPORT);
    SendMessageW(combo,CB_ADDSTRING,0,reinterpret_cast<LPARAM>(L"ANSI"));
    SendMessageW(combo,CB_ADDSTRING,0,reinterpret_cast<LPARAM>(L"ISO"));
    SendMessageW(combo,CB_SETCURSEL,1,0);
    SendMessageW(slider,TBM_SETRANGE,FALSE,MAKELPARAM(0,100));
    SendMessageW(slider,TBM_SETPOS,TRUE,65);

    f.theme.custom_controls=true;
    f.theme.control_background=RGB(11,22,33);
    f.theme.control_border=RGB(66,72,88);
    f.theme.control_active=RGB(111,121,131);
    f.theme.selection=RGB(33,166,200);
    f.colors.apply(f.window,f.theme);
    require(TreeView_GetBkColor(tree)==f.theme.control_background, "tree background");
    require(ListView_GetTextColor(list)==f.theme.control_foreground, "list text");
    require(f.colors.color(WM_CTLCOLOREDIT,f.dc,edit,f.theme)!=nullptr &&
        GetBkColor(f.dc)==f.theme.control_background, "edit color");
    SendMessageW(button,BM_SETSTATE,TRUE,0);
    f.paint(button);
    require(GetPixel(f.dc,5,5)==f.theme.control_active, "pressed button");
    SendMessageW(button,BM_SETSTATE,FALSE,0);
    EnableWindow(button,FALSE);
    f.paint(button);
    require(GetPixel(f.dc,5,5)==f.theme.control_background, "disabled button");
    f.paint(combo);
    require(GetPixel(f.dc,0,0)==f.theme.control_border, "combo border");
    for(const auto control : {checkbox,radio}) {
        SendMessageW(control,BM_SETCHECK,BST_CHECKED,0);
        f.paint(control);
        require(f.contains(f.theme.selection),"check / radio mark");
    }
    f.paint(slider);
    require(f.contains(f.theme.selection),"slider progress");
    f.theme.control_background=RGB(100,90,80);
    f.colors.apply(f.window,f.theme);
    f.paint(button);
    require(GetPixel(f.dc,5,5)==f.theme.control_background, "live palette update");
    f.theme=VisualTheme{};
    f.colors.apply(f.window,f.theme);
    require(TreeView_GetBkColor(tree)==GetSysColor(COLOR_WINDOW), "native tree reset");
    require(ListView_GetBkColor(list)==GetSysColor(COLOR_WINDOW), "native list reset");
    require(!f.colors.color(WM_CTLCOLOREDIT,f.dc,edit,f.theme),"native edit reset");
    require(SendMessageW(checkbox,BM_GETCHECK,0,0)==BST_CHECKED &&
        SendMessageW(combo,CB_GETCURSEL,0,0)==1 &&
        SendMessageW(slider,TBM_GETPOS,0,0)==65,"control state survives appearance changes");
}

BOOL CALLBACK check_monitor(HMONITOR monitor,HDC,LPRECT bounds,LPARAM data) {
    const auto window=reinterpret_cast<HWND>(data);
    if(!SetWindowPos(window,nullptr,bounds->left,bounds->top,200,150,SWP_NOACTIVATE|SWP_NOZORDER))
        return FALSE;
    const int dpi=monitor_dpi(monitor);
    std::cout << "Monitor " << dpi << " DPI, window " << window_dpi(window) << " DPI\n";
    if(window_dpi(window)!=dpi)return FALSE;
    MINMAXINFO info{};
    set_minimum_size(window,info,140,100);
    return info.ptMinTrackSize.x==MulDiv(140,dpi,96) && info.ptMinTrackSize.y==MulDiv(100,dpi,96);
}
}

int main() {
    INITCOMMONCONTROLSEX controls{sizeof(controls),ICC_WIN95_CLASSES|ICC_BAR_CLASSES};
    if(!InitCommonControlsEx(&controls))return 1;
    try {
        verify_controls();
        Fixture fixture;
        require(EnumDisplayMonitors(nullptr,nullptr,check_monitor,reinterpret_cast<LPARAM>(fixture.window))!=FALSE,
            "per-monitor DPI and minimum size");
        return 0;
    } catch(const std::exception& error) {
        std::cerr << error.what() << "\n";
        return 2;
    }
}
