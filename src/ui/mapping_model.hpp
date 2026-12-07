#pragma once
#include "assets/sound_bank.hpp"
#include "json.hpp"
#include <vector>

namespace keythock {
struct Target { Group group; std::string id; };
class MappingModel {
public:
    void open(const std::filesystem::path&);
    void create(const std::filesystem::path&);
    bool ready() const { return !manifest_.empty(); }
    bool dirty() const { return ready() && (!saved_ || doc_ != saved_doc_); }
    const std::filesystem::path& manifest() const { return manifest_; }
    std::vector<std::string> files() const;
    std::string import_file(const std::filesystem::path&, Group = Group::keyboard);
    std::string import_pack(const std::filesystem::path&, Group = Group::keyboard);
    void apply(const std::vector<Target>&, const std::string& field, const std::string& relative);
    void randomize(const std::vector<Target>&, const std::string& field,
        std::vector<std::string> sounds, bool all_layers);
    void erase_layer(const std::vector<Target>&, const std::string& field);
    bool has_layer(const Target&, const std::string& field) const;
    void repeat(const std::vector<Target>&, bool);
    void restore(const std::vector<Target>&);
    bool can_restore_all() const;
    void restore_all();
    void undo();
    void redo();
    bool overridden(const Target&) const;
    std::string value(const Target&, const std::string& field) const;
    SoundBank save();
private:
    using Json = nlohmann::json;
    Json& entry(const Target&);
    void checkpoint();
    void initialize(const std::filesystem::path&, Json, bool);
    std::filesystem::path manifest_;
    Json doc_, saved_doc_;
    bool saved_ = false;
    std::vector<Json> undo_, redo_;
};
}
