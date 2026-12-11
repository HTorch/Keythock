#include "ui/mapping_model.hpp"
#include "assets/mechvibes_zip.hpp"
#include <algorithm>
#include <chrono>
#include <fstream>
#include <random>
#include <stdexcept>
#ifdef _WIN32
#define NOMINMAX
#include <windows.h>
#endif

namespace keythock {
namespace fs = std::filesystem;
namespace {
const char* group_name(Group g) { return g == Group::keyboard ? "keyboard" : "mouse"; }
const char* map_name(Group g) { return g == Group::keyboard ? "keys" : "buttons"; }
nlohmann::json group_defaults(Group g) { return {{"repeat", g == Group::keyboard}}; }
bool link(const fs::path& p) {
    if (fs::is_symlink(fs::symlink_status(p))) return true;
#ifdef _WIN32
    auto flags = GetFileAttributesW(p.c_str());
    return flags != INVALID_FILE_ATTRIBUTES && (flags & FILE_ATTRIBUTE_REPARSE_POINT);
#else
    return false;
#endif
}
void valid_root(const fs::path& p) {
    if (!fs::is_directory(p) || link(p)) throw std::runtime_error("Choose a normal, existing sound pack directory");
}
}
void MappingModel::initialize(const fs::path& p, Json doc, bool saved) {
    manifest_ = p; doc_ = std::move(doc); saved_doc_ = doc_; saved_ = saved;
    undo_.clear(); redo_.clear();
}
void MappingModel::open(const fs::path& p) {
    if (p.filename() != "soundpack.json" && p.filename() != "skin.json") throw std::runtime_error("Select a soundpack.json or legacy skin.json file");
    valid_root(p.parent_path());
    SoundBank::native_sound_pack(p);
    std::ifstream in(p, std::ios::binary); initialize(p, Json::parse(in), true);
}
void MappingModel::create(const fs::path& p) {
    valid_root(p.parent_path());
    if ((p.filename() != "soundpack.json" && p.filename() != "skin.json") || fs::exists(p)) throw std::runtime_error("Select a new soundpack.json that does not exist");
    for(const auto* category : {"keyboard", "mouse"}) {
        const auto directory = p.parent_path() / category;
        fs::create_directory(directory);
        valid_root(directory);
    }
    auto name = p.parent_path().filename().u8string();
    Json doc = {{"schema_version",1},{"id",name},{"name",name},
        {"keyboard",{{"default",group_defaults(Group::keyboard)},{"keys",Json::object()}}},
        {"mouse",{{"default",group_defaults(Group::mouse)},{"buttons",Json::object()}}}};
    initialize(p, std::move(doc), false);
}
std::vector<std::string> MappingModel::files() const {
    std::vector<std::string> result;
    if (!ready()) return result;
    auto root = manifest_.parent_path(); valid_root(root);
    for (auto it = fs::recursive_directory_iterator(root); it != fs::recursive_directory_iterator(); ++it) {
        if (link(it->path())) { it.disable_recursion_pending(); continue; }
        if (it->is_regular_file() && is_audio_file(it->path())) {
            result.push_back(it->path().lexically_relative(root).generic_u8string());
            if (result.size() > 1024) throw std::runtime_error("Too many audio files in sound pack");
        }
    }
    std::sort(result.begin(), result.end()); return result;
}
std::string MappingModel::import_file(const fs::path& source, Group group) {
    if (!ready() || !is_audio_file(source) || !fs::is_regular_file(source) || link(source)) throw std::runtime_error("Select an ordinary supported audio file");
    auto root = manifest_.parent_path(); valid_root(root);
    // Validate before copying; never modify the source or overwrite an existing asset.
    auto pcm = decode_audio(source, pcm_budget);
    if (pcm->size() / 2 > 10u * sample_rate) throw std::runtime_error("A native clip may be at most ten seconds");
    auto dest_dir = root / group_name(group);
    if (!fs::exists(dest_dir)) fs::create_directory(dest_dir);
    valid_root(dest_dir);
    auto dest = dest_dir / source.filename();
    if (fs::exists(dest) && fs::equivalent(dest, source)) return dest.lexically_relative(root).generic_u8string();
    unsigned n = 0;
    while (fs::exists(dest)) dest = dest_dir / fs::u8path(source.stem().u8string() + "-" + std::to_string(++n) + source.extension().u8string());
    fs::copy_file(source, dest, fs::copy_options::none);
    return dest.lexically_relative(root).generic_u8string();
}
std::string MappingModel::import_pack(const fs::path& source, Group group) {
    if (!ready() || !is_mechvibes_zip(source) || !fs::is_regular_file(source) || link(source))
        throw std::runtime_error("Select an ordinary Mechvibes ZIP");
    const auto root = manifest_.parent_path();
    valid_root(root);
    const auto available = 1024 - files().size();
    const auto audio = root / group_name(group);
    fs::create_directories(audio);
    valid_root(audio);
    return unpack_mechvibes_clips(source, audio, available).lexically_relative(root).generic_u8string();
}
MappingModel::Json& MappingModel::entry(const Target& t) {
    auto& group = doc_[group_name(t.group)];
    if (!group.is_object()) group = Json::object();
    if (!group.contains("default")) group["default"] = group_defaults(t.group);
    if (t.id.empty()) return group["default"];
    auto& e = group[map_name(t.group)][t.id];
    if (!e.is_object()) e = Json::object();
    return e;
}
void MappingModel::checkpoint() {
    undo_.push_back(doc_); if (undo_.size() > 40) undo_.erase(undo_.begin()); redo_.clear();
}
void MappingModel::apply(const std::vector<Target>& targets, const std::string& field, const std::string& relative) {
    if (!ready() || targets.empty()) return;
    if (field != "press" && field != "release" && field != "repeat_sound") throw std::runtime_error("Unknown binding property");
    auto list = files();
    if (std::find(list.begin(), list.end(), relative) == list.end()) throw std::runtime_error("Choose a file inside the sound pack");
    if (std::all_of(targets.begin(), targets.end(), [&](const Target& t) {
        return !t.id.empty() && has_layer(t, field) && value(t, field) == relative;
    })) return;
    checkpoint(); for (const auto& t : targets) entry(t)[field] = relative;
}
void MappingModel::randomize(const std::vector<Target>& targets, const std::string& field,
    std::vector<std::string> sounds, bool all_layers) {
    if (!ready() || targets.empty() || sounds.empty()) return;
    if (field != "press" && field != "release" && field != "repeat_sound")
        throw std::runtime_error("Unknown binding property");
    const auto library = files();
    std::sort(sounds.begin(), sounds.end());
    sounds.erase(std::unique(sounds.begin(), sounds.end()), sounds.end());
    for (const auto& sound : sounds)
        if (!std::binary_search(library.begin(), library.end(), sound))
            throw std::runtime_error("Choose a file inside the sound pack");

    std::mt19937 random(std::random_device{}());
    auto keys = targets;
    std::shuffle(keys.begin(), keys.end(), random);
    std::shuffle(sounds.begin(), sounds.end(), random);
    const auto layers = all_layers ? std::vector<std::string>{"press","release","repeat_sound"}
        : std::vector<std::string>{field};
    bool changed = false;
    for (std::size_t i = 0; i < keys.size() && !changed; ++i) {
        const auto& sound = sounds[i % sounds.size()];
        changed = std::any_of(layers.begin(), layers.end(), [&](const auto& layer) {
            return !has_layer(keys[i], layer) || value(keys[i], layer) != sound;
        });
    }
    if (!changed) return;
    checkpoint();
    for (std::size_t i = 0; i < keys.size(); ++i) {
        auto& binding = entry(keys[i]);
        for (const auto& layer : layers) binding[layer] = sounds[i % sounds.size()];
    }
}
bool MappingModel::has_layer(const Target& t, const std::string& field) const {
    const auto group = doc_.find(group_name(t.group));
    if (group == doc_.end()) return false;
    const auto bindings = group->find(map_name(t.group));
    if (bindings == group->end()) return false;
    const auto binding = bindings->find(t.id);
    return binding != bindings->end() && binding->contains(field);
}
void MappingModel::erase_layer(const std::vector<Target>& targets, const std::string& field) {
    if (!ready() || std::none_of(targets.begin(), targets.end(),
        [&](const Target& t) { return has_layer(t, field); })) return;
    checkpoint();
    for (const auto& t : targets) {
        if (!has_layer(t, field)) continue;
        auto& bindings = doc_[group_name(t.group)][map_name(t.group)];
        auto& binding = bindings[t.id];
        binding.erase(field);
        if (binding.empty()) bindings.erase(t.id);
    }
}
void MappingModel::repeat(const std::vector<Target>& targets, bool enabled) {
    if (!ready() || targets.empty()) return;
    checkpoint(); for (const auto& t : targets) entry(t)["repeat"] = enabled;
}
void MappingModel::restore(const std::vector<Target>& targets) {
    if (!ready() || std::none_of(targets.begin(), targets.end(),
        [&](const Target& t) { return overridden(t); })) return;
    checkpoint();
    for (const auto& t : targets) {
        if (t.id.empty()) continue;
        auto it = doc_.find(group_name(t.group));
        if (it != doc_.end() && it->contains(map_name(t.group))) (*it)[map_name(t.group)].erase(t.id);
    }
}
void MappingModel::undo() { if (!undo_.empty()) { redo_.push_back(doc_); doc_ = std::move(undo_.back()); undo_.pop_back(); } }
void MappingModel::redo() { if (!redo_.empty()) { undo_.push_back(doc_); doc_ = std::move(redo_.back()); redo_.pop_back(); } }
bool MappingModel::can_restore_all() const {
    if (!ready()) return false;
    for (const auto group : {Group::keyboard, Group::mouse}) {
        const auto found = doc_.find(group_name(group));
        if (found == doc_.end()) continue;
        const auto bindings = found->find(map_name(group));
        if (bindings != found->end() && !bindings->empty()) return true;
        const auto& defaults = found->at("default");
        if (!defaults.empty() && defaults != group_defaults(group)) return true;
    }
    return false;
}
void MappingModel::restore_all() {
    if (!can_restore_all()) return;
    checkpoint();
    for (const auto group : {Group::keyboard, Group::mouse}) {
        const auto found = doc_.find(group_name(group));
        if (found == doc_.end()) continue;
        (*found)["default"] = group_defaults(group);
        (*found)[map_name(group)] = Json::object();
    }
}
bool MappingModel::overridden(const Target& t) const {
    auto g = doc_.find(group_name(t.group));
    return g != doc_.end() && g->contains(map_name(t.group)) && g->at(map_name(t.group)).contains(t.id);
}
std::string MappingModel::value(const Target& t, const std::string& field) const {
    auto g = doc_.find(group_name(t.group));
    if (g == doc_.end()) return {};
    if (overridden(t)) {
        auto& e = g->at(map_name(t.group)).at(t.id);
        if (e.contains(field)) return e.at(field).is_string() ? e.at(field).get<std::string>() : std::string{};
    }
    if (!g->contains("default")) return {};
    auto& e = g->at("default"); return e.contains(field) && e.at(field).is_string() ? e.at(field).get<std::string>() : std::string{};
}
SoundBank MappingModel::save() {
    if (!ready()) throw std::runtime_error("No sound pack is open");
    valid_root(manifest_.parent_path());
    if (fs::exists(manifest_) && (!saved_ || link(manifest_))) throw std::runtime_error("Manifest was created externally or is a link");
    if (saved_) { std::ifstream existing(manifest_, std::ios::binary); if (Json::parse(existing) != saved_doc_) throw std::runtime_error("Manifest changed externally; reopen it first"); }
    auto temp = manifest_.parent_path() / (".keythock-" + std::to_string(std::chrono::steady_clock::now().time_since_epoch().count()) + ".tmp");
    if (fs::exists(temp)) throw std::runtime_error("Temporary manifest already exists");
    struct Cleanup { fs::path p; ~Cleanup() { std::error_code ec; fs::remove(p, ec); } } cleanup{temp};
    { std::ofstream out(temp, std::ios::binary); out << doc_.dump(2) << '\n'; if (!out) throw std::runtime_error("Cannot write manifest"); }
    auto bank = SoundBank::native_sound_pack(temp); // Validate before replacing the original.
#ifdef _WIN32
    if (!MoveFileExW(temp.c_str(), manifest_.c_str(), MOVEFILE_WRITE_THROUGH | (saved_ ? MOVEFILE_REPLACE_EXISTING : 0))) throw std::runtime_error("Cannot replace manifest");
#else
    fs::rename(temp, manifest_);
#endif
    saved_ = true; saved_doc_ = doc_; return bank;
}
}
