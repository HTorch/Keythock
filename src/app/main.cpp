#include <windows.h>
#include "ui/localization.hpp"
#include "ui/visual_theme.hpp"
#include <shellapi.h>
#include <wtsapi32.h>
#include <chrono>
#include <algorithm>
#include <cstdint>
#include <filesystem>
#include <memory>
#include "input/raw_input.hpp"
#include "audio/xaudio_sink.hpp"
#include "ui/mapping_editor.hpp"
#include "ui/settings_panel.hpp"
#include "platform/settings.hpp"

namespace {
using namespace keythock;
constexpr UINT tray_message = WM_APP + 2;
constexpr UINT id_keyboard = 1, id_mouse = 2, id_exit = 3;
constexpr UINT id_editor = 4;
constexpr UINT id_settings=5, show_settings_message=WM_APP+3, settings_timer=99;
constexpr UINT id_mute=6, keyboard_preset=1000, mouse_preset=2000;
Time now() {
    return std::chrono::duration_cast<std::chrono::microseconds>(std::chrono::steady_clock::now().time_since_epoch()).count();
}
std::filesystem::path portable_path(const std::filesystem::path& path) {
    if(path.empty() || !path.is_absolute())return path;
    const auto relative=path.lexically_normal().lexically_relative(data_path().lexically_normal());
    if(relative.empty() || *relative.begin()==L"..")return path;
    return relative;
}
struct LoadedSoundPack {
    std::shared_ptr<const SoundBank> bank;
    std::filesystem::path manifest;
};
LoadedSoundPack initial_sound_pack(const Settings& settings) {
    if(!settings.sound_pack.empty()){
        try{
            const auto path=settings.sound_pack.is_absolute()?settings.sound_pack:data_path()/settings.sound_pack;
            return {std::make_shared<const SoundBank>(SoundBank::native_sound_pack(path)),path};
        }
        catch(const std::exception&){OutputDebugStringW(L"Keythock: selected skin unavailable; using fallback.\n");}
    }
    try{
        const auto preset=default_sound_pack_config();
        if(std::filesystem::is_regular_file(preset))
            return {std::make_shared<const SoundBank>(SoundBank::native_sound_pack(preset)),preset};
    }catch(const std::exception&){
        OutputDebugStringW(L"Keythock: packaged Hayyoth preset unavailable; using fallback.\n");
    }
    auto bank = SoundBank::builtin();
    wchar_t buffer[32768]{};
    auto length = GetEnvironmentVariableW(L"APPDATA", buffer, ARRAYSIZE(buffer));
    if (length && length < ARRAYSIZE(buffer)) {
        auto base = std::filesystem::path(buffer) / L"Mechvibes" / L"soundpacks";
        for (const auto& config : {
            base / L"keyboard" / L"mv-3a137eb4382f4c63bc782fb72d3af5d7" / L"config.json",
            base / L"mouse" / L"mv-8766755ac0114af6910846c956403ee4" / L"config.json"}) {
            try { if (std::filesystem::is_regular_file(config)) bank.import_mechvibes(config); }
            catch (const std::exception&) { OutputDebugStringW(L"Keythock: optional Mechvibes pack unavailable or invalid.\n"); }
        }
    }
    return {std::make_shared<const SoundBank>(std::move(bank)),{}};
}
struct App {
    XAudioSink sink;
    Arbiter core{sink};
    RawInputSource input{core,[this]{sink.stop_preview();}};
    Settings settings;
    VisualTheme visual_theme;
    HICON theme_icon=nullptr;
    LoadedSoundPack active_sound_pack;
    HWND window = nullptr;
    UINT taskbar_created = 0;
    bool suspended = false;
    NOTIFYICONDATAW icon{};
    std::unique_ptr<MappingEditor> editor;
    std::unique_ptr<SettingsPanel> panel;
    bool settings_save_failed=false;
    void persist(){
        try{
            save_settings(settings);
            settings_save_failed=false;
        }catch(const std::exception&){
            settings_save_failed=true;
            OutputDebugStringW(L"Keythock: could not save settings.\n");
        }
        if(panel){
            std::filesystem::path attempted;
            if(settings_save_failed)try{attempted=settings_path();}catch(const std::exception&){}
            panel->set_save_error(settings_save_failed,std::move(attempted));
        }
    }
    void schedule_save(){SetTimer(window,settings_timer,300,nullptr);}
    void configure_repeat(){
        Time delay=static_cast<Time>(settings.repeat_delay_ms)*1000, period=1000000/settings.repeat_hz;
        if(settings.system_repeat){UINT d=1,s=31;SystemParametersInfoW(SPI_GETKEYBOARDDELAY,0,&d,0);SystemParametersInfoW(SPI_GETKEYBOARDSPEED,0,&s,0);delay=250000*(1+std::min(d,3u));period=static_cast<Time>(1000000.0/(2.5+27.5*std::min(s,31u)/31.0));}
        input.reset();core.configure(delay,period,settings.oldest_held);
    }
    void apply(const Settings& next,bool force=false){
        bool timing=force||settings.system_repeat!=next.system_repeat||settings.repeat_delay_ms!=next.repeat_delay_ms||settings.repeat_hz!=next.repeat_hz||settings.oldest_held!=next.oldest_held;
        const bool language_changed=settings.language!=next.language;
        const bool visual_changed=settings.visual_skin!=next.visual_skin;
        HICON next_icon=nullptr;
        VisualTheme next_theme;
        if(visual_changed){
            const auto theme_path=next.visual_skin.empty()||next.visual_skin.is_absolute()
                ? next.visual_skin : data_path()/next.visual_skin;
            next_theme=load_visual_theme(theme_path);
            if(!next_theme.icon.empty()){
                next_icon=static_cast<HICON>(LoadImageW(nullptr,next_theme.icon.c_str(),IMAGE_ICON,0,0,LR_LOADFROMFILE|LR_DEFAULTSIZE));
                if(!next_icon)throw std::runtime_error("Could not load appearance icon");
            }
        }
        const bool startup_changed=settings.silent_startup!=next.silent_startup;
        settings=next; settings.visual_skin=portable_path(settings.visual_skin); settings.clamp_volumes();
        if(visual_changed){
            const auto old_icon=theme_icon;
            theme_icon=next_icon;
            visual_theme=std::move(next_theme);
            auto window_icon=theme_icon?theme_icon:LoadIconW(nullptr,IDI_APPLICATION);
            if(panel)panel->set_icon(window_icon);
            if(editor)editor->set_icon(window_icon);
            if(window){SendMessageW(window,WM_SETICON,ICON_BIG,reinterpret_cast<LPARAM>(window_icon));SendMessageW(window,WM_SETICON,ICON_SMALL,reinterpret_cast<LPARAM>(window_icon));}
            if(this->icon.hWnd){this->icon.hIcon=window_icon;this->icon.uFlags=NIF_ICON;Shell_NotifyIconW(NIM_MODIFY,&this->icon);}
            if(old_icon)DestroyIcon(old_icon);
        }
        if(language_changed){
            load_ui_language(settings.language);
            if(panel)panel->refresh_language();
            if(editor)editor->refresh_language();
        }
        if(language_changed||startup_changed||visual_changed)persist();
        core.randomize_volume(settings.random_volume);
        core.enable_repeat(settings.repeat_enabled);
        sink.set_volume(Group::keyboard,settings.mute_all?0.f:settings.keyboard_volume/100.f);sink.set_volume(Group::mouse,settings.mute_all?0.f:settings.mouse_volume/100.f);
        sink.set_preview_volume(settings.mute_all||settings.preview_muted?0.f:settings.preview_volume/100.f);
        if(settings.mute_all) sink.stop_preview();
        input.enable(Group::keyboard,settings.keyboard_enabled&&!settings.mute_all);input.enable(Group::mouse,settings.mouse_enabled&&!settings.mute_all);
        input.repeat_policy(settings.repeat_functions,settings.repeat_shortcuts);
        if(visual_changed){
            if(panel)panel->refresh_theme();
            if(editor)editor->refresh_theme();
        }
        if(timing)configure_repeat();if(panel)panel->sync();if(!force)schedule_save();
    }
    void activate_sound_pack(LoadedSoundPack next){
        input.reset();
        if(!sink.set_bank(next.bank)) throw std::runtime_error("Could not activate the new skin");
        input.set_bank(next.bank);
        active_sound_pack=std::move(next);
    }
    void activate(SoundBank next,const std::filesystem::path& path) {
        activate_sound_pack({std::make_shared<const SoundBank>(std::move(next)),path});
        settings.sound_pack=path==default_sound_pack_config()?std::filesystem::path{}:portable_path(path);
        schedule_save();if(panel)panel->sync();
    }
    void open_editor() {
        if (!editor) editor=std::make_unique<MappingEditor>([this](SoundBank b,const std::filesystem::path& p){activate(std::move(b),p);},
            [this](PCM pcm){
                if(!pcm){sink.stop_preview();return;}
                if(settings.mute_all) return;
                core.reset();
                if(!sink.preview(std::move(pcm))) throw std::runtime_error("Cannot preview audio");
            },
            [this](int volume,bool muted){
                settings.preview_volume=volume;
                settings.preview_muted=muted;
                sink.set_preview_volume(settings.mute_all||muted?0.f:volume/100.f);
                if(muted) sink.stop_preview();
                schedule_save();
            },settings.preview_volume,settings.preview_muted,[this]{open_settings();},visual_theme);
        editor->show(active_sound_pack.manifest);
        editor->set_icon(theme_icon?theme_icon:LoadIconW(nullptr,IDI_APPLICATION));
    }
    std::wstring active_sound_pack_name() const {
        if(active_sound_pack.manifest.empty()||active_sound_pack.manifest==default_sound_pack_config())
            return tr(L"Built-in Default Sound Pack");
        auto name=utf8_to_wide(active_sound_pack.bank->name());
        return name.empty()?active_sound_pack.manifest.parent_path().filename().wstring():name;
    }
    void open_settings(){
        if(!panel){
            panel=std::make_unique<SettingsPanel>(settings,[this](const Settings& s){apply(s);},
                [this]{open_editor();},[this]{if(editor&&!editor->close())return;activate_sound_pack(initial_sound_pack(Settings{}));settings.sound_pack.clear();schedule_save();},
                [this]{return active_sound_pack_name();},[this]{request_exit();},[this]{KillTimer(window,settings_timer);persist();},visual_theme,
                [this](const std::filesystem::path& path){
                    auto pack=SoundBank::native_sound_pack(path);
                    if(editor){
                        if(!editor->close())return;
                        pack=SoundBank::native_sound_pack(path);
                    }
                    activate(std::move(pack),path);
                });
            if(settings_save_failed){
                std::filesystem::path attempted;
                try{attempted=settings_path();}catch(const std::exception&){}
                panel->set_save_error(true,std::move(attempted));
            }
        }
        panel->show();
        panel->set_icon(theme_icon?theme_icon:LoadIconW(nullptr,IDI_APPLICATION));
    }
    void request_exit(){if(!editor||editor->close())DestroyWindow(window);}
    void tray() {
        icon = {};
        icon.cbSize = sizeof(icon); icon.hWnd = window; icon.uID = 1;
        icon.uFlags = NIF_ICON | NIF_MESSAGE | NIF_TIP;
        icon.uCallbackMessage = tray_message;
        icon.hIcon = theme_icon?theme_icon:LoadIconW(nullptr, IDI_APPLICATION);
        lstrcpynW(icon.szTip, L"Keythock", ARRAYSIZE(icon.szTip));
        Shell_NotifyIconW(NIM_ADD, &icon);
    }
    void menu() {
        HMENU menu = CreatePopupMenu();
        if (!menu) return;
        AppendMenuW(menu,MF_STRING,id_settings,tr(L"Settings..."));
        AppendMenuW(menu,MF_STRING|(settings.mute_all?MF_CHECKED:0),id_mute,tr(L"Mute All"));
        AppendMenuW(menu, MF_STRING | (settings.keyboard_enabled ? MF_CHECKED : 0), id_keyboard, tr(L"Keyboard Sounds"));
        AppendMenuW(menu, MF_STRING | (settings.mouse_enabled ? MF_CHECKED : 0), id_mouse, tr(L"Mouse Sounds"));
        auto presets=[&](UINT base,int current,const wchar_t* title){auto sub=CreatePopupMenu();if(!sub)return;for(int v:{0,10,25,40,60,80,100,150,200})if(v<=settings.volume_limit()){auto text=std::to_wstring(v)+L"%";AppendMenuW(sub,MF_STRING|(current==v?MF_CHECKED:0),base+static_cast<UINT>(v),text.c_str());}AppendMenuW(menu,MF_POPUP,reinterpret_cast<UINT_PTR>(sub),title);};
        presets(keyboard_preset,settings.keyboard_volume,tr(L"Keyboard Volume"));presets(mouse_preset,settings.mouse_volume,tr(L"Mouse Volume"));
        AppendMenuW(menu, MF_STRING, id_editor, tr(L"Sound Pack Editor..."));
        AppendMenuW(menu, MF_SEPARATOR, 0, nullptr);
        AppendMenuW(menu, MF_STRING, id_exit, tr(L"Exit Keythock"));
        POINT p{}; GetCursorPos(&p); SetForegroundWindow(window);
        const auto selected = track_tray_menu(window, menu, p, visual_theme);
        PostMessageW(window, WM_NULL, 0, 0);
        if(selected==id_settings)open_settings();
        if(selected==id_mute){auto next=settings;next.mute_all=!next.mute_all;apply(next);}
        if(selected>=keyboard_preset&&selected<=keyboard_preset+200){auto next=settings;next.keyboard_volume=static_cast<int>(selected-keyboard_preset);apply(next);}
        if(selected>=mouse_preset&&selected<=mouse_preset+200){auto next=settings;next.mouse_volume=static_cast<int>(selected-mouse_preset);apply(next);}
        if (selected == id_keyboard) {auto next=settings;next.keyboard_enabled=!next.keyboard_enabled;apply(next);}
        if (selected == id_mouse) {auto next=settings;next.mouse_enabled=!next.mouse_enabled;apply(next);}
        if (selected == id_editor) open_editor();
        if(selected==id_exit)request_exit();
    }
    void suspend(bool value) { suspended = value; input.reset(); }
};
LRESULT CALLBACK proc(HWND hwnd, UINT message, WPARAM w, LPARAM l) {
    auto* app = reinterpret_cast<App*>(GetWindowLongPtrW(hwnd, GWLP_USERDATA));
    if (message == WM_NCCREATE) {
        app = static_cast<App*>(reinterpret_cast<CREATESTRUCTW*>(l)->lpCreateParams);
        SetWindowLongPtrW(hwnd, GWLP_USERDATA, reinterpret_cast<LONG_PTR>(app));
        app->window = hwnd;
    }
    if (!app) return DefWindowProcW(hwnd, message, w, l);
    if (message == app->taskbar_created && message) { app->tray(); return 0; }
    switch (message) {
        case tab_input_message:
            if (!app->suspended) app->input.dispatch_tab(static_cast<DWORD>(w), now(),
                app->editor ? app->editor->input_scope() : InputSoundScope{});
            return 0;
        case WM_INPUT:
            if (!app->suspended) app->input.dispatch(reinterpret_cast<HRAWINPUT>(l), now(),
                app->editor ? app->editor->input_scope() : InputSoundScope{});
            return DefWindowProcW(hwnd, message, w, l);
        case WM_INPUT_DEVICE_CHANGE:
            if (w == GIDC_REMOVAL) app->input.removed(reinterpret_cast<HANDLE>(l), now());
            return 0;
        case audio_changed:
            if (w < 2) app->sink.update(static_cast<Group>(w), l, app->core);
            return 0;
        case WM_WTSSESSION_CHANGE:
            if (w == WTS_SESSION_LOCK || w == WTS_SESSION_LOGOFF || w == WTS_CONSOLE_DISCONNECT || w == WTS_REMOTE_DISCONNECT) app->suspend(true);
            else if (w == WTS_SESSION_UNLOCK || w == WTS_SESSION_LOGON || w == WTS_CONSOLE_CONNECT || w == WTS_REMOTE_CONNECT) app->suspend(false);
            return 0;
        case WM_POWERBROADCAST:
            if (w == PBT_APMSUSPEND) app->suspend(true);
            else if (w == PBT_APMRESUMEAUTOMATIC) app->suspend(false);
            return TRUE;
        case tray_message:
            if (l == WM_RBUTTONUP) app->menu();
            if (l == WM_LBUTTONUP || l == WM_LBUTTONDBLCLK) app->open_settings();
            return 0;
        case show_settings_message:
            if(!app->settings.silent_startup)app->open_settings();
            return 0;
        case WM_SETTINGCHANGE:if(app->settings.system_repeat&& (w==SPI_SETKEYBOARDDELAY||w==SPI_SETKEYBOARDSPEED))app->configure_repeat();return 0;
        case WM_TIMER:
            if(w==settings_timer){KillTimer(hwnd,settings_timer);app->persist();}
            return 0;
        case WM_CLOSE: DestroyWindow(hwnd); return 0;
        case WM_DESTROY:
            KillTimer(hwnd,settings_timer);app->persist();
            app->input.stop(); app->core.reset(); app->sink.shutdown();
            WTSUnRegisterSessionNotification(hwnd);
            Shell_NotifyIconW(NIM_DELETE, &app->icon);
            PostQuitMessage(0); return 0;
    }
    return DefWindowProcW(hwnd, message, w, l);
}
}
int WINAPI wWinMain(HINSTANCE instance, HINSTANCE, PWSTR cmd, int) {
    const bool background=cmd&&std::wstring(cmd).find(L"--background")!=std::wstring::npos;
    HANDLE mutex = CreateMutexW(nullptr, TRUE, L"Local\\Keythock.Session");
    if (!mutex) return 1;
    if (GetLastError() == ERROR_ALREADY_EXISTS) { if(!background){auto existing=FindWindowW(L"Keythock.Main",nullptr);if(existing){DWORD process=0;GetWindowThreadProcessId(existing,&process);AllowSetForegroundWindow(process);PostMessageW(existing,show_settings_message,0,0);}} CloseHandle(mutex); return 0; }
    const auto com = CoInitializeEx(nullptr, COINIT_APARTMENTTHREADED);
    if (FAILED(com)) { CloseHandle(mutex); return 1; }
    App app;
    try {
        std::filesystem::create_directories(soundpacks_path());
    } catch (const std::exception&) {
        OutputDebugStringW(L"Keythock: could not create the skin folder.\n");
    }
    app.settings=load_settings();
    try {
        const auto path=app.settings.visual_skin.empty()||app.settings.visual_skin.is_absolute()
            ? app.settings.visual_skin : data_path()/app.settings.visual_skin;
        app.visual_theme=load_visual_theme(path);
    }
    catch(const std::exception&) { app.settings.visual_skin.clear(); }
    if(!app.visual_theme.icon.empty()){
        app.theme_icon=static_cast<HICON>(LoadImageW(nullptr,app.visual_theme.icon.c_str(),IMAGE_ICON,0,0,LR_LOADFROMFILE|LR_DEFAULTSIZE));
        if(!app.theme_icon){app.visual_theme=VisualTheme{};app.settings.visual_skin.clear();}
    }
    load_ui_language(app.settings.language);
    app.active_sound_pack = initial_sound_pack(app.settings);
    app.sink.set_bank(app.active_sound_pack.bank);
    app.input.set_bank(app.active_sound_pack.bank);
    WNDCLASSW wc{}; wc.hInstance = instance; wc.lpfnWndProc = proc; wc.lpszClassName = L"Keythock.Main";
    int result = 0;
    HWND window = RegisterClassW(&wc) ? CreateWindowExW(WS_EX_TOOLWINDOW, wc.lpszClassName, L"Keythock", WS_OVERLAPPED, 0, 0, 0, 0, nullptr, nullptr, instance, &app) : nullptr;
    const wchar_t* startup_error = nullptr;
    DWORD startup_code = ERROR_SUCCESS;
    if (!window) { startup_code = GetLastError(); startup_error = L"Could not create the Keythock window."; }
    else if (!app.sink.start(window)) { startup_code = app.sink.start_error(); startup_error = L"Could not start audio playback. Check that an audio output device is available."; }
    else if (!app.input.start(window)) { startup_code = GetLastError(); startup_error = L"Could not start keyboard and mouse input monitoring."; }
    if (startup_error) {
        auto message = std::wstring(tr(startup_error));
        if (startup_code != ERROR_SUCCESS) {
            wchar_t code[16]{};
            swprintf_s(code, L"0x%08lX", startup_code);
            message += L"\n\n";
            message += tr(L"Error code:");
            message += L" ";
            message += code;
            wchar_t* detail = nullptr;
            // Look up Win32 errors and, for audio failures, the HRESULT kept by the audio sink.
            if (FormatMessageW(FORMAT_MESSAGE_ALLOCATE_BUFFER | FORMAT_MESSAGE_FROM_SYSTEM | FORMAT_MESSAGE_IGNORE_INSERTS,
                    nullptr, startup_code, 0, reinterpret_cast<wchar_t*>(&detail), 0, nullptr) && detail) {
                std::wstring text(detail);
                LocalFree(detail);
                while (!text.empty() && (text.back() == L'\r' || text.back() == L'\n' || text.back() == L' ')) text.pop_back();
                if (!text.empty()) message += L" (" + text + L")";
            }
        }
        MessageBoxW(nullptr, message.c_str(), L"Keythock", MB_ICONERROR);
        if (window) DestroyWindow(window);
        result = 1;
    } else {
        app.taskbar_created = RegisterWindowMessageW(L"TaskbarCreated");
        WTSRegisterSessionNotification(window, NOTIFY_FOR_THIS_SESSION);
        app.apply(app.settings,true);
        app.tray();
        if(!background&&!app.settings.silent_startup)app.open_settings();
        MSG msg{};
        bool running = true;
        while (running) {
            while (PeekMessageW(&msg, nullptr, 0, 0, PM_REMOVE)) {
                if (msg.message == WM_QUIT) { running = false; break; }
                if((!app.editor || !app.editor->translate(msg)) && (!app.panel || !app.panel->translate(msg))){
                    TranslateMessage(&msg); DispatchMessageW(&msg);
                }
                if (!app.suspended) app.core.tick(now());
            }
            if (!running) break;
            const auto time = now();
            app.core.tick(time);
            const auto due = app.core.deadline();
            const DWORD timeout = due ? static_cast<DWORD>((std::max)(Time{0}, (*due - time + 999) / 1000)) : INFINITE;
            MsgWaitForMultipleObjectsEx(0, nullptr, timeout, QS_ALLINPUT, MWMO_INPUTAVAILABLE);
        }
    }
    app.panel.reset();
    app.editor.reset();
    if(app.theme_icon)DestroyIcon(app.theme_icon);
    CoUninitialize();
    CloseHandle(mutex);
    return result;
}
