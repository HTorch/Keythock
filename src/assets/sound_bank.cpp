#include "assets/sound_bank.hpp"
#include "input/key_id.hpp"
#include "json.hpp"
#include <algorithm>
#include <cmath>
#include <fstream>
#include <stdexcept>
#include <tuple>
#ifdef _WIN32
#define NOMINMAX
#include <windows.h>
#endif

namespace keythock {
namespace fs = std::filesystem;
using Json = nlohmann::json;
namespace {
bool is_link(const fs::path& p) {
    if (fs::is_symlink(fs::symlink_status(p))) return true;
#ifdef _WIN32
    auto attr = GetFileAttributesW(p.c_str());
    return attr != INVALID_FILE_ATTRIBUTES && (attr & FILE_ATTRIBUTE_REPARSE_POINT);
#else
    return false;
#endif
}
fs::path safe_file(const fs::path& root, const std::string& relative) {
    auto rel = fs::u8path(relative);
    if (relative.empty() || relative.find(':') != std::string::npos || rel.is_absolute() || rel.has_root_path())
        throw std::runtime_error("Absolute or invalid asset path");
    auto p = root;
    for (const auto& part : rel) {
        auto component = part.u8string();
        if (part == "." || part == ".." || part.empty() || component.back() == '.' || component.back() == ' ') throw std::runtime_error("Invalid relative asset path");
        p /= part;
        if (is_link(p)) throw std::runtime_error("Asset links and junctions are not allowed");
    }
    if (!fs::is_regular_file(p)) throw std::runtime_error("Asset file not found: " + relative);
    return p;
}
Json read_json(const fs::path& p) {
    if (is_link(p) || !fs::is_regular_file(p) || fs::file_size(p) > 1024u * 1024u) throw std::runtime_error("Invalid or oversized manifest");
    std::ifstream in(p, std::ios::binary);
    return Json::parse(in);
}
PCM click(bool mouse) {
    const unsigned frames = mouse ? 2400 : 3600;
    auto samples = std::make_shared<std::vector<float>>(frames * 2);
    unsigned seed = 1234567;
    for (unsigned i = 0; i < frames; ++i) {
        seed = seed * 1664525u + 1013904223u;
        const float noise = static_cast<float>((seed >> 16) / 32768.0 - 1.0);
        const float t = static_cast<float>(i) / sample_rate;
        const float envelope = std::min(1.0f, static_cast<float>(i) / 48.0f) * std::min(1.0f, static_cast<float>(frames-i) / 120.0f) * std::exp(-t * (mouse ? 100.f : 65.f));
        (*samples)[2*i] = (*samples)[2*i+1] = envelope * (0.24f * noise + 0.20f * std::sin(t * (mouse ? 6500.f : 2400.f)));
    }
    return samples;
}
}
class BankLoader {
public:
    BankLoader(SoundBank& b, fs::path root) : bank(b), root_(std::move(root)) {
        if (is_link(root_)) throw std::runtime_error("Sound pack root cannot be a link");
    }
    std::string clip(const std::string& path, double start = 0, double end = -1) {
        auto p = safe_file(root_, path);
        auto iter = decoded.find(p);
        if (iter == decoded.end()) {
            if (decoded.size() >= 1024 || bank.decoded_bytes_ >= pcm_budget) throw std::runtime_error("Asset count or PCM budget exceeded");
            auto pcm = decode_audio(p, pcm_budget - bank.decoded_bytes_);
            bank.decoded_bytes_ += pcm->size() * sizeof(float);
            iter = decoded.emplace(p, std::move(pcm)).first;
        }
        const auto& pcm = iter->second;
        const auto frames = pcm->size() / 2;
        if (!std::isfinite(start) || !std::isfinite(end) || start < 0 || (end >= 0 && end <= start)) throw std::runtime_error("Invalid clip interval");
        const auto duration = frames * 1000.0 / sample_rate;
        if (start >= duration || (end >= 0 && end > duration + 1.0)) throw std::runtime_error("Clip interval outside audio file");
        const auto first = static_cast<std::size_t>(std::llround(start * sample_rate / 1000));
        const auto last = end < 0 ? frames : std::min(frames, static_cast<std::size_t>(std::llround(end * sample_rate / 1000)));
        if (last <= first || last-first > 10u * sample_rate) throw std::runtime_error("Invalid or oversized clip");
        const auto key = std::make_tuple(p, first, last);
        if (const auto old = clips.find(key); old != clips.end()) return old->second;
        auto id = "clip-" + std::to_string(++bank.next_clip_);
        bank.clips_.emplace(id, Clip{pcm, first, last-first});
        clips.emplace(key, id);
        return id;
    }
    Binding native_binding(const Json& j, Binding base) {
        if (!j.is_object()) throw std::runtime_error("Invalid sound binding");
        if (j.contains("press")) base.press = clip(j.at("press").get<std::string>());
        if (j.contains("release")) base.release = j.at("release").is_null() ? "" : clip(j.at("release").get<std::string>());
        if (j.contains("repeat_sound")) base.repeat_sound = j.at("repeat_sound").is_null() ? "" : clip(j.at("repeat_sound").get<std::string>());
        if (j.contains("repeat")) base.repeat = j.at("repeat").get<bool>();
        return base;
    }
    void native(const Json& j) {
        if (j.at("schema_version") != 1 || !j.at("name").is_string() || !j.at("id").is_string()) throw std::runtime_error("Unsupported native sound pack manifest");
        bank.name_ = j.at("name").get<std::string>();
        for (auto g : {Group::keyboard, Group::mouse}) {
            auto name = g == Group::keyboard ? "keyboard" : "mouse";
            if (!j.contains(name)) continue;
            const auto& group = j.at(name);
            auto idx = SoundBank::index(g);
            bank.defaults_[idx] = native_binding(group.at("default"), bank.defaults_[idx]);
            auto overrides = g == Group::keyboard ? "keys" : "buttons";
            if (!group.contains(overrides)) continue;
            const auto& entries = group.at(overrides);
            if (!entries.is_object() || entries.size() > 1024) throw std::runtime_error("Invalid override map");
            for (auto it = entries.begin(); it != entries.end(); ++it) {
                bank.overrides_[idx][it.key()] = native_binding(it.value(), bank.defaults_[idx]);
                if (it.value().contains("repeat")) bank.repeat_overrides_[idx][it.key()]=it.value().at("repeat").get<bool>();
            }
        }
    }
    void mechvibes(const Json& j) {
        if (j.contains("key_define_type")) { legacy(j); return; }
        const auto ver = j.value("config_version", Json(2));
        if (ver != 2 && ver != "2") throw std::runtime_error("Unsupported Mechvibes config version");
        const auto method = j.at("definition_method").get<std::string>();
        if (method != "single" && method != "multi") throw std::runtime_error("Unsupported definition method");
        const auto& entries = j.contains("definitions") ? j.at("definitions") : j.at("defs");
        if (!entries.is_object() || entries.empty() || entries.size() > 1024) throw std::runtime_error("Invalid definitions");
        const auto type = j.value("soundpack_type", entries.begin().key().rfind("Mouse", 0) == 0 ? std::string("Mouse") : std::string("Keyboard"));
        if (type != "Keyboard" && type != "Mouse") throw std::runtime_error("Unsupported soundpack type");
        const auto group = type == "Mouse" ? Group::mouse : Group::keyboard;
        const auto idx = SoundBank::index(group);
        const auto file = j.value("audio_file", std::string{});
        bank.overrides_[idx].clear();
        bank.repeat_overrides_[idx].clear();
        for (auto it = entries.begin(); it != entries.end(); ++it) {
            const auto& def = it.value();
            if (!def.is_object()) throw std::runtime_error("Invalid Mechvibes definition");
            auto path = method == "multi" ? def.value("audio_file", file) : file;
            if (path.empty()) path = file;
            Binding b{"", "", "", group == Group::keyboard};
            if (!def.contains("timing")) {
                if (method != "multi") throw std::runtime_error("Missing single-pack timing");
                b.press = clip(path);
            } else {
                const auto& timing = def.at("timing");
                if (!timing.is_array() || timing.empty() || timing.size() > 2) throw std::runtime_error("Unsupported timing segments");
                auto segment = [&](std::size_t i) {
                    const auto& pair = timing.at(i);
                    if (!pair.is_array() || pair.size() != 2) throw std::runtime_error("Invalid timing segment");
                    return clip(path, pair.at(0).get<double>(), pair.at(1).get<double>());
                };
                b.press = segment(0);
                if (timing.size() == 2) b.release = segment(1);
            }
            if (it.key() == "Default" || it.key() == "default") bank.defaults_[idx] = b;
            else bank.overrides_[idx][it.key()] = b;
        }
    }
    void legacy(const Json& j) {
        const auto method = j.at("key_define_type").get<std::string>();
        if (method != "single" && method != "multi") throw std::runtime_error("Unsupported V1 definition method");
        const auto& entries = j.at("defines");
        if (!entries.is_object() || entries.size() > 1024) throw std::runtime_error("Invalid V1 definitions");
        const auto file = j.at("sound").get<std::string>();
        auto& overrides = bank.overrides_[0]; overrides.clear(); bank.repeat_overrides_[0].clear();
        if (method == "multi") bank.defaults_[0].press = clip(file);
        for (auto it = entries.begin(); it != entries.end(); ++it) {
            std::size_t n = 0;
            unsigned code = static_cast<unsigned>(std::stoul(it.key(), &n));
            if (n != it.key().size()) throw std::runtime_error("Unsupported V1 key or random range");
            if ((code & 0xff00) == 0xe000) code = 0x100 | (code & 0xff);
            Binding b = bank.defaults_[0];
            if (method == "single") {
                const auto& t = it.value();
                if (!t.is_array() || t.size() != 2) throw std::runtime_error("Invalid V1 interval");
                const double start = t.at(0).get<double>();
                b.press = clip(file, start, start + t.at(1).get<double>());
            } else b.press = clip(it.value().get<std::string>());
            overrides[physical_id(Group::keyboard, code)] = b;
        }
    }
private:
    SoundBank& bank;
    fs::path root_;
    std::map<fs::path,PCM> decoded;
    std::map<std::tuple<fs::path,std::size_t,std::size_t>,std::string> clips;
};
SoundBank SoundBank::builtin() {
    SoundBank bank;
    for (auto g : {Group::keyboard, Group::mouse}) {
        auto id = g == Group::keyboard ? "keyboard" : "mouse";
        auto pcm = click(g == Group::mouse);
        bank.decoded_bytes_ += pcm->size()*sizeof(float);
        bank.clips_.emplace(id, Clip{pcm, 0, pcm->size()/2});
        bank.defaults_[index(g)] = {id, "", "", g == Group::keyboard};
    }
    return bank;
}
SoundBank SoundBank::native_skin(const fs::path& manifest) {
    return native_sound_pack(manifest);
}
SoundBank SoundBank::native_sound_pack(const fs::path& manifest) {
    auto b = builtin(); BankLoader loader(b, manifest.parent_path()); loader.native(read_json(manifest)); return b;
}
void SoundBank::import_mechvibes(const fs::path& manifest) {
    auto next = *this; BankLoader loader(next, manifest.parent_path()); loader.mechvibes(read_json(manifest)); *this = std::move(next);
}
std::vector<NamedClip> SoundBank::mechvibes_clips(const fs::path& manifest) {
    SoundBank bank{};
    bank.import_mechvibes(manifest);
    std::vector<NamedClip> result;
    const auto append = [&](const std::string& key, const Binding& binding) {
        if (const auto* press = bank.clip(binding.press)) result.push_back({key, false, *press});
        if (const auto* release = bank.clip(binding.release)) result.push_back({key, true, *release});
    };
    for (std::size_t i = 0; i < bank.overrides_.size(); ++i) {
        append("Default", bank.defaults_[i]);
        for (const auto& entry : bank.overrides_[i]) append(entry.first, entry.second);
    }
    return result;
}
Binding SoundBank::binding(Group g, const std::string& key) const {
    auto idx = index(g); auto found = overrides_[idx].find(key);
    return found == overrides_[idx].end() ? defaults_[idx] : found->second;
}
bool SoundBank::has_override(Group g, const std::string& key) const { return overrides_[index(g)].count(key) != 0; }
std::optional<bool> SoundBank::explicit_repeat(Group g,const std::string& key) const { const auto& m=repeat_overrides_[index(g)];auto it=m.find(key);if(it==m.end())return std::nullopt;return it->second; }
std::size_t SoundBank::override_count(Group g) const { return overrides_[index(g)].size(); }
const Clip* SoundBank::clip(const std::string& id) const { auto it = clips_.find(id); return it == clips_.end() ? nullptr : &it->second; }
}
