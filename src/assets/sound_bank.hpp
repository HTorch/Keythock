#pragma once
#include "audio/decoder.hpp"
#include "core/arbiter.hpp"
#include <array>
#include <map>

namespace keythock {
struct Clip {
    PCM pcm;
    std::size_t first = 0, frames = 0;
    const float* data() const { return pcm->data() + first * 2; }
};
struct NamedClip {
    std::string key;
    bool release;
    Clip audio;
};
class SoundBank {
public:
    static SoundBank builtin();
    static SoundBank native_sound_pack(const std::filesystem::path& manifest);
    // Retained for existing callers using the original audio-pack terminology.
    static SoundBank native_skin(const std::filesystem::path& manifest);
    // Read-only import. A failure leaves the existing bank unchanged.
    void import_mechvibes(const std::filesystem::path& manifest);
    static std::vector<NamedClip> mechvibes_clips(const std::filesystem::path& manifest);
    Binding binding(Group, const std::string& key) const;
    bool has_override(Group, const std::string& key) const;
    std::optional<bool> explicit_repeat(Group, const std::string& key) const;
    const Clip* clip(const std::string& id) const;
    std::size_t override_count(Group g) const;
    std::size_t clip_count() const { return clips_.size(); }
    const std::string& name() const { return name_; }
private:
    friend class BankLoader;
    static unsigned index(Group g) { return static_cast<unsigned>(g); }
    std::map<std::string, Clip> clips_;
    std::string name_;
    std::array<Binding,2> defaults_;
    std::array<std::map<std::string,Binding>,2> overrides_;
    std::array<std::map<std::string,bool>,2> repeat_overrides_;
    std::size_t decoded_bytes_ = 0;
    unsigned next_clip_ = 0;
};
}
