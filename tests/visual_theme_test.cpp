#include "ui/visual_theme.hpp"
#include "platform/settings.hpp"
#include <windows.h>
#include <filesystem>
#include <fstream>
#include <stdexcept>
#include <iostream>

namespace fs = std::filesystem;
void write(const fs::path& path, const char* data) {
    std::ofstream out(path, std::ios::binary);
    out << data;
    if (!out) throw std::runtime_error("Cannot create test file");
}
int main() {
    wchar_t temp[MAX_PATH]{};
    if (!GetTempPathW(MAX_PATH, temp)) return 1;
    const auto dir=fs::path(temp)/(L"keythock-theme-test-"+std::to_wstring(GetCurrentProcessId()));
    if (!fs::create_directory(dir)) return 2;
    struct Cleanup { fs::path path; ~Cleanup(){std::error_code error;fs::remove_all(path,error);} } cleanup{dir};
    try {
        const auto defaults=keythock::load_visual_theme({});
        if (defaults.name != L"Default") return 3;
        const auto file=dir/L"theme.json";
        write(file, R"({"schema_version":1,"name":"Test","font":"Arial","background":"#123456","foreground":"#abcdef","key":"#fedcba"})");
        const auto theme=keythock::load_visual_theme(file);
        if (theme.name != L"Test" || theme.font != L"Arial" ||
            theme.background != RGB(0x12,0x34,0x56) || theme.foreground != RGB(0xab,0xcd,0xef) ||
            theme.key != RGB(0xfe,0xdc,0xba)) return 4;
        for(const auto* invalid : {
            R"({"schema_version":1,"name":"Test","background":"#xyz123"})",
            R"({"schema_version":1,"name":"Test","icon":"../outside.ico"})",
            R"({"schema_version":1,"name":"Test","icon":"missing.ico"})",
            R"({"schema_version":9})"}) {
            write(file,invalid);
            try { keythock::load_visual_theme(file); return 5; }
            catch(const std::exception&) {}
        }
        const auto settings_file=dir/L"settings.json";
        write(settings_file,R"({"schema_version":1,"skin":"legacy/skin.json"})");
        auto legacy=keythock::load_settings_from(settings_file);
        if(legacy.sound_pack.generic_u8string()!="legacy/skin.json" || !legacy.visual_skin.empty()) return 7;
        write(settings_file,R"({"schema_version":1,"skin":"old.json","sound_pack":"pack/soundpack.json","visual_skin":"themes/theme.json"})");
        auto separated=keythock::load_settings_from(settings_file);
        if(separated.sound_pack.generic_u8string()!="pack/soundpack.json" ||
           separated.visual_skin.generic_u8string()!="themes/theme.json") return 8;
        std::cout << "Appearance theme validation passed\n";
        return 0;
    } catch(const std::exception& error) {
        std::cerr << error.what() << "\n";
        return 6;
    }
}
