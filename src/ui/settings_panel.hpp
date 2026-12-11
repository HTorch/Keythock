#pragma once
#include <windows.h>
#include <functional>
#include <vector>
#include "platform/settings.hpp"
#include "ui/visual_theme.hpp"

namespace keythock {
class SettingsPanel {
public:
    using Change=std::function<void(const Settings&)>;
    SettingsPanel(Settings& settings,Change change,std::function<void()> editor,std::function<void()> reset,
        std::function<std::wstring()> skin_name,std::function<void()> exit,
        std::function<void()> retry_save, VisualTheme& theme, std::function<void(const std::filesystem::path&)> choose_pack)
        :settings_(settings),change_(std::move(change)),editor_(std::move(editor)),reset_(std::move(reset)),
        skin_name_(std::move(skin_name)),exit_(std::move(exit)),retry_save_(std::move(retry_save)), theme_(theme), choose_pack_(std::move(choose_pack)){}
    ~SettingsPanel(){if(window_)DestroyWindow(window_);}
    void show();
    void sync();
    void refresh_language();
    void refresh_theme();
    void set_icon(HICON icon){if(window_){SendMessageW(window_,WM_SETICON,ICON_BIG,reinterpret_cast<LPARAM>(icon));SendMessageW(window_,WM_SETICON,ICON_SMALL,reinterpret_cast<LPARAM>(icon));}}
    bool translate(MSG& message) const;
    void set_save_error(bool failed, std::filesystem::path path = {});
private:
    HWND window_=nullptr,keyboard_=nullptr,mouse_=nullptr,keyboard_value_=nullptr,mouse_value_=nullptr,keyboard_enable_=nullptr,mouse_enable_=nullptr,login_=nullptr,system_=nullptr,delay_=nullptr,hz_=nullptr,delay_value_=nullptr,hz_value_=nullptr,handoff_=nullptr,skin_=nullptr;
    HWND functions_=nullptr,shortcuts_=nullptr;
    HWND startup_status_=nullptr;
    HWND boost_=nullptr,mute_=nullptr,boost_warning_=nullptr;
    HWND random_volume_=nullptr;
    HWND repeat_enabled_=nullptr,exit_on_close_=nullptr,silent_startup_=nullptr;
    HWND save_error_=nullptr,save_path_=nullptr,save_retry_=nullptr;
    bool save_failed_=false;
    std::filesystem::path failed_save_path_;
    HFONT font_=nullptr;
    HBRUSH theme_brush_=nullptr;
    HWND theme_name_=nullptr;
    struct Item {HWND h;RECT rect;const wchar_t* caption;};std::vector<Item> items_;
    Settings& settings_;Change change_;std::function<void()> editor_,reset_;
    std::function<std::wstring()> skin_name_;
    std::function<void()> exit_,retry_save_;
    VisualTheme& theme_;
    std::function<void(const std::filesystem::path&)> choose_pack_;
    static LRESULT CALLBACK proc(HWND,UINT,WPARAM,LPARAM);
    LRESULT handle(UINT,WPARAM,LPARAM);
    void build();void layout();void update_values();void changed();void sync_startup();
};
}
