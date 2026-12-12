#include "ui/visual_theme.hpp"
#include "ui/localization.hpp"
#include "json.hpp"
#include <fstream>
#include <cstdint>
#include <stdexcept>

namespace keythock {
namespace fs = std::filesystem;
namespace {
COLORREF blend(COLORREF base, COLORREF ink, unsigned percent) {
    const auto mix=[&](unsigned a,unsigned b){return (a*(100-percent)+b*percent)/100;};
    return RGB(mix(GetRValue(base),GetRValue(ink)),mix(GetGValue(base),GetGValue(ink)),mix(GetBValue(base),GetBValue(ink)));
}
COLORREF color(const nlohmann::json& data, const char* name, COLORREF fallback) {
    if (!data.contains(name)) return fallback;
    const auto value = data.at(name).get<std::string>();
    if (value.size() != 7 || value[0] != '#') throw std::runtime_error("Invalid theme color");
    unsigned long rgb = 0;
    for (std::size_t i = 1; i != value.size(); ++i) {
        const char c = value[i];
        unsigned digit;
        if (c >= '0' && c <= '9') digit = c - '0';
        else if (c >= 'a' && c <= 'f') digit = c - 'a' + 10;
        else if (c >= 'A' && c <= 'F') digit = c - 'A' + 10;
        else throw std::runtime_error("Invalid theme color");
        rgb = rgb * 16 + digit;
    }
    return RGB((rgb >> 16) & 255, (rgb >> 8) & 255, rgb & 255);
}
fs::path local_resource(const fs::path& manifest, const std::string& value, const wchar_t* extension) {
    const auto relative = fs::u8path(value);
    if (relative.empty()) return {};
    if (relative.is_absolute() || relative.has_root_name()) throw std::runtime_error("Invalid theme resource");
    for (const auto& part : relative)
        if (part == L".." || part == L"." || part.native().find(L':') != std::wstring::npos) throw std::runtime_error("Invalid theme resource");
    auto current = manifest.parent_path();
    for (const auto& part : relative) {
        current /= part;
        const DWORD attributes = GetFileAttributesW(current.c_str());
        if (attributes == INVALID_FILE_ATTRIBUTES || (attributes & FILE_ATTRIBUTE_REPARSE_POINT))
            throw std::runtime_error("Invalid theme resource");
    }
    if (_wcsicmp(current.extension().c_str(),extension) != 0 || !fs::is_regular_file(current) || fs::file_size(current) > 8 * 1024 * 1024)
        throw std::runtime_error("Invalid theme resource");
    const auto root=fs::canonical(manifest.parent_path());
    const auto resolved=fs::canonical(current);
    auto item=resolved.begin();
    for(const auto& part:root){
        if(item==resolved.end() || CompareStringOrdinal(part.c_str(),-1,item->c_str(),-1,TRUE)!=CSTR_EQUAL)
            throw std::runtime_error("Theme resource must stay inside its folder");
        ++item;
    }
    return resolved;
}
void validate_bitmap(const fs::path& path) {
    std::ifstream input(path,std::ios::binary);
    BITMAPFILEHEADER file{};
    BITMAPINFOHEADER info{};
    input.read(reinterpret_cast<char*>(&file),sizeof(file));
    input.read(reinterpret_cast<char*>(&info),sizeof(info));
    if(!input || file.bfType!=0x4d42 || info.biSize<sizeof(info) || info.biSize>124 ||
       info.biWidth<=0 || info.biHeight<=0 || info.biWidth>8192 || info.biHeight>8192 ||
       info.biPlanes!=1 || (info.biBitCount!=24 && info.biBitCount!=32) || info.biCompression!=BI_RGB)
        throw std::runtime_error("Invalid theme background");
    const auto stride=((static_cast<std::uint64_t>(info.biWidth)*info.biBitCount+31)/32)*4;
    const auto required=static_cast<std::uint64_t>(file.bfOffBits)+stride*info.biHeight;
    if(file.bfOffBits<sizeof(file)+info.biSize || required>fs::file_size(path))
        throw std::runtime_error("Invalid theme background");
}

}
VisualTheme load_visual_theme(const fs::path& manifest) {
    VisualTheme theme;
    if (manifest.empty()) return theme;
    for (auto path=fs::absolute(manifest); !path.empty(); path=path.parent_path()) {
        const auto attributes=GetFileAttributesW(path.c_str());
        if (attributes==INVALID_FILE_ATTRIBUTES || (attributes & FILE_ATTRIBUTE_REPARSE_POINT))
            throw std::runtime_error("Theme paths cannot contain links");
        if (path==path.root_path()) break;
    }
    if (!fs::is_regular_file(manifest) || fs::file_size(manifest) > 128 * 1024)
        throw std::runtime_error("Invalid theme file");
    std::ifstream input(manifest, std::ios::binary);
    const auto json = nlohmann::json::parse(input);
    if (json.value("schema_version", 0) != 1) throw std::runtime_error("Invalid theme version");
    theme.name = utf8_to_wide(json.at("name").get<std::string>());
    theme.font = utf8_to_wide(json.value("font", std::string("Segoe UI")));
    if (theme.name.empty() || theme.name.size() > 100 || theme.font.empty() || theme.font.size() >= LF_FACESIZE)
        throw std::runtime_error("Invalid theme text");
    theme.background = color(json, "background", theme.background);
    theme.foreground = color(json, "foreground", theme.foreground);
    theme.key = color(json, "key", theme.key);
    theme.custom_controls = true;
    theme.control_background = color(json,"control_background",blend(theme.background,theme.foreground,10));
    theme.control_foreground = color(json,"control_foreground",theme.foreground);
    theme.control_border = color(json,"control_border",blend(theme.background,theme.foreground,50));
    theme.control_hover = color(json,"control_hover",blend(theme.background,theme.foreground,20));
    theme.control_active = color(json,"control_active",blend(theme.background,theme.foreground,30));
    theme.control_disabled = color(json,"control_disabled",blend(theme.background,theme.foreground,45));
    const char* layer_names[]{"press","release","repeat"};
    const char* brush_names[]{"press_brush","release_brush","repeat_brush"};
    for(std::size_t i=0;i<theme.layers.size();++i){
        theme.layers[i]=color(json,layer_names[i],theme.layers[i]);
        theme.brushes[i]=color(json,brush_names[i],theme.brushes[i]);
    }
    theme.selection = color(json,"selection",theme.brushes[0]);
    theme.selection_foreground = color(json,"selection_foreground",theme.control_foreground);
    theme.icon = local_resource(manifest, json.value("icon", std::string{}),L".ico");
    const auto background=local_resource(manifest,json.value("background_image",std::string{}),L".bmp");
    if(!background.empty()){
        validate_bitmap(background);
        const auto bitmap=static_cast<HBITMAP>(LoadImageW(nullptr,background.c_str(),IMAGE_BITMAP,0,0,LR_LOADFROMFILE|LR_CREATEDIBSECTION));
        if(!bitmap)throw std::runtime_error("Invalid theme background");
        BITMAP info{};
        if(GetObjectW(bitmap,sizeof(info),&info)!=sizeof(info) || info.bmWidth<=0 || info.bmHeight<=0 ||
           info.bmWidth>8192 || info.bmHeight>8192){
            DeleteObject(bitmap);
            throw std::runtime_error("Invalid theme background");
        }
        theme.background_bitmap=std::shared_ptr<void>(bitmap,[](void* object){DeleteObject(static_cast<HGDIOBJ>(object));});
    }
    return theme;
}
void draw_visual_background(HDC dc, const RECT& bounds, const VisualTheme& theme) {
    if(!theme.background_bitmap)return;
    const auto bitmap=static_cast<HBITMAP>(theme.background_bitmap.get());
    BITMAP info{};
    if(GetObjectW(bitmap,sizeof(info),&info)!=sizeof(info))return;
    const auto source=CreateCompatibleDC(dc);
    if(!source)return;
    const auto old=SelectObject(source,bitmap);
    StretchBlt(dc,bounds.left,bounds.top,bounds.right-bounds.left,bounds.bottom-bounds.top,
        source,0,0,info.bmWidth,info.bmHeight,SRCCOPY);
    SelectObject(source,old);
    DeleteDC(source);
}
}
