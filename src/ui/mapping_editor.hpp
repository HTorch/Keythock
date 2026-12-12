#pragma once
#include <windows.h>
#include <commctrl.h>
#include <shellapi.h>
#include <functional>
#include <map>
#include <optional>
#include "ui/mapping_model.hpp"
#include "ui/themed_controls.hpp"

namespace keythock {
struct InputSoundScope;
class MappingEditor {
public:
    using Activate = std::function<void(SoundBank, const std::filesystem::path&)>;
    using Preview = std::function<void(PCM)>;
    using PreviewSettings = std::function<void(int, bool)>;
    MappingEditor(Activate activate, Preview preview, PreviewSettings preview_settings, int volume, bool muted, std::function<void()> on_close, VisualTheme& theme)
        : activate_(std::move(activate)), preview_(std::move(preview)),
          preview_settings_(std::move(preview_settings)), preview_volume_(volume), preview_muted_(muted), on_close_(std::move(on_close)), theme_(theme) {}
    ~MappingEditor(){if(hwnd_)DestroyWindow(hwnd_);}
    void show(const std::filesystem::path& active_manifest);
    void refresh_language();
    void refresh_theme();
    void set_icon(HICON icon){if(hwnd_){SendMessageW(hwnd_,WM_SETICON,ICON_BIG,reinterpret_cast<LPARAM>(icon));SendMessageW(hwnd_,WM_SETICON,ICON_SMALL,reinterpret_cast<LPARAM>(icon));}}
    bool close();
    bool translate(MSG& message) const;
    InputSoundScope input_scope() const;
private:
    struct Tile {
        RECT rect;
        Target target;
        std::wstring label, full_name;
        RECT text_rect{};
        HFONT text_font = nullptr;
    };
    HWND hwnd_ = nullptr, list_ = nullptr, layout_ = nullptr, tooltip_ = nullptr, status_ = nullptr;
    HWND preview_slider_ = nullptr, preview_value_ = nullptr, preview_button_ = nullptr, restore_button_ = nullptr;
    HWND restore_all_button_ = nullptr;
    HWND random_button_ = nullptr, random_dialog_ = nullptr;
    HWND test_text_ = nullptr, test_click_ = nullptr, test_scroll_ = nullptr;
    HACCEL shortcuts_ = nullptr;
    struct Control { HWND h; RECT rect; const wchar_t* caption; };
    std::vector<Control> controls_;
    HFONT font_=nullptr;
    ControlColors colors_;
    std::map<int, HFONT> key_fonts_;
    double sx_=1,sy_=1;
    MappingModel model_;
    Activate activate_;
    Preview preview_;
    PreviewSettings preview_settings_;
    int preview_volume_;
    bool preview_muted_;
    std::function<void()> on_close_;
    VisualTheme& theme_;
    std::vector<Tile> tiles_;
    std::vector<Target> selected_;
    std::vector<std::string> assets_;
    std::vector<HTREEITEM> library_items_;
    POINT begin_{}, end_{};
    int field_index_ = 0;
    bool append_ = false;
    enum class Gesture { none, select, brush, box, erase };
    Gesture gesture_ = Gesture::none;
    std::string brush_sound_;
    std::vector<Target> stroke_;
    static LRESULT CALLBACK library_proc(HWND, UINT, WPARAM, LPARAM, UINT_PTR, DWORD_PTR);
    static LRESULT CALLBACK test_scroll_proc(HWND, UINT, WPARAM, LPARAM, UINT_PTR, DWORD_PTR);
    static LRESULT CALLBACK proc(HWND, UINT, WPARAM, LPARAM);
    LRESULT handle(UINT, WPARAM, LPARAM);
    void controls();
    void resize();
    void rebuild_layout();
    void fit_key_labels();
    void refresh();
    void refresh_status();
    void drop_files(HDROP, bool library);
    void paint();
    void command(int);
    void select_region();
    void begin_gesture(POINT, WPARAM, bool erase);
    void move_gesture(POINT);
    void finish_gesture();
    void update_preview_settings();
    void randomize_selected();
    std::string brush_sound() const;
    Group library_group() const;
    void import(const std::vector<std::filesystem::path>&, std::optional<Target> dropped_key = std::nullopt);
    bool can_discard();
    void save();
    std::string selected_file() const;
    std::string field() const;
    void preview();
};
}
