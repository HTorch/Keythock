#include "assets/mechvibes_zip.hpp"
#include "assets/sound_bank.hpp"
#include "miniz.h"
#include <algorithm>
#include <chrono>
#include <cctype>
#include <fstream>
#include <stdexcept>
#include <string_view>

namespace keythock {
namespace fs = std::filesystem;
namespace {
constexpr std::size_t max_zip_bytes = 64u * 1024u * 1024u;
constexpr std::size_t max_extracted_bytes = 200u * 1024u * 1024u;

std::string lower(std::string value) {
    std::transform(value.begin(), value.end(), value.begin(),
        [](unsigned char c) { return static_cast<char>(std::tolower(c)); });
    return value;
}

std::string safe_label(std::string value) {
    for (auto& c : value) {
        const auto byte = static_cast<unsigned char>(c);
        if (byte < 32 || std::string_view("<>:\"/\\|?*").find(c) != std::string_view::npos) c = '_';
    }
    while (!value.empty() && (value.back() == '.' || value.back() == ' ')) value.pop_back();
    return value.empty() || value.size() > 120 ? "Mechvibes" : value;
}

bool device_name(const std::string& component) {
    const auto name = lower(component.substr(0, component.find('.')));
    if (name == "con" || name == "prn" || name == "aux" || name == "nul" ||
        name == "conin$" || name == "conout$") return true;
    return name.size() >= 4 && (name.compare(0, 3, "com") == 0 || name.compare(0, 3, "lpt") == 0) &&
        ((name.size() == 4 && name[3] >= '0' && name[3] <= '9') ||
         name.substr(3) == "\xC2\xB9" || name.substr(3) == "\xC2\xB2" || name.substr(3) == "\xC2\xB3");
}

fs::path relative_entry(std::string name) {
    std::replace(name.begin(), name.end(), '\\', '/');
    fs::path clean;
    for (std::size_t from = 0; from < name.size();) {
        const auto slash = name.find('/', from);
        const auto part = name.substr(from, slash == std::string::npos ? slash : slash - from);
        if (part.empty() || part == "." || part == ".." || safe_label(part) != part || device_name(part))
            throw std::runtime_error("Invalid ZIP entry path");
        clean /= fs::u8path(part);
        if (slash == std::string::npos) break;
        from = slash + 1;
    }
    return clean;
}

struct Archive {
    std::vector<char> bytes;
    mz_zip_archive zip{};
    explicit Archive(const fs::path& path) {
        const auto length = fs::file_size(path);
        if (!length || length > max_zip_bytes) throw std::runtime_error("ZIP size exceeds limit");
        bytes.resize(static_cast<std::size_t>(length));
        std::ifstream in(path, std::ios::binary);
        if (!in.read(bytes.data(), static_cast<std::streamsize>(bytes.size())) ||
            !mz_zip_reader_init_mem(&zip, bytes.data(), bytes.size(), 0))
            throw std::runtime_error("Cannot read Mechvibes ZIP");
    }
    ~Archive() { mz_zip_reader_end(&zip); }
};

fs::path extract_manifest(Archive& archive, const fs::path& root) {
    auto* zip = &archive.zip;
    const auto count = mz_zip_reader_get_num_files(zip);
    if (count > 4096) throw std::runtime_error("ZIP contains too many entries");
    std::size_t remaining = max_extracted_bytes;
    fs::path manifest;
    for (mz_uint i = 0; i < count; ++i) {
        if (mz_zip_reader_is_file_a_directory(zip, i)) continue;
        const auto length = mz_zip_reader_get_filename(zip, i, nullptr, 0);
        if (length < 2 || length > 1024) throw std::runtime_error("Invalid ZIP entry name");
        std::string name(length, '\0');
        mz_zip_reader_get_filename(zip, i, name.data(), length);
        name.pop_back();
        const auto relative = relative_entry(name);
        if (relative.begin()->u8string() == "__MACOSX") continue;
        const bool config = relative.filename() == "config.json";
        if (!config && !is_audio_file(relative)) continue;
        mz_zip_archive_file_stat info{};
        if (!mz_zip_reader_file_stat(zip, i, &info) || !info.m_uncomp_size ||
            info.m_uncomp_size > remaining || info.m_uncomp_size > (config ? 1024u * 1024u : max_zip_bytes))
            throw std::runtime_error("ZIP entry size exceeds limit");
        remaining -= static_cast<std::size_t>(info.m_uncomp_size);
        const auto path = root / relative;
        if (fs::exists(path) || (config && !manifest.empty()))
            throw std::runtime_error("ZIP contains duplicate assets or more than one config.json");
        std::vector<char> content(static_cast<std::size_t>(info.m_uncomp_size));
        if (!mz_zip_reader_extract_to_mem(zip, i, content.data(), content.size(), 0))
            throw std::runtime_error("Cannot extract Mechvibes ZIP entry");
        fs::create_directories(path.parent_path());
        std::ofstream out(path, std::ios::binary);
        out.write(content.data(), static_cast<std::streamsize>(content.size()));
        out.close();
        if (!out) throw std::runtime_error("Cannot extract Mechvibes ZIP entry");
        if (config) manifest = path;
    }
    if (manifest.empty()) throw std::runtime_error("Mechvibes ZIP has no config.json");
    return manifest;
}

fs::path unused_pack_folder(const fs::path& parent, const fs::path& archive) {
    auto label = safe_label(archive.stem().u8string());
    if (device_name(label)) label.insert(label.begin(), '_');
    auto path = parent / fs::u8path(label);
    for (unsigned number = 2; fs::exists(fs::symlink_status(path)); ++number)
        path = parent / fs::u8path(label + " (" + std::to_string(number) + ")");
    return path;
}
}

bool is_mechvibes_zip(const fs::path& path) { return lower(path.extension().u8string()) == ".zip"; }

fs::path make_pack_folder(const fs::path& parent, const fs::path& archive) {
    const auto path = unused_pack_folder(parent, archive);
    if (!fs::create_directory(path)) throw std::runtime_error("Cannot create skin folder");
    return path;
}

fs::path unpack_mechvibes_clips(const fs::path& path, const fs::path& destination, std::size_t available_slots) {
    Archive archive(path);
    const auto stamp = std::chrono::steady_clock::now().time_since_epoch().count();
    const auto stage = destination / (".mechvibes-" + std::to_string(stamp));
    if (!fs::create_directory(stage)) throw std::runtime_error("Cannot create ZIP staging folder");
    struct Cleanup {
        fs::path path;
        ~Cleanup() { std::error_code ec; fs::remove_all(path, ec); }
    } cleanup{stage};
    const auto clips = SoundBank::mechvibes_clips(extract_manifest(archive, stage / "source"));
    if (clips.empty() || clips.size() > available_slots) throw std::runtime_error("ZIP has no clips or would exceed the skin's file limit");
    std::size_t total_frames = 0;
    for (const auto& clip : clips) {
        total_frames += clip.audio.frames;
        if (total_frames > max_extracted_bytes / (2 * sizeof(float))) throw std::runtime_error("Exported clips exceed size limit");
    }

    const auto output = stage / "clips";
    fs::create_directory(output);
    fs::path first;
    for (const auto& clip : clips) {
        auto label = safe_label(clip.key) + (clip.release ? " - Release" : " - Press");
        if (device_name(label)) label.insert(label.begin(), '_');
        const auto file = fs::u8path(label + ".wav");
        auto target = output / file;
        for (unsigned suffix = 2; fs::exists(target); ++suffix)
            target = output / fs::u8path(label + " (" + std::to_string(suffix) + ").wav");
        write_wav(target, clip.audio.data(), clip.audio.frames);
        if (first.empty()) first = target.filename();
    }
    const auto final = unused_pack_folder(destination, path);
    fs::rename(output, final);
    return final / first;
}
}
