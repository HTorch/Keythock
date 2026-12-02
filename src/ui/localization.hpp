#pragma once

#include <string>
#include <string_view>
#include <utility>
#include <vector>

namespace keythock {
const std::vector<std::pair<std::string, const wchar_t*>>& ui_languages();
void load_ui_language(const std::string& preference);
const wchar_t* tr(const wchar_t* english);
std::wstring localized_error(const char* detail);
std::wstring utf8_to_wide(std::string_view text);
}
