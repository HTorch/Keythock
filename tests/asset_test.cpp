#include "assets/sound_bank.hpp"
#include "input/key_id.hpp"
#include <chrono>
#include <fstream>
#include <iostream>
#include <stdexcept>

using namespace keythock;
namespace fs = std::filesystem;
void require(bool test, const char* message) { if (!test) throw std::runtime_error(message); }
void write_text(const fs::path& p, const char* data) { std::ofstream file(p, std::ios::binary); file << data; }
void wav(const fs::path& p, int amplitude) {
    std::ofstream file(p, std::ios::binary);
    auto u16 = [&](unsigned x) { file.put(static_cast<char>(x)); file.put(static_cast<char>(x >> 8)); };
    auto u32 = [&](unsigned x) { u16(x); u16(x >> 16); };
    file.write("RIFF",4); u32(36+960); file.write("WAVEfmt ",8); u32(16); u16(1); u16(1);
    u32(48000); u32(96000); u16(2); u16(16); file.write("data",4); u32(960);
    for (unsigned i = 0; i < 480; ++i) u16(amplitude);
}
int main(int argc, char** argv) {
    auto root = fs::current_path() / ("asset-fixture-" + std::to_string(std::chrono::steady_clock::now().time_since_epoch().count()));
    try {
        if (!fs::create_directory(root)) throw std::runtime_error("Fixture directory already exists");
        struct Cleanup { fs::path p; ~Cleanup() { std::error_code ec; fs::remove_all(p, ec); } } cleanup{root};
        wav(root / "a.wav", 4096); wav(root / "b.wav", 8192);
        write_text(root / "skin.json", R"({"schema_version":1,"id":"test","name":"test","keyboard":{"default":{"press":"a.wav","repeat":true},"keys":{"KeyA":{"press":"b.wav","repeat":false},"Backspace":{"release":"b.wav"}}}})");
        auto native = SoundBank::native_skin(root / "skin.json");
        auto def = native.binding(Group::keyboard, "KeyB"), a = native.binding(Group::keyboard, "KeyA");
        require(a.press != def.press && !a.repeat && def.repeat, "Native override/inheritance");
        require(native.clip(a.press)->frames == 480 && native.clip(a.press)->data()[0] == .25f, "WAV PCM");
        require(native.binding(Group::keyboard, "Backspace").release == a.press, "Shared file reference");
        write_text(root / "bad.json", R"({"schema_version":1,"id":"bad","name":"bad","keyboard":{"default":{"press":"../a.wav"}}})");
        bool rejected = false;
        try { SoundBank::native_skin(root / "bad.json"); } catch (const std::exception&) { rejected = true; }
        require(rejected, "Path traversal rejection");
        auto bank = SoundBank::builtin();
        write_text(root / "config.json", R"({"config_version":"2","definition_method":"single","soundpack_type":"Keyboard","audio_file":"a.wav","definitions":{"KeyA":{"timing":[[0,5],[5,10]]},"KeyB":{"timing":[[0,5]]}}})");
        bank.import_mechvibes(root / "config.json");
        a = bank.binding(Group::keyboard, "KeyA");
        auto b = bank.binding(Group::keyboard, "KeyB");
        require(a.press == b.press && a.release != a.press, "V2 clip deduplication");
        require(bank.clip(a.press)->frames == 240 && bank.clip(a.release)->first == 240 && bank.clip(a.press)->pcm == bank.clip(a.release)->pcm, "V2 shared PCM slice");
        write_text(root / "bad.json", R"({"config_version":2,"definition_method":"single","audio_file":"a.wav","definitions":{"KeyA":{"timing":[[0,50]]}}})");
        rejected = false;
        try { bank.import_mechvibes(root / "bad.json"); } catch (const std::exception&) { rejected = true; }
        require(rejected && bank.binding(Group::keyboard, "KeyA").press == a.press, "Atomic rejected import");
        write_text(root / "multi.json", R"({"config_version":2,"definition_method":"multi","soundpack_type":"Mouse","audio_file":"a.wav","defs":{"MouseLeft":{"audio_file":"b.wav"},"MouseRight":{}}})");
        bank.import_mechvibes(root / "multi.json");
        require(bank.clip(bank.binding(Group::mouse, "MouseLeft").press)->data()[0] == .25f, "V2 multi file");
        require(bank.clip(bank.binding(Group::mouse, "MouseRight").press)->data()[0] == .125f, "V2 multi fallback");
        write_text(root / "legacy.json", R"({"key_define_type":"single","version":1,"sound":"a.wav","defines":{"30":[0,5]}})");
        bank.import_mechvibes(root / "legacy.json");
        require(bank.clip(bank.binding(Group::keyboard, "KeyA").press)->frames == 240, "V1 numeric mapping");
        require(physical_id(Group::keyboard, 0x11c) == "NumpadEnter" && physical_id(Group::keyboard, 28) == "Enter", "Physical key distinction");
        if (argc == 3 && std::string_view(argv[1]) == "--default-config") {
            const auto packed = SoundBank::native_skin(fs::path(argv[2]));
            require(packed.override_count(Group::keyboard) == 95 && packed.override_count(Group::mouse) == 2,
                "Bundled Hayyoth definitions");
            const auto check = [&](Group group, const std::string& key, std::size_t frames) {
                const auto* clip = packed.clip(packed.binding(group, key).press);
                require(clip && clip->frames == frames, "Bundled Hayyoth clip length");
            };
            check(Group::keyboard, "KeyA", 8960);
            check(Group::keyboard, "Comma", 8238);
            check(Group::keyboard, "Space", 8088);
            check(Group::keyboard, "AltLeft", 8370);
            check(Group::keyboard, "UnmappedKey", 8960);
            check(Group::mouse, "MouseLeft", 11360);
            check(Group::mouse, "MouseMiddle", 11360);
        } else if (argc == 3) {
            auto hayyoth = SoundBank::builtin();
            hayyoth.import_mechvibes(fs::path(argv[1]));
            hayyoth.import_mechvibes(fs::path(argv[2]));
            require(hayyoth.override_count(Group::keyboard) == 95 && hayyoth.override_count(Group::mouse) == 2, "Hayyoth definition counts");
            require(hayyoth.clip_count() == 7, "Hayyoth distinct clips");
            std::cout << "Hayyoth keyboard and mouse verified\n";
        }
        std::cout << "Asset tests passed\n";
        return 0;
    } catch (const std::exception& error) { std::cerr << error.what() << '\n'; return 1; }
}
