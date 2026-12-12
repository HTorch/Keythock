#include "ui/settings_panel.hpp"
#include "ui/localization.hpp"
#include "ui/dpi.hpp"
#include "platform/startup.hpp"
#include <commctrl.h>
#include <commdlg.h>
#include <shellapi.h>
#include <uxtheme.h>
#include <vsstyle.h>
#include <algorithm>
#include <array>
#include <cmath>
#include <string>

namespace keythock {
namespace {
constexpr wchar_t settings_title[]=L"Keythock by HTorch · Always free · If you paid, ask for a refund";
enum{key_volume=201,mouse_volume,enable_key,enable_mouse,autostart,follow_system,delay_ms,repeat_hz,handoff,edit_skin,default_skin,open_assets,repeat_functions,repeat_shortcuts,boost,mute,reset_volume,language_id,active_skin_id,random_volume,repeat_enabled,exit_on_close,silent_startup};
bool checked(HWND h){return SendMessageW(h,BM_GETCHECK,0,0)==BST_CHECKED;}
constexpr int project_link=240, retry_save_id=241, choose_theme_id=242, reset_theme_id=243, choose_pack_id=244;
constexpr wchar_t save_error_message[]=L"Settings not saved. Check folder permissions, then retry.";
constexpr wchar_t project_url[]=L"https://github.com/HTorch/Keythock";
int value(HWND h){return static_cast<int>(SendMessageW(h,TBM_GETPOS,0,0));}
void check(HWND h,bool b){SendMessageW(h,BM_SETCHECK,b?BST_CHECKED:BST_UNCHECKED,0);}
}
void SettingsPanel::show(){
    if(window_){sync();ShowWindow(window_,IsIconic(window_)?SW_RESTORE:SW_SHOW);SetForegroundWindow(window_);return;}
    INITCOMMONCONTROLSEX cc{sizeof(cc),ICC_BAR_CLASSES};InitCommonControlsEx(&cc);
    WNDCLASSW wc{};wc.hInstance=GetModuleHandleW(nullptr);wc.lpfnWndProc=proc;wc.hCursor=LoadCursorW(nullptr,IDC_ARROW);wc.hbrBackground=reinterpret_cast<HBRUSH>(COLOR_WINDOW+1);wc.lpszClassName=L"Keythock.Settings";RegisterClassW(&wc);
    // A visible, unowned window has its own entry in the Windows task switcher.
    window_=CreateWindowExW(WS_EX_APPWINDOW,wc.lpszClassName,tr(settings_title),WS_OVERLAPPEDWINDOW|WS_CLIPCHILDREN,CW_USEDEFAULT,CW_USEDEFAULT,680,824,nullptr,nullptr,wc.hInstance,this);
    if(window_){
        set_initial_size(window_,680,824);
        ShowWindow(window_,SW_SHOWNORMAL);
        SetForegroundWindow(window_);
        UpdateWindow(window_);
    }
}
LRESULT CALLBACK SettingsPanel::proc(HWND h,UINT m,WPARAM w,LPARAM l){
    auto* p=reinterpret_cast<SettingsPanel*>(GetWindowLongPtrW(h,GWLP_USERDATA));if(m==WM_NCCREATE){p=static_cast<SettingsPanel*>(reinterpret_cast<CREATESTRUCTW*>(l)->lpCreateParams);p->window_=h;SetWindowLongPtrW(h,GWLP_USERDATA,reinterpret_cast<LONG_PTR>(p));}
    if(!p)return DefWindowProcW(h,m,w,l);try{return p->handle(m,w,l);}catch(const std::exception&){MessageBoxW(h,tr(L"Could not apply the setting."),L"Keythock",MB_ICONERROR);return 0;}
}
bool SettingsPanel::translate(MSG& message) const {
    // Route only Tab from this panel. Leave Space, combo-box keys, and
    // input messages on their ordinary dispatch paths.
    return window_ && IsWindowVisible(window_) &&
        (message.hwnd==window_ || IsChild(window_,message.hwnd)) &&
        message.message==WM_KEYDOWN && message.wParam==VK_TAB &&
        GetKeyState(VK_CONTROL)>=0 && IsDialogMessageW(window_,&message);
}
void SettingsPanel::set_save_error(bool failed, std::filesystem::path path) {
    const bool visibility_changed=save_failed_!=failed;
    save_failed_=failed;
    failed_save_path_=std::move(path);
    if(!window_||!save_error_)return;
    if(!failed && (GetFocus()==save_retry_ || GetFocus()==save_path_))
        SetFocus(mute_);
    SetWindowTextW(save_path_,failed_save_path_.c_str());
    for(auto control:{save_error_,save_path_,save_retry_})
        ShowWindow(control,failed?SW_SHOWNA:SW_HIDE);
    if(visibility_changed)layout();
}
void SettingsPanel::build(){
    items_.clear();auto add=[&](const wchar_t* cls,const wchar_t* title,DWORD style,int x,int y,int w,int h,int id=0){auto child=CreateWindowExW(0,cls,tr(title),WS_CHILD|WS_VISIBLE|style,x,y,w,h,window_,reinterpret_cast<HMENU>(static_cast<INT_PTR>(id)),GetModuleHandleW(nullptr),nullptr);items_.push_back({child,{x,y,x+w,y+h},title});return child;};
    auto slider=[&](int x,int y,int id,int low,int high){auto h=add(TRACKBAR_CLASSW,L"",TBS_AUTOTICKS|WS_TABSTOP,x,y,375,40,id);SendMessageW(h,TBM_SETRANGEMIN,TRUE,low);SendMessageW(h,TBM_SETRANGEMAX,TRUE,high);SendMessageW(h,TBM_SETTICFREQ,(high-low)/10+1,0);return h;};
    mute_=add(L"BUTTON",L"Mute All",BS_AUTOCHECKBOX|WS_TABSTOP,20,12,150,28,mute);
    boost_=add(L"BUTTON",L"Volume Boost (200%)",BS_AUTOCHECKBOX|WS_TABSTOP,180,12,240,28,boost);
    add(L"BUTTON",L"Reset Volume",BS_PUSHBUTTON|WS_TABSTOP,445,12,190,28,reset_volume);
    keyboard_enable_=add(L"BUTTON",L"Keyboard Sounds",BS_AUTOCHECKBOX|WS_TABSTOP,20,48,370,28,enable_key);
    boost_warning_=add(L"STATIC",L"May distort above 100%",SS_LEFT,400,42,250,36);
    keyboard_=slider(20,78,key_volume,0,100);keyboard_value_=add(L"STATIC",L"",SS_LEFT,410,84,95,28);
    mouse_enable_=add(L"BUTTON",L"Mouse Sounds",BS_AUTOCHECKBOX|WS_TABSTOP,20,122,370,28,enable_mouse);
    mouse_=slider(20,152,mouse_volume,0,100);mouse_value_=add(L"STATIC",L"",SS_LEFT,410,158,95,28);
    random_volume_=add(L"BUTTON",L"Random Volume (50–100% of set volume)",BS_AUTOCHECKBOX|WS_TABSTOP,20,196,620,28,random_volume);
    login_=add(L"BUTTON",L"Run at Startup",BS_AUTOCHECKBOX|WS_TABSTOP,20,225,575,28,autostart);
    startup_status_=add(L"STATIC",L"",SS_LEFT|SS_NOPREFIX,37,254,603,20);
    silent_startup_=add(L"BUTTON",L"Start silently next time",BS_AUTOCHECKBOX|WS_TABSTOP,20,276,620,28,silent_startup);
    repeat_enabled_=add(L"BUTTON",L"Repeat sounds while holding keys",BS_AUTOCHECKBOX|WS_TABSTOP,20,307,620,28,repeat_enabled);
    system_=add(L"BUTTON",L"Use Windows Repeat Settings",BS_AUTOCHECKBOX|WS_TABSTOP,20,346,580,28,follow_system);
    add(L"STATIC",L"Repeat Delay",SS_LEFT,20,386,150,26);delay_=slider(175,375,delay_ms,100,2000);delay_value_=add(L"STATIC",L"",SS_LEFT,560,386,90,26);
    add(L"STATIC",L"Repeat Rate",SS_LEFT,20,429,150,26);hz_=slider(175,418,repeat_hz,1,40);hz_value_=add(L"STATIC",L"",SS_LEFT,560,429,90,26);
    handoff_=add(L"BUTTON",L"Resume Other Held Keys",BS_AUTOCHECKBOX|WS_TABSTOP,20,467,600,28,handoff);
    functions_=add(L"BUTTON",L"Repeat Sounds for Special Keys (Esc, Tab, F1-F12, modifiers)",BS_AUTOCHECKBOX|WS_TABSTOP,20,501,620,28,repeat_functions);
    shortcuts_=add(L"BUTTON",L"Repeat Sounds for Shortcuts (Ctrl / Alt / Win)",BS_AUTOCHECKBOX|WS_TABSTOP,20,534,620,28,repeat_shortcuts);
    add(L"BUTTON",L"Sound Pack Editor",BS_PUSHBUTTON|WS_TABSTOP,20,577,195,34,edit_skin);add(L"BUTTON",L"Use Default Sounds",BS_PUSHBUTTON|WS_TABSTOP,225,577,195,34,default_skin);add(L"BUTTON",L"Open Sound Pack Folder",BS_PUSHBUTTON|WS_TABSTOP,430,577,210,34,open_assets);
    skin_=add(L"STATIC",L"",SS_LEFT|SS_ENDELLIPSIS|SS_NOPREFIX|SS_NOTIFY,20,624,398,30,active_skin_id);add(L"BUTTON",L"Choose Sound Pack",BS_PUSHBUTTON|WS_TABSTOP,427,624,213,30,choose_pack_id);auto languages=add(L"COMBOBOX",L"",CBS_DROPDOWNLIST|WS_VSCROLL|WS_TABSTOP,345,657,295,240,language_id);
    add(L"STATIC",L"Language",SS_LEFT,20,661,320,28);
    exit_on_close_=add(L"BUTTON",L"Exit Keythock when closing this window",BS_AUTOCHECKBOX|WS_TABSTOP,20,693,620,29,exit_on_close);
    add(L"BUTTON",project_url,BS_PUSHBUTTON|WS_TABSTOP,20,723,320,29,project_link);
    add(L"BUTTON",L"Choose Appearance",BS_PUSHBUTTON|WS_TABSTOP,20,754,190,30,choose_theme_id);
    add(L"BUTTON",L"Default Appearance",BS_PUSHBUTTON|WS_TABSTOP,220,754,220,30,reset_theme_id);
    theme_name_=add(L"STATIC",L"",SS_LEFT|SS_ENDELLIPSIS|SS_NOPREFIX,450,754,190,30);
    save_error_=add(L"STATIC",save_error_message,SS_LEFT,20,792,620,33);
    save_path_=add(L"EDIT",L"",WS_BORDER|ES_READONLY|ES_AUTOHSCROLL|WS_TABSTOP,20,826,455,30);
    save_retry_=add(L"BUTTON",L"Retry Save",BS_PUSHBUTTON|WS_TABSTOP,485,826,155,30,retry_save_id);
    int selected=0;
    const auto& options=ui_languages();
    for(std::size_t i=0;i<options.size();++i){
        const auto& option=options[i];
        SendMessageW(languages,CB_ADDSTRING,0,reinterpret_cast<LPARAM>(option.first.empty()?tr(L"Follow Windows"):option.second));
        if(settings_.language==option.first)selected=static_cast<int>(i);
    }
    SendMessageW(languages,CB_SETCURSEL,selected,0);
    set_save_error(save_failed_,failed_save_path_);
    refresh_theme();sync();layout();
}
void SettingsPanel::refresh_language(){
    if(!window_)return;
    SetWindowTextW(window_,tr(settings_title));
    for(const auto& item:items_)
        if(*item.caption)SetWindowTextW(item.h,tr(item.caption));
    const auto languages=GetDlgItem(window_,language_id);
    const auto selected=SendMessageW(languages,CB_GETCURSEL,0,0);
    SendMessageW(languages,CB_DELETESTRING,0,0);
    SendMessageW(languages,CB_INSERTSTRING,0,reinterpret_cast<LPARAM>(tr(L"Follow Windows")));
    SendMessageW(languages,CB_SETCURSEL,selected,0);
    update_values();
    sync_startup();
    layout();
}
void SettingsPanel::layout(){
    if(items_.empty())return;
    RECT r{};GetClientRect(window_,&r);
    const double sx=r.right/660.0,sy=r.bottom/(save_failed_?866.0:804.0);
    const int px=std::max(14,static_cast<int>(17*std::min(sx,sy)));
    HFONT next=CreateFontW(-px,0,0,0,FW_NORMAL,FALSE,FALSE,FALSE,DEFAULT_CHARSET,
        OUT_DEFAULT_PRECIS,CLIP_DEFAULT_PRECIS,CLEARTYPE_QUALITY,DEFAULT_PITCH,theme_.font.c_str());

    // Preserve the original grid when labels fit. Otherwise share spare row
    // width between localized buttons, without reducing the user's font size.
    // Native controls also need the extra room, with space for Windows chrome.
    struct Slot { int id, base, x=0, width=0; };
    using Row=std::array<Slot,3>;
    Row audio{{{mute,150},{boost,240},{reset_volume,190}}};
    Row sounds{{{edit_skin,195},{default_skin,195},{open_assets,210}}};
    const auto dc=next ? GetDC(window_) : nullptr;
    if(dc){
        const auto old=SelectObject(dc,next);
        const int dpi=window_dpi(window_);
        // Reserve native frame and checkmark space at the window's DPI.
        int native_check_pad=MulDiv(22,dpi,96),native_push_pad=MulDiv(10,dpi,96);
        if(!theme_.custom_controls){
            if(const auto native=OpenThemeData(window_,L"BUTTON")){
                SIZE glyph{};
                if(SUCCEEDED(GetThemePartSize(native,dc,BP_CHECKBOX,CBS_UNCHECKEDNORMAL,nullptr,TS_TRUE,&glyph)))
                    native_check_pad=std::max(native_check_pad,static_cast<int>(glyph.cx)+MulDiv(6,dpi,96));
                const RECT bounds{0,0,MulDiv(100,dpi,96),MulDiv(32,dpi,96)};
                RECT content{};
                if(SUCCEEDED(GetThemeBackgroundContentRect(native,dc,BP_PUSHBUTTON,PBS_NORMAL,&bounds,&content)))
                    native_push_pad=std::max(native_push_pad,static_cast<int>(content.left+bounds.right-content.right)+MulDiv(2,dpi,96));
                CloseThemeData(native);
            }
        }
        auto fit=[&](Row& target){
            Row row=target; // Do not publish a partial row if a label cannot be measured.
            const int span=static_cast<int>(620*sx);
            int spare=span;
            bool needs_room=false;
            for(auto& slot:row){
                const auto control=GetDlgItem(window_,slot.id);
                wchar_t label[512]{};
                const int length=GetWindowTextW(control,label,ARRAYSIZE(label));
                if(length<=0 || length>=static_cast<int>(ARRAYSIZE(label))-1)return;
                RECT extent{};
                if(!DrawTextW(dc,label,length,&extent,DT_CALCRECT|DT_SINGLELINE|DT_NOPREFIX))return;
                const bool check=slot.id==mute || slot.id==boost;
                const int pad=theme_.custom_controls
                    ? (check ? 2+MulDiv(16,dpi,96)+MulDiv(4,dpi,96) : 2*MulDiv(4,dpi,96))
                    : (check ? native_check_pad : native_push_pad);
                slot.width=extent.right+pad;
                needs_room|=slot.width>static_cast<int>(slot.base*sx);
                spare-=slot.width;
            }
            if(!needs_room || spare<6)return; // Keep ellipsis as the fallback for oversized DIY fonts.
            const int gap=std::min(static_cast<int>(8*sx),spare/3);
            spare-=2*gap;
            int x=static_cast<int>(20*sx);
            for(int i=0;i<3;++i){
                auto& slot=row[i];
                slot.x=x;
                slot.width+=spare/3+(i<spare%3 ? 1 : 0);
                x+=slot.width+gap;
            }
            target=row;
        };
        fit(audio);fit(sounds);
        SelectObject(dc,old);
        ReleaseDC(window_,dc);
    }
    for(auto& i:items_){
        int x=static_cast<int>(i.rect.left*sx),width=static_cast<int>((i.rect.right-i.rect.left)*sx);
        const int id=GetDlgCtrlID(i.h);
        for(const auto row:{&audio,&sounds})
            for(const auto& slot:*row)
                if(id==slot.id && slot.width){x=slot.x;width=slot.width;}
        MoveWindow(i.h,x,static_cast<int>(i.rect.top*sy),width,static_cast<int>((i.rect.bottom-i.rect.top)*sy),TRUE);
        SendMessageW(i.h,WM_SETFONT,reinterpret_cast<WPARAM>(next),TRUE);
    }
    if(font_)DeleteObject(font_);
    font_=next;
}
void SettingsPanel::update_values(){SetWindowTextW(keyboard_value_,(std::to_wstring(settings_.keyboard_volume)+L"%").c_str());SetWindowTextW(mouse_value_,(std::to_wstring(settings_.mouse_volume)+L"%").c_str());SetWindowTextW(delay_value_,(std::to_wstring(settings_.repeat_delay_ms)+L" ms").c_str());SetWindowTextW(hz_value_,(std::to_wstring(settings_.repeat_hz)+L" Hz").c_str());EnableWindow(delay_,!settings_.system_repeat);EnableWindow(hz_,!settings_.system_repeat);
    auto label=std::wstring(tr(L"Sound pack:"));
    if(label.back()!=L'：') label+=L' ';
    label+=skin_name_();
    SetWindowTextW(skin_,label.c_str());
    if(theme_name_){
        auto name=std::wstring(tr(L"Appearance:"))+L" "+theme_.name;
        SetWindowTextW(theme_name_,name.c_str());
    }
}
void SettingsPanel::refresh_theme(){
    if(!window_)return;
    if(theme_name_){
        auto name=std::wstring(tr(L"Appearance:"))+L" "+theme_.name;
        SetWindowTextW(theme_name_,name.c_str());
    }
    layout();
    colors_.apply(window_,theme_);
}
void SettingsPanel::sync_startup(){
    if(!login_||!startup_status_)return;
    const auto state=inspect_startup(HKEY_CURRENT_USER,executable_path());
    check(login_,state==StartupStatus::enabled);
    EnableWindow(login_,state==StartupStatus::enabled||state==StartupStatus::off||
        state==StartupStatus::missing_target);
    const wchar_t* hint=L"";
    switch(state){
    case StartupStatus::missing_target:hint=L"Old startup path is missing. Check the box to repair it.";break;
    case StartupStatus::other_copy:hint=L"Startup is set for another copy. Turn it off in that copy first.";break;
    case StartupStatus::disabled_by_windows:hint=L"Disabled in Windows Settings > Apps > Startup.";break;
    case StartupStatus::unknown_entry:hint=L"Unrecognized startup entry. Check Windows Startup apps.";break;
    case StartupStatus::unavailable:hint=L"Could not verify the Windows startup setting.";break;
    default:break;
    }
    SetWindowTextW(startup_status_,tr(hint));
}
void SettingsPanel::sync(){if(!window_||!keyboard_)return;check(keyboard_enable_,settings_.keyboard_enabled);check(mouse_enable_,settings_.mouse_enabled);sync_startup();check(system_,settings_.system_repeat);check(handoff_,settings_.oldest_held);check(functions_,settings_.repeat_functions);check(shortcuts_,settings_.repeat_shortcuts);check(boost_,settings_.sound_boost);check(mute_,settings_.mute_all);check(random_volume_,settings_.random_volume);check(repeat_enabled_,settings_.repeat_enabled);check(exit_on_close_,settings_.exit_on_close);check(silent_startup_,settings_.silent_startup);ShowWindow(boost_warning_,settings_.sound_boost?SW_SHOW:SW_HIDE);for(auto slider:{keyboard_,mouse_})if(SendMessageW(slider,TBM_GETRANGEMAX,0,0)!=settings_.volume_limit()){SendMessageW(slider,TBM_SETRANGEMAX,TRUE,settings_.volume_limit());SendMessageW(slider,TBM_SETTICFREQ,settings_.volume_limit()/10,0);}SendMessageW(keyboard_,TBM_SETPOS,TRUE,settings_.keyboard_volume);SendMessageW(mouse_,TBM_SETPOS,TRUE,settings_.mouse_volume);SendMessageW(delay_,TBM_SETPOS,TRUE,settings_.repeat_delay_ms);SendMessageW(hz_,TBM_SETPOS,TRUE,settings_.repeat_hz);update_values();}
void SettingsPanel::changed(){auto next=settings_;next.keyboard_enabled=checked(keyboard_enable_);next.mouse_enabled=checked(mouse_enable_);next.sound_boost=checked(boost_);next.mute_all=checked(mute_);next.random_volume=checked(random_volume_);next.repeat_enabled=checked(repeat_enabled_);next.exit_on_close=checked(exit_on_close_);next.silent_startup=checked(silent_startup_);next.system_repeat=checked(system_);next.oldest_held=checked(handoff_);next.repeat_functions=checked(functions_);next.repeat_shortcuts=checked(shortcuts_);next.keyboard_volume=value(keyboard_);next.mouse_volume=value(mouse_);next.clamp_volumes();next.repeat_delay_ms=value(delay_);next.repeat_hz=value(hz_);change_(next);update_values();}
LRESULT SettingsPanel::handle(UINT m,WPARAM w,LPARAM l){switch(m){
    case WM_CREATE:build();return 0;
    case WM_ERASEBKGND:
        if(colors_.background()){RECT rect{};GetClientRect(window_,&rect);FillRect(reinterpret_cast<HDC>(w),&rect,colors_.background());draw_visual_background(reinterpret_cast<HDC>(w),rect,theme_);return 1;}
        break;
    case WM_CTLCOLOREDIT:
    case WM_CTLCOLORLISTBOX:
    case WM_CTLCOLORSTATIC:
    case WM_CTLCOLORBTN:
        if (auto brush = colors_.color(m, reinterpret_cast<HDC>(w), reinterpret_cast<HWND>(l), theme_))
            return reinterpret_cast<LRESULT>(brush);
        break;
    case WM_SIZE:if(w!=SIZE_MINIMIZED)layout();return 0;
    case WM_ACTIVATE:if(LOWORD(w)!=WA_INACTIVE)sync_startup();break;
    case dpi_changed:
        apply_dpi_bounds(window_, *reinterpret_cast<const RECT*>(l));
        return 0;
    case WM_GETMINMAXINFO:
        set_minimum_size(window_, *reinterpret_cast<MINMAXINFO*>(l), 590, 632);
        return 0;
    case WM_HSCROLL:changed();return 0;
    case WM_COMMAND:
        if(LOWORD(w)==choose_pack_id && HIWORD(w)==BN_CLICKED){
            wchar_t path[32768]{};
            OPENFILENAMEW file{sizeof(file)};
            file.hwndOwner=window_;
            file.lpstrFilter=L"Sound packs (soundpack.json;skin.json)\0soundpack.json;skin.json\0\0";
            file.lpstrFile=path;
            file.nMaxFile=ARRAYSIZE(path);
            const auto initial=soundpacks_path();
            file.lpstrInitialDir=initial.c_str();
            file.Flags=OFN_FILEMUSTEXIST|OFN_PATHMUSTEXIST|OFN_NOCHANGEDIR;
            if(GetOpenFileNameW(&file)){
                try { choose_pack_(path); }
                catch(const std::exception&){MessageBoxW(window_,tr(L"Could not load the sound pack."),L"Keythock",MB_ICONERROR);}
            }
            return 0;
        }
        if(LOWORD(w)==choose_theme_id && HIWORD(w)==BN_CLICKED){
            wchar_t path[32768]{};
            OPENFILENAMEW file{sizeof(file)};
            file.hwndOwner=window_;
            file.lpstrFilter=L"Appearance themes (*.json)\0*.json\0\0";
            file.lpstrFile=path;
            file.nMaxFile=ARRAYSIZE(path);
            const auto initial=data_path()/L"assets"/L"themes";
            file.lpstrInitialDir=initial.c_str();
            file.Flags=OFN_FILEMUSTEXIST|OFN_PATHMUSTEXIST|OFN_NOCHANGEDIR;
            if(GetOpenFileNameW(&file)){
                try { auto next=settings_;next.visual_skin=path;change_(next); }
                catch(const std::exception&){MessageBoxW(window_,tr(L"Could not load the appearance theme."),L"Keythock",MB_ICONERROR);}
            }
            return 0;
        }
        if(LOWORD(w)==reset_theme_id && HIWORD(w)==BN_CLICKED){
            auto next=settings_;next.visual_skin.clear();change_(next);return 0;
        }
        if(LOWORD(w)==retry_save_id && HIWORD(w)==BN_CLICKED){retry_save_();return 0;}
        if(LOWORD(w)==project_link && HIWORD(w)==BN_CLICKED){
            ShellExecuteW(window_,L"open",project_url,nullptr,nullptr,SW_SHOWNORMAL);
            return 0;
        }
        if(LOWORD(w)==active_skin_id){if(HIWORD(w)==STN_DBLCLK)editor_();return 0;}
        if(LOWORD(w)==language_id){
            if(HIWORD(w)==CBN_SELCHANGE){
                const auto selected=SendMessageW(reinterpret_cast<HWND>(l),CB_GETCURSEL,0,0);
                if(selected>=0&&static_cast<std::size_t>(selected)<ui_languages().size()){
                    auto next=settings_;
                    next.language=ui_languages()[static_cast<std::size_t>(selected)].first;
                    change_(next);
                }
            }
            return 0;
        }
        if(HIWORD(w)==BN_CLICKED){switch(LOWORD(w)){case autostart:if(!set_startup(HKEY_CURRENT_USER,executable_path(),checked(login_)))MessageBoxW(window_,tr(L"Could not change the startup setting."),L"Keythock",MB_ICONERROR);sync_startup();break;case reset_volume:{auto next=settings_;next.keyboard_volume=next.mouse_volume=100;change_(next);sync();break;}case edit_skin:editor_();break;case default_skin:reset_();sync();break;case open_assets:{auto p=soundpacks_path();std::filesystem::create_directories(p);ShellExecuteW(window_,L"open",p.c_str(),nullptr,nullptr,SW_SHOWNORMAL);break;}default:changed();break;}}return 0;
    case WM_SYSCOMMAND:
        if((w&0xfff0)==SC_MINIMIZE){ShowWindow(window_,SW_HIDE);return 0;}
        break;
    case WM_CLOSE:
        if(settings_.exit_on_close)exit_();
        else ShowWindow(window_,SW_HIDE);
        return 0;
    case WM_NCDESTROY:{auto h=window_;window_=nullptr;save_error_=save_path_=save_retry_=nullptr;if(font_)DeleteObject(font_);font_=nullptr;theme_name_=nullptr;items_.clear();return DefWindowProcW(h,m,w,l);}
    }return DefWindowProcW(window_,m,w,l);
}
}
