#include "platform/startup.hpp"

#include <string>
#include <string_view>

namespace keythock {
namespace {
namespace fs = std::filesystem;
constexpr wchar_t run_key[] = L"Software\\Microsoft\\Windows\\CurrentVersion\\Run";
constexpr wchar_t approved_key[] = L"Software\\Microsoft\\Windows\\CurrentVersion\\Explorer\\StartupApproved\\Run";
constexpr wchar_t value_name[] = L"Keythock";

struct RegistryKey {
    HKEY handle = nullptr;
    ~RegistryKey() { if (handle) RegCloseKey(handle); }
    RegistryKey() = default;
    RegistryKey(const RegistryKey&) = delete;
    RegistryKey& operator=(const RegistryKey&) = delete;
};

bool missing(LSTATUS status) {
    return status == ERROR_FILE_NOT_FOUND || status == ERROR_PATH_NOT_FOUND;
}

bool equals_ci(const std::wstring& left, const std::wstring& right) {
    return CompareStringOrdinal(left.c_str(), -1, right.c_str(), -1, TRUE) == CSTR_EQUAL;
}

fs::path owned_target(HKEY run, const fs::path& executable, StartupStatus& error) {
    DWORD type = 0, bytes = 0;
    auto status = RegQueryValueExW(run, value_name, nullptr, &type, nullptr, &bytes);
    if (missing(status)) { error = StartupStatus::off; return {}; }
    if (status != ERROR_SUCCESS) { error = StartupStatus::unavailable; return {}; }
    if ((type != REG_SZ && type != REG_EXPAND_SZ) || bytes % sizeof(wchar_t) ||
        !bytes || bytes > 32768 * sizeof(wchar_t)) return {};

    std::wstring command(bytes / sizeof(wchar_t), L'\0');
    status = RegQueryValueExW(run, value_name, nullptr, &type,
        reinterpret_cast<BYTE*>(command.data()), &bytes);
    if (status != ERROR_SUCCESS) { error = StartupStatus::unavailable; return {}; }
    if ((type != REG_SZ && type != REG_EXPAND_SZ) || bytes % sizeof(wchar_t)) return {};
    command.resize(bytes / sizeof(wchar_t));
    if (!command.empty() && command.back() == L'\0') command.pop_back();
    if (command.find(L'\0') != std::wstring::npos) return {};

    // Recognize only the registration format written by Keythock.
    constexpr std::wstring_view suffix = L"\" --background";
    if (command.size() <= suffix.size() + 1 || command.front() != L'"' ||
        std::wstring_view(command).substr(command.size() - suffix.size()) != suffix) return {};
    auto path = command.substr(1, command.size() - suffix.size() - 1);
    if (path.find(L'"') != std::wstring::npos) return {};
    if (type == REG_EXPAND_SZ) {
        auto size = ExpandEnvironmentStringsW(path.c_str(), nullptr, 0);
        if (!size || size > 32768) return {};
        std::wstring expanded(size, L'\0');
        if (ExpandEnvironmentStringsW(path.c_str(), expanded.data(), size) != size) return {};
        expanded.pop_back();
        if (expanded.find_first_of(L"\"%") != std::wstring::npos) return {};
        path = std::move(expanded);
    }
    const fs::path target(path);
    if (!target.is_absolute() || !equals_ci(target.filename().native(), executable.filename().native())) return {};
    return target;
}

StartupStatus windows_approval(HKEY root) {
    RegistryKey key;
    auto status = RegOpenKeyExW(root, approved_key, 0, KEY_QUERY_VALUE, &key.handle);
    if (missing(status)) return StartupStatus::enabled;
    if (status != ERROR_SUCCESS) return StartupStatus::unavailable;
    BYTE data[12]{};
    DWORD size = sizeof(data), type = 0;
    status = RegQueryValueExW(key.handle, value_name, nullptr, &type, data, &size);
    if (missing(status)) return StartupStatus::enabled;
    if (status != ERROR_SUCCESS || type != REG_BINARY || size != sizeof(data) ||
        data[1] || data[2] || data[3]) return StartupStatus::unavailable;
    // Do not write the Explorer approval record. Respect a user disabling startup in Windows.
    switch (data[0]) {
    case 2: case 6: return StartupStatus::enabled;
    case 3: case 7: return StartupStatus::disabled_by_windows;
    default: return StartupStatus::unavailable;
    }
}
}

StartupStatus inspect_startup(HKEY root, const std::filesystem::path& executable) {
    RegistryKey run;
    const auto opened = RegOpenKeyExW(root, run_key, 0, KEY_QUERY_VALUE, &run.handle);
    if (missing(opened)) return StartupStatus::off;
    if (opened != ERROR_SUCCESS) return StartupStatus::unavailable;

    auto error = StartupStatus::unknown_entry;
    const auto target = owned_target(run.handle, executable, error);
    if (target.empty()) return error;
    // The path identifies a portable copy, not just the file ID (hard links may be
    // in separate folders). Resolve aliases/junctions before comparing paths.
    std::error_code target_error, self_error, stat_error;
    const auto resolved_target = fs::canonical(target, target_error);
    const auto resolved_self = fs::canonical(executable, self_error);
    if (!target_error && !self_error && equals_ci(resolved_target.native(), resolved_self.native()) &&
        fs::equivalent(target, executable, stat_error)) return windows_approval(root);

    const auto attributes = GetFileAttributesW(target.c_str());
    if (attributes == INVALID_FILE_ATTRIBUTES)
        return missing(GetLastError()) ? StartupStatus::missing_target : StartupStatus::unavailable;
    if (attributes & FILE_ATTRIBUTE_DIRECTORY) return StartupStatus::unknown_entry;
    return StartupStatus::other_copy;
}

bool set_startup(HKEY root, const std::filesystem::path& executable, bool enabled) {
    const auto state = inspect_startup(root, executable);
    RegistryKey run;
    if (!enabled) {
        if (state == StartupStatus::off) return true;
        if (state != StartupStatus::enabled && state != StartupStatus::disabled_by_windows) return false;
        if (RegOpenKeyExW(root, run_key, 0, KEY_SET_VALUE, &run.handle) != ERROR_SUCCESS) return false;
        const auto status = RegDeleteValueW(run.handle, value_name);
        return status == ERROR_SUCCESS || missing(status);
    }
    if (state == StartupStatus::enabled) return true;
    if (state != StartupStatus::off && state != StartupStatus::missing_target) return false;
    if (!executable.is_absolute() || executable.filename().empty()) return false;
    const auto command = L"\"" + executable.wstring() + L"\" --background";
    if (command.size() > 260) return false; // Windows Run key command limit.
    if (RegCreateKeyExW(root, run_key, 0, nullptr, 0, KEY_SET_VALUE, nullptr, &run.handle, nullptr) != ERROR_SUCCESS)
        return false;
    return RegSetValueExW(run.handle, value_name, 0, REG_SZ,
        reinterpret_cast<const BYTE*>(command.c_str()),
        static_cast<DWORD>((command.size()+1)*sizeof(wchar_t))) == ERROR_SUCCESS;
}
}
