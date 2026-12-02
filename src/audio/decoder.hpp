#pragma once
#include <filesystem>
#include <memory>
#include <vector>
#include <string>

namespace keythock {
constexpr unsigned sample_rate = 48000;
constexpr std::size_t pcm_budget = 128u * 1024u * 1024u;
using PCM = std::shared_ptr<const std::vector<float>>;
bool is_audio_file(const std::filesystem::path& path);
std::wstring audio_file_patterns();
PCM decode_audio(const std::filesystem::path& path, std::size_t remaining_bytes);
void write_wav(const std::filesystem::path& path, const float* samples, std::size_t frames);
}
