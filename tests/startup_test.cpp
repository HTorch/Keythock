#include "platform/startup.hpp"

#include <fstream>
#include <iostream>
#include <stdexcept>
#include <string>

namespace {
namespace fs = std::filesystem;
using keythock::inspect_startup;
using keythock::set_startup;
using keythock::StartupStatus;
constexpr wchar_t run_key[] = L"Software\\Microsoft\\Windows\\CurrentVersion\\Run";
constexpr wchar_t approved_key[] = L"Software\\Microsoft\\Windows\\CurrentVersion\\Explorer\\StartupApproved\\Run";

void require(bool valid, const char* message) {
    if (!valid) throw std::runtime_error(message);
}

struct TestRoot {
    const std::wstring name = L"Software\\KeythockStartupTest-" + std::to_wstring(GetCurrentProcessId()) +
        L"-" + std::to_wstring(GetTickCount64());
    const fs::path folder = fs::temp_directory_path() / name.substr(name.find(L'\\')+1);
    HKEY registry = nullptr;
    TestRoot() {
        require(fs::create_directory(folder), "Create the isolated fixture directory");
        DWORD disposition = 0;
        const auto result = RegCreateKeyExW(HKEY_CURRENT_USER, name.c_str(), 0, nullptr, 0, KEY_ALL_ACCESS,
            nullptr, &registry, &disposition);
        require(result == ERROR_SUCCESS && disposition == REG_CREATED_NEW_KEY, "Create a new isolated registry root");
    }
    ~TestRoot() {
        if (registry) {
            RegCloseKey(registry);
            RegDeleteTreeW(HKEY_CURRENT_USER, name.c_str());
        }
        std::error_code error;
        for (const auto* name : {L"Original Copy", L"测试 Portable", L"Hard Link"}) {
            const auto directory = folder / name;
            fs::remove(directory / L"Keythock.exe", error);
            fs::remove(directory, error);
        }
        fs::remove(folder, error);
    }
};

void set_value(HKEY root, const wchar_t* subkey, DWORD type, const BYTE* data, DWORD size) {
    HKEY key = nullptr;
    require(RegCreateKeyExW(root, subkey, 0, nullptr, 0, KEY_SET_VALUE, nullptr, &key, nullptr) ==
        ERROR_SUCCESS, "Create a fixture subkey");
    const auto status = RegSetValueExW(key, L"Keythock", 0, type, data, size);
    RegCloseKey(key);
    require(status == ERROR_SUCCESS, "Set a fixture value");
}

void set_command(HKEY root, const std::wstring& command) {
    set_value(root, run_key, REG_SZ, reinterpret_cast<const BYTE*>(command.c_str()),
        static_cast<DWORD>((command.size()+1)*sizeof(wchar_t)));
}

void fixture(const fs::path& path) {
    fs::create_directories(path.parent_path());
    std::ofstream file(path, std::ios::binary);
    file << "fixture";
    require(static_cast<bool>(file), "Write fixture");
}

void check_cases() {
    TestRoot root;
    const auto first = root.folder / L"Original Copy" / L"Keythock.exe";
    const auto moved = root.folder / L"测试 Portable" / L"Keythock.exe";
    fixture(first);
    require(inspect_startup(root.registry, first) == StartupStatus::off, "No registration");
    require(set_startup(root.registry, first, true), "Enable original copy");
    require(inspect_startup(root.registry, first) == StartupStatus::enabled, "Original enabled");
    auto alias = first;
    alias.replace_filename(L"KEYTHOCK.EXE");
    require(inspect_startup(root.registry, alias) == StartupStatus::enabled, "Handle Windows path casing");
    fixture(moved);
    require(inspect_startup(root.registry, moved) == StartupStatus::other_copy, "Other existing copy");
    require(!set_startup(root.registry, moved, true), "Do not overwrite existing other copy");
    require(!set_startup(root.registry, moved, false), "Do not remove existing other copy");
    require(inspect_startup(root.registry, first) == StartupStatus::enabled, "Original not changed by other copy");

    const auto hardlink = root.folder / L"Hard Link" / L"Keythock.exe";
    fs::create_directory(hardlink.parent_path());
    std::error_code link_error;
    fs::create_hard_link(first, hardlink, link_error);
    if (!link_error)
        require(inspect_startup(root.registry, hardlink) == StartupStatus::other_copy, "Hard-linked EXE in another folder is another copy");

    fs::remove(first);
    require(inspect_startup(root.registry, moved) == StartupStatus::missing_target, "Detect a relocated executable");
    require(!set_startup(root.registry, moved, false), "Do not delete stale entry on behalf of current copy");
    require(set_startup(root.registry, moved, true), "Repair to the Chinese and space path");
    require(inspect_startup(root.registry, moved) == StartupStatus::enabled, "Repaired candidate enabled");

    BYTE approval[12] = {3};
    set_value(root.registry, approved_key, REG_BINARY, approval, sizeof(approval));
    require(inspect_startup(root.registry, moved) == StartupStatus::disabled_by_windows, "Respect explicit Windows disable");
    require(!set_startup(root.registry, moved, true), "Do not bypass the Windows disable");
    approval[0] = 7;
    set_value(root.registry, approved_key, REG_BINARY, approval, sizeof(approval));
    require(inspect_startup(root.registry, moved) == StartupStatus::disabled_by_windows, "Alternative disabled state");
    require(set_startup(root.registry, moved, false), "Matching disabled registration can be safely removed");
    require(inspect_startup(root.registry, moved) == StartupStatus::off, "No Run value after removal");
    require(set_startup(root.registry, moved, true), "Register again without changing Windows policy");
    require(inspect_startup(root.registry, moved) == StartupStatus::disabled_by_windows, "Windows disable is still in effect");
    approval[0] = 2;
    set_value(root.registry, approved_key, REG_BINARY, approval, sizeof(approval));
    require(inspect_startup(root.registry, moved) == StartupStatus::enabled, "External re-enable reflected");
    approval[0] = 8;
    set_value(root.registry, approved_key, REG_BINARY, approval, sizeof(approval));
    require(inspect_startup(root.registry, moved) == StartupStatus::unavailable, "Unknown approval is not assumed enabled");

    set_command(root.registry, L"\"" + moved.native() + L"\" --not-our-switch");
    require(inspect_startup(root.registry, moved) == StartupStatus::unknown_entry, "Recognize only our known command format");
    require(!set_startup(root.registry, moved, true) && !set_startup(root.registry, moved, false), "Do not modify unrecognized entry");
    require(inspect_startup(root.registry, moved) == StartupStatus::unknown_entry, "Unknown entry remains unchanged");
}
}

int main() {
    try { check_cases(); }
    catch (const std::exception& error) {
        std::cerr << error.what() << '\n';
        return 1;
    }
    return 0;
}
