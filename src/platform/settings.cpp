#include "platform/settings.hpp"
#include "json.hpp"
#include <windows.h>
#include <algorithm>
#include <fstream>
#include <stdexcept>

namespace keythock {
namespace fs = std::filesystem;
using Json=nlohmann::json;
fs::path executable_path(){ wchar_t p[32768]{}; auto n=GetModuleFileNameW(nullptr,p,ARRAYSIZE(p)); if(!n||n>=ARRAYSIZE(p))throw std::runtime_error("Cannot resolve executable path");return fs::path(p); }
fs::path data_path(){
    return executable_path().parent_path();
}
fs::path settings_path(){ return data_path()/L"settings.json"; }
fs::path soundpacks_path(){ return data_path()/L"assets"/L"soundpacks"; }
fs::path default_sound_pack_config(){
    return executable_path().parent_path()/L"assets"/L"soundpacks"/L"default"/L"soundpack.json";
}
Settings load_settings_from(const fs::path& p){
    Settings s;
    try{
        if(!fs::is_regular_file(p)||fs::file_size(p)>1024u*1024u)return s;
        std::ifstream in(p,std::ios::binary);auto j=Json::parse(in);if(j.value("schema_version",0)!=1)return s;
        Settings loaded;
        loaded.keyboard_enabled=j.value("keyboard_enabled",true);loaded.mouse_enabled=j.value("mouse_enabled",true);
        loaded.sound_boost=j.value("sound_boost",false);loaded.mute_all=j.value("mute_all",false);
        loaded.random_volume=j.value("random_volume",false);
        loaded.preview_muted=j.value("preview_muted",false);
        loaded.preview_volume=std::clamp(j.value("preview_volume",65),0,100);
        loaded.keyboard_volume=j.value("keyboard_volume",100);loaded.mouse_volume=j.value("mouse_volume",100);loaded.clamp_volumes();
        loaded.system_repeat=j.value("system_repeat",true);loaded.oldest_held=j.value("oldest_held",true);
        loaded.repeat_functions=j.value("repeat_functions",false); loaded.repeat_shortcuts=j.value("repeat_shortcuts",false);
        loaded.repeat_enabled=j.value("repeat_enabled",true);
        loaded.exit_on_close=j.value("exit_on_close",false);
        loaded.silent_startup=j.value("silent_startup",false);
        loaded.repeat_delay_ms=std::clamp(j.value("repeat_delay_ms",500),100,2000);loaded.repeat_hz=std::clamp(j.value("repeat_hz",30),1,40);
        loaded.language=j.value("language",std::string{});
        loaded.sound_pack=fs::u8path(j.contains("sound_pack") ? j.value("sound_pack",std::string{}) : j.value("skin",std::string{}));
        loaded.visual_skin=fs::u8path(j.value("visual_skin",std::string{}));
        return loaded;
    }catch(const std::exception&){return s;}
}
Settings load_settings(){try{return load_settings_from(settings_path());}catch(const std::exception&){return Settings{};}}
void save_settings(const Settings& s){
    const auto p=settings_path(), root=p.parent_path();fs::create_directories(root);
    auto temp=root/(L"settings-"+std::to_wstring(GetCurrentProcessId())+L".tmp");
    Json j={{"schema_version",1},{"keyboard_enabled",s.keyboard_enabled},{"mouse_enabled",s.mouse_enabled},
        {"keyboard_volume",s.keyboard_volume},{"mouse_volume",s.mouse_volume},{"sound_boost",s.sound_boost},{"mute_all",s.mute_all},{"system_repeat",s.system_repeat},
        {"preview_volume",s.preview_volume},{"preview_muted",s.preview_muted},
        {"random_volume",s.random_volume},
        {"repeat_enabled",s.repeat_enabled},
        {"exit_on_close",s.exit_on_close},
        {"silent_startup",s.silent_startup},
        {"oldest_held",s.oldest_held},{"repeat_functions",s.repeat_functions},{"repeat_shortcuts",s.repeat_shortcuts},{"repeat_delay_ms",s.repeat_delay_ms},{"repeat_hz",s.repeat_hz},{"skin",s.sound_pack.u8string()},{"sound_pack",s.sound_pack.u8string()},{"visual_skin",s.visual_skin.u8string()},{"language",s.language}};
    // A temporary file left by an earlier crash of a process with the same ID must not block saving.
    auto attributes=GetFileAttributesW(temp.c_str());
    if(attributes!=INVALID_FILE_ATTRIBUTES&&!(attributes&FILE_ATTRIBUTE_DIRECTORY)&&!(attributes&FILE_ATTRIBUTE_REPARSE_POINT))DeleteFileW(temp.c_str());
    if(GetFileAttributesW(temp.c_str())!=INVALID_FILE_ATTRIBUTES)throw std::runtime_error("Settings temporary file already exists");
    struct Cleanup{fs::path p;~Cleanup(){std::error_code ec;fs::remove(p,ec);}}cleanup{temp};
    {std::ofstream out(temp,std::ios::binary);out<<j.dump(2)<<'\n';out.close();if(!out)throw std::runtime_error("Cannot write settings");}
    if(!MoveFileExW(temp.c_str(),p.c_str(),MOVEFILE_REPLACE_EXISTING|MOVEFILE_WRITE_THROUGH))throw std::runtime_error("Cannot save settings");
}
}
