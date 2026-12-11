#include "ui/localization.hpp"
#include "platform/settings.hpp"
#include "json.hpp"
#include <windows.h>
#include <algorithm>
#include <fstream>
#include <map>
#include <string_view>

namespace keythock {
std::wstring utf8_to_wide(std::string_view text) {
    if (text.empty()) return {};
    const int length = static_cast<int>(text.size());
    const int size = MultiByteToWideChar(CP_UTF8, MB_ERR_INVALID_CHARS, text.data(), length, nullptr, 0);
    if (!size) return {};
    std::wstring result(size, L'\0');
    MultiByteToWideChar(CP_UTF8, MB_ERR_INVALID_CHARS, text.data(), length, result.data(), size);
    return result;
}

namespace {
std::map<std::wstring, std::wstring, std::less<>> messages;

std::string windows_language() {
    wchar_t locale[LOCALE_NAME_MAX_LENGTH]{};
    if (!LCIDToLocaleName(MAKELCID(GetUserDefaultUILanguage(), SORT_DEFAULT), locale, ARRAYSIZE(locale), 0))
        return "en";
    const std::wstring name(locale);
    if (name == L"zh" || name.rfind(L"zh-", 0) == 0) {
        if (name.find(L"Hant") != std::wstring::npos || name == L"zh-TW" || name == L"zh-HK" || name == L"zh-MO")
            return "zh-Hant";
        return "zh-Hans";
    }
    for (const auto& option : ui_languages()) {
        if (option.first.size() != 2) continue;
        const std::wstring base(option.first.begin(), option.first.end());
        if (name == base || name.rfind(base + L"-", 0) == 0) return option.first;
    }
    return "en";
}
}

const std::vector<std::pair<std::string, const wchar_t*>>& ui_languages() {
    static const std::vector<std::pair<std::string, const wchar_t*>> languages{
        {"", L""}, {"en", L"English"}, {"zh-Hans", L"简体中文"}, {"zh-Hant", L"繁體中文"},
        {"ja", L"日本語"}, {"ko", L"한국어"}, {"es", L"Español"}, {"fr", L"Français"},
        {"de", L"Deutsch"}, {"pt", L"Português"}, {"ru", L"Русский"}, {"it", L"Italiano"},
        {"id", L"Bahasa Indonesia"}, {"tr", L"Türkçe"}, {"vi", L"Tiếng Việt"},
    };
    return languages;
}

void load_ui_language(const std::string& preference) {
    messages.clear();
    const auto language = preference.empty() ? windows_language() : preference;
    const auto& options = ui_languages();
    if (language.empty() || language == "en" ||
        std::none_of(options.begin(), options.end(), [&](const auto& entry) { return entry.first == language; }))
        return;

    try {
        const auto path = executable_path().parent_path() / "assets" / "locales" / (language + ".json");
        std::error_code error;
        const auto size = std::filesystem::file_size(path, error);
        if (error || size > 256 * 1024) return;
        std::ifstream file(path, std::ios::binary);
        const auto catalog = nlohmann::json::parse(file, nullptr, false);
        if (!catalog.is_object()) return;
        for (const auto& entry : catalog.items()) {
            if (!entry.value().is_string()) continue;
            auto translation = utf8_to_wide(entry.value().get_ref<const std::string&>());
            if (!translation.empty() && translation.find(L'\0') == std::wstring::npos)
                messages.emplace(utf8_to_wide(entry.key()), std::move(translation));
        }
    } catch (const std::exception&) {
        messages.clear();
    }
}

const wchar_t* tr(const wchar_t* english) {
    const auto found = messages.find(english);
    return found == messages.end() ? english : found->second.c_str();
}

std::wstring localized_error(const char* detail) {
    const auto text = utf8_to_wide(detail);
    const auto* translated = tr(text.c_str());
    if (translated != text.c_str()) return translated;
    return std::wstring(tr(L"Could not complete the sound pack operation.")) + L"\n\n" + text;
}
}
