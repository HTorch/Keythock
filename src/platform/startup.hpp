#pragma once

#include <windows.h>
#include <filesystem>

namespace keythock {
enum class StartupStatus {
    off, enabled, disabled_by_windows, missing_target, other_copy, unknown_entry, unavailable
};

// Passing a different registry root permits testing without modifying real sign-in entries.
StartupStatus inspect_startup(HKEY root, const std::filesystem::path& executable);
bool set_startup(HKEY root, const std::filesystem::path& executable, bool enabled);
}
