#include "json.hpp"
#include <filesystem>
#include <fstream>
#include <iostream>
#include <map>
#include <set>
#include <string>

// Every shipped UI language must translate the same keys as the English catalog.
int main(int argc, char** argv) {
    namespace fs = std::filesystem;
    if (argc != 2) { std::cerr << "usage: keythock_locale_tests <locales directory>\n"; return 2; }
    const fs::path dir = fs::u8path(argv[1]);
    std::map<std::string, nlohmann::json> catalogs;
    for (const auto& entry : fs::directory_iterator(dir)) {
        if (entry.path().extension() != ".json") continue;
        std::ifstream in(entry.path(), std::ios::binary);
        auto catalog = nlohmann::json::parse(in, nullptr, false);
        if (!catalog.is_object()) { std::cerr << "Invalid catalog: " << entry.path().string() << '\n'; return 1; }
        catalogs.emplace(entry.path().stem().string(), std::move(catalog));
    }
    const std::set<std::string> expected{"de","en","es","fr","id","it","ja","ko","pt","ru","tr","vi","zh-Hans","zh-Hant"};
    std::set<std::string> found;
    for (const auto& [name, catalog] : catalogs) found.insert(name);
    if (found != expected) { std::cerr << "Unexpected set of locale catalogs\n"; return 1; }
    int failures = 0;
    const auto& english = catalogs.at("en");
    for (const auto& required : {"Could not create the Keythock window.",
             "Could not start audio playback. Check that an audio output device is available.",
             "Could not start keyboard and mouse input monitoring.",
             "Keythock by HTorch · Always free · If you paid, ask for a refund",
             "Default", "Keyboard", "Mouse", "Error code:",
             "Settings not saved. Check folder permissions, then retry.", "Retry Save",
             "Startup is set for another copy. Turn it off in that copy first."}) {
        if (!english.contains(required)) { std::cerr << "en is missing: " << required << '\n'; ++failures; }
    }
    for (const auto& [name, catalog] : catalogs) {
        for (const auto& [key, value] : english.items()) {
            if (!catalog.contains(key)) { std::cerr << name << " is missing: " << key << '\n'; ++failures; continue; }
            const auto& translated = catalog.at(key);
            if (!translated.is_string() || translated.get<std::string>().empty()) {
                std::cerr << name << " has an empty translation: " << key << '\n'; ++failures;
            }
        }
        for (const auto& [key, value] : catalog.items())
            if (!english.contains(key)) { std::cerr << name << " has an unknown key: " << key << '\n'; ++failures; }
    }
    if (failures) return 1;
    std::cout << "Locale catalogs are complete for " << catalogs.size() << " languages\n";
    return 0;
}
