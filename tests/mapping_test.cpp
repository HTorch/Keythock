#include "ui/mapping_model.hpp"
#include <chrono>
#include <fstream>
#include <iostream>
using namespace keythock;
namespace fs = std::filesystem;
int main() {
    auto dir = fs::current_path() / ("mapping-fixture-" + std::to_string(std::chrono::steady_clock::now().time_since_epoch().count()));
    if (!fs::create_directory(dir)) return 1;
    struct Cleanup { fs::path p; ~Cleanup(){ std::error_code ec; fs::remove_all(p,ec); } } cleanup{dir};
    // Minimal mono 16-bit WAV containing one sample.
    const unsigned char wav[] = {'R','I','F','F',38,0,0,0,'W','A','V','E','f','m','t',' ',16,0,0,0,1,0,1,0,0x80,0xbb,0,0,0,0x77,1,0,2,0,16,0,'d','a','t','a',2,0,0,0,0,0};
    { std::ofstream out(dir/"tone.wav",std::ios::binary); out.write(reinterpret_cast<const char*>(wav),sizeof(wav)); }
    try {
        MappingModel m; m.create(dir/"skin.json");
        if(!fs::is_directory(dir/"keyboard") || !fs::is_directory(dir/"mouse")) return 19;
        if(m.import_file(dir/"tone.wav",Group::keyboard)!="keyboard/tone.wav" ||
           m.import_file(dir/"tone.wav",Group::mouse)!="mouse/tone.wav" ||
           !fs::is_regular_file(dir/"tone.wav") ||
           !fs::is_regular_file(dir/"keyboard"/"tone.wav") ||
           !fs::is_regular_file(dir/"mouse"/"tone.wav")) return 20;
        std::vector<Target> selected{{Group::keyboard,"KeyA"},{Group::keyboard,"KeyB"}};
        m.apply(selected,"press","tone.wav"); m.repeat(selected,false);
        auto bank=m.save();
        if (bank.binding(Group::keyboard,"KeyA").repeat || bank.binding(Group::keyboard,"KeyB").press != bank.binding(Group::keyboard,"KeyA").press) return 2;
        m.apply(selected,"release","tone.wav");
        m.erase_layer(selected,"release");
        if (m.has_layer(selected[0],"release") || !m.has_layer(selected[0],"press")) return 8;
        m.undo();
        if (!m.has_layer(selected[0],"release") || !m.has_layer(selected[1],"release")) return 9;
        m.redo();
        if (m.has_layer(selected[0],"release") || m.has_layer(selected[1],"release")) return 10;
        m.restore(selected); if (m.overridden(selected[0])) return 3;
        m.undo(); if (!m.overridden(selected[0])) return 4;
        m.redo(); if (m.overridden(selected[0])) return 5;
        m.save(); MappingModel reopened; reopened.open(dir/"skin.json"); if (reopened.overridden(selected[0])) return 6;
        const Target keyboard_default{Group::keyboard,""}, mouse_default{Group::mouse,""};
        if(reopened.can_restore_all()) return 11;
        reopened.apply({keyboard_default,mouse_default},"press","tone.wav");
        reopened.repeat({keyboard_default},false);
        reopened.repeat({mouse_default},true);
        reopened.apply(selected,"release","tone.wav");
        reopened.restore({selected[0]});
        if(reopened.overridden(selected[0]) || !reopened.overridden(selected[1]) ||
           reopened.value(keyboard_default,"press")!="tone.wav") return 12;
        reopened.restore_all();
        auto reset=reopened.save();
        if(reopened.can_restore_all() || reset.override_count(Group::keyboard) ||
           reset.binding(Group::keyboard,"KeyA").press!="keyboard" || !reset.binding(Group::keyboard,"KeyA").repeat ||
           reset.binding(Group::mouse,"MouseLeft").press!="mouse" || reset.binding(Group::mouse,"MouseLeft").repeat ||
           !fs::is_regular_file(dir/"tone.wav")) return 13;
        reopened.undo();
        if(!reopened.can_restore_all() || reopened.value(mouse_default,"press")!="tone.wav" ||
           reopened.value(selected[1],"release")!="tone.wav") return 14;
        fs::copy_file(dir/"tone.wav",dir/"second.wav");
        reopened.randomize(selected,"repeat_sound",{"tone.wav","second.wav"},false);
        if(reopened.has_layer(selected[0],"press") || reopened.has_layer(selected[0],"release") ||
           reopened.value(selected[0],"repeat_sound")==reopened.value(selected[1],"repeat_sound")) return 15;
        reopened.undo();
        if(reopened.has_layer(selected[0],"repeat_sound") || reopened.has_layer(selected[1],"repeat_sound")) return 16;
        reopened.randomize(selected,"release",{"tone.wav","second.wav"},true);
        for(const auto& key:selected){
            const auto sound=reopened.value(key,"press");
            if((sound!="tone.wav"&&sound!="second.wav") || reopened.value(key,"release")!=sound ||
                reopened.value(key,"repeat_sound")!=sound) return 17;
        }
        reopened.undo();
        if(reopened.has_layer(selected[0],"press") || reopened.has_layer(selected[0],"repeat_sound") ||
           reopened.value(selected[1],"release")!="tone.wav") return 18;
        const auto modern_dir=dir/"modern";
        fs::create_directory(modern_dir);
        MappingModel modern;
        modern.create(modern_dir/"soundpack.json");
        modern.save();
        MappingModel modern_reopened;
        modern_reopened.open(modern_dir/"soundpack.json");
        if(!modern_reopened.ready() || !fs::is_directory(modern_dir/"keyboard") ||
           !fs::is_directory(modern_dir/"mouse")) return 19;
        std::cout << "Mapping tests passed\n"; return 0;
    } catch (const std::exception& e) { std::cerr << e.what() << '\n'; return 7; }
}
