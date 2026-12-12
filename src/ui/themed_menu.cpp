#include "ui/themed_controls.hpp"
#include "ui/dpi.hpp"
#include <oleacc.h>
#include <algorithm>
#include <deque>
#include <string>

namespace keythock {
namespace {
// Windows continues to own menu tracking, keyboard navigation and submenus.
// MSAA clients can read each item's name even when its pixels are owner-drawn.
struct MenuLabel {
    MSAAMENUINFO accessible{};
    std::wstring text;
};

struct Popup {
    HWND owner;
    HMENU menu;
    const VisualTheme& theme;
    int dpi;
    HFONT font = nullptr;
    HBRUSH surface = nullptr;
    HBRUSH selection = nullptr;
    std::deque<MenuLabel> labels;

    int px(int value) const { return MulDiv(value,dpi,96); }

    void style(HMENU popup) {
        MENUINFO info{sizeof(info)};
        info.fMask=MIM_BACKGROUND;
        info.hbrBack=surface;
        SetMenuInfo(popup,&info);
        const int count=GetMenuItemCount(popup);
        for (int i=0;i<count;++i) {
            wchar_t text[512]{};
            MENUITEMINFOW item{sizeof(item)};
            item.fMask=MIIM_FTYPE|MIIM_SUBMENU|MIIM_STRING;
            item.dwTypeData=text;
            item.cch=ARRAYSIZE(text);
            if(!GetMenuItemInfoW(popup,i,TRUE,&item))continue;
            if(item.hSubMenu)style(item.hSubMenu);
            if(item.fType&MFT_SEPARATOR)continue;
            auto& label=labels.emplace_back();
            label.text=text;
            label.accessible={MSAA_MENU_SIG,static_cast<DWORD>(label.text.size()),label.text.data()};
            item.fMask=MIIM_FTYPE|MIIM_DATA;
            item.fType|=MFT_OWNERDRAW;
            item.dwItemData=reinterpret_cast<ULONG_PTR>(&label.accessible);
            SetMenuItemInfoW(popup,i,TRUE,&item);
        }
    }

    const MenuLabel* find(ULONG_PTR data) const {
        for(const auto& label:labels)
            if(data==reinterpret_cast<ULONG_PTR>(&label.accessible))return &label;
        return nullptr;
    }

    static LRESULT CALLBACK proc(HWND window,UINT message,WPARAM w,LPARAM l,UINT_PTR id,DWORD_PTR data) {
        const auto& popup=*reinterpret_cast<const Popup*>(data);
        if(message==WM_MEASUREITEM && !w && l) {
            auto& item=*reinterpret_cast<MEASUREITEMSTRUCT*>(l);
            const auto* label=popup.find(item.itemData);
            if(item.CtlType==ODT_MENU && label) {
                const auto dc=GetDC(window);
                const auto previous=SelectObject(dc,popup.font);
                SIZE extent{};
                GetTextExtentPoint32W(dc,label->text.c_str(),static_cast<int>(label->text.size()),&extent);
                SelectObject(dc,previous);
                ReleaseDC(window,dc);
                item.itemWidth=extent.cx+popup.px(40);
                item.itemHeight=std::max<int>(extent.cy+popup.px(8),popup.px(28));
                return TRUE;
            }
        } else if(message==WM_DRAWITEM && !w && l) {
            const auto& item=*reinterpret_cast<const DRAWITEMSTRUCT*>(l);
            const auto* label=popup.find(item.itemData);
            if(item.CtlType==ODT_MENU && label) {
                const auto& theme=popup.theme;
                const bool selected=(item.itemState&ODS_SELECTED)!=0;
                const auto dc=item.hDC;
                const int saved=SaveDC(dc);
                FillRect(dc,&item.rcItem,selected?popup.selection:popup.surface);
                SelectObject(dc,popup.font);
                SetBkMode(dc,TRANSPARENT);
                SetTextColor(dc,selected?theme.selection_foreground:theme.control_foreground);
                RECT text=item.rcItem;
                text.left+=popup.px(28);
                DrawTextW(dc,label->text.c_str(),-1,&text,DT_LEFT|DT_VCENTER|DT_SINGLELINE|DT_NOPREFIX);
                if(item.itemState&ODS_CHECKED) {
                    RECT check=item.rcItem;
                    check.right=text.left;
                    DrawTextW(dc,L"\u2713",1,&check,DT_CENTER|DT_VCENTER|DT_SINGLELINE);
                }
                RestoreDC(dc,saved);
                return TRUE;
            }
        } else if(message==WM_NCDESTROY)RemoveWindowSubclass(window,proc,id);
        return DefSubclassProc(window,message,w,l);
    }

    ~Popup() {
        if(font)RemoveWindowSubclass(owner,proc,reinterpret_cast<UINT_PTR>(this));
        DestroyMenu(menu);
        if(font)DeleteObject(font);
        if(surface)DeleteObject(surface);
        if(selection)DeleteObject(selection);
    }
};
}

UINT track_tray_menu(HWND owner,HMENU menu,POINT point,const VisualTheme& theme) {
    Popup popup{owner,menu,theme,monitor_dpi(MonitorFromPoint(point,MONITOR_DEFAULTTONEAREST))};
    if(theme.custom_controls) {
        popup.font=CreateFontW(-popup.px(16),0,0,0,FW_NORMAL,FALSE,FALSE,FALSE,DEFAULT_CHARSET,
            OUT_DEFAULT_PRECIS,CLIP_DEFAULT_PRECIS,CLEARTYPE_QUALITY,DEFAULT_PITCH,theme.font.c_str());
        popup.surface=CreateSolidBrush(theme.control_background);
        popup.selection=CreateSolidBrush(theme.selection);
        if(popup.font && popup.surface && popup.selection &&
            SetWindowSubclass(owner,Popup::proc,reinterpret_cast<UINT_PTR>(&popup),reinterpret_cast<DWORD_PTR>(&popup)))
            popup.style(menu);
    }
    return TrackPopupMenu(menu,TPM_RETURNCMD|TPM_RIGHTBUTTON,point.x,point.y,0,owner,nullptr);
}
}
