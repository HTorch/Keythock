#pragma once
#include <filesystem>
#include <string>
#include <algorithm>

namespace keythock {
struct Settings {
    bool keyboard_enabled=true, mouse_enabled=true, system_repeat=true, oldest_held=true;
    bool repeat_functions=false, repeat_shortcuts=false, repeat_enabled=true;
    bool sound_boost=false, mute_all=false, random_volume=false;
    bool preview_muted=false;
    bool exit_on_close=false;
    bool silent_startup=false;
    int preview_volume=65;
    int keyboard_volume=100, mouse_volume=100, repeat_delay_ms=500, repeat_hz=30;
    std::filesystem::path sound_pack;
    std::filesystem::path visual_skin;
    std::string language;
    int volume_limit() const noexcept {return sound_boost?200:100;}
    void clamp_volumes() noexcept {keyboard_volume=std::clamp(keyboard_volume,0,volume_limit());mouse_volume=std::clamp(mouse_volume,0,volume_limit());}
};
std::filesystem::path executable_path();
std::filesystem::path data_path();
std::filesystem::path settings_path();
std::filesystem::path soundpacks_path();
std::filesystem::path default_sound_pack_config();
Settings load_settings();
Settings load_settings_from(const std::filesystem::path& path);
void save_settings(const Settings&);
}
