#pragma once

#include <filesystem>

namespace keythock {
bool is_mechvibes_zip(const std::filesystem::path& path);
std::filesystem::path make_pack_folder(const std::filesystem::path& parent,
    const std::filesystem::path& archive);
std::filesystem::path unpack_mechvibes_clips(const std::filesystem::path& archive,
    const std::filesystem::path& destination, std::size_t available_slots);
}
