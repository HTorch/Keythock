#include "core/arbiter.hpp"
#include "input/repeat_policy.hpp"
#include "platform/settings.hpp"
#include <cstdlib>
#include <iostream>
#include <vector>
using namespace keythock;
struct Sink : AudioSink {
    std::vector<Command> events;
    void play(const Command& c) override { events.push_back(c); }
    void stop(Group) override {}
};
#define CHECK(condition) do { if (!(condition)) { std::cerr << "Failed: " #condition << " at " << __LINE__ << '\n'; return EXIT_FAILURE; } } while (false)
int main() {
    Sink sink; Arbiter a(sink);
    constexpr auto k = Group::keyboard, m = Group::mouse;
    const Key A{1, 30}, B{1, 48}, C{2, 30};
    const Binding b{"press", "", "repeat", true};
    a.configure(100, 10, true);
    a.down(k, A, b, 0);
    for (int i = 0; i < 100; ++i) a.down(k, A, b, i);
    CHECK(sink.events.size() == 1 && a.owner(k) == A);
    a.down(k, B, b, 90);
    CHECK(sink.events.size() == 2 && a.owner(k) == A);
    a.tick(100);
    CHECK(sink.events.size() == 2);
    a.completed(k, sink.events.back().generation);
    a.tick(110);
    CHECK(sink.events.back().kind == Kind::repeat && sink.events.back().key == A);
    a.down(k, C, b, 111);
    a.up(k, A, 120);
    CHECK(a.owner(k) == B && a.deadline() == 220);
    a.completed(k, sink.events.back().generation);
    a.tick(1000);
    CHECK(sink.events.back().key == B && a.deadline() == 1010);
    a.down(m, A, {"mouse", "", "", false}, 1001);
    CHECK(!a.owner(m) && a.owner(k) == B);
    auto stale = sink.events.back().generation;
    a.down(m, B, {"mouse", "", "", false}, 1002);
    a.completed(m, stale);
    a.remove_device(1, 1003);
    CHECK(a.owner(k) == C);
    a.reset(); CHECK(!a.owner(k) && !a.deadline());
    a.configure(100, 10, false);
    a.down(k, A, b, 0); a.down(k, B, b, 1); a.up(k, A, 2);
    CHECK(!a.owner(k));
    CHECK(function_key(0x01) && function_key(0x0f) && function_key(0x3a) && function_key(0x2a) && function_key(0x15b));
    CHECK(!function_key(0x0e) && !function_key(0x1e) && !function_key(0x148));
    CHECK(shortcut_modifier(0x38) && !shortcut_modifier(0x2a));
    Settings settings; CHECK(!settings.sound_boost && !settings.mute_all && settings.volume_limit()==100);
    settings.sound_boost=true; settings.keyboard_volume=175; settings.mouse_volume=225; settings.clamp_volumes(); CHECK(settings.keyboard_volume==175 && settings.mouse_volume==200);
    settings.sound_boost=false; settings.clamp_volumes(); CHECK(settings.keyboard_volume==100 && settings.mouse_volume==100);
    a.reset(); a.down(k,A,b,0); a.suppress_repeat(k,true,90); auto count=sink.events.size(); a.tick(1000);
    CHECK(sink.events.size()==count && !a.deadline());
    a.suppress_repeat(k,false,1000); CHECK(a.deadline()==1100); a.tick(1099); CHECK(sink.events.size()==count); a.tick(1100); CHECK(sink.events.size()==count+1);
    CHECK(!settings.random_volume && sink.events.back().gain==1.f);
    a.reset();
    a.randomize_volume(true);
    const Binding click{"press","release","repeat",true};
    for (auto group : {k,m}) {
        float first=0.f;
        bool varied=false;
        for (int i=0;i<16;++i) {
            a.down(group,A,click,0);
            const auto gain=sink.events.back().gain;
            CHECK(gain>=0.5f && gain<=1.f);
            if (!i) first=gain; else varied=varied||gain!=first;
            a.tick(100);
            CHECK(sink.events.back().kind==Kind::repeat && sink.events.back().gain==gain);
            a.up(group,A,101);
            CHECK(sink.events.back().kind==Kind::release && sink.events.back().gain==gain);
        }
        CHECK(varied);
    }
    a.randomize_volume(false);
    a.down(k,A,b,0);
    CHECK(sink.events.back().gain==1.f);
    a.enable_repeat(false);
    const auto before=sink.events.size();
    a.down(k,A,click,0);
    a.tick(1000);
    a.up(k,A,1001);
    CHECK(sink.events.size()==before+2 && sink.events[before].kind==Kind::press &&
        sink.events.back().kind==Kind::release && !a.deadline());
    a.enable_repeat(true);
    a.down(k,A,click,0);
    a.tick(100);
    CHECK(sink.events.back().kind==Kind::repeat);
    // Wheel pulses play on the mouse group without entering the held-key state.
    a.reset(); sink.events.clear();
    const Key wheel_down{3, 7};
    a.wheel(wheel_down, {"wheel-press", "wheel-release", "", true});
    CHECK(sink.events.size()==2);
    CHECK(sink.events[0].kind==Kind::wheel && sink.events[0].group==m && sink.events[0].clip=="wheel-press");
    CHECK(sink.events[1].kind==Kind::wheel && sink.events[1].clip=="wheel-release");
    CHECK(sink.events[0].generation!=sink.events[1].generation && sink.events[0].key==wheel_down);
    CHECK(!a.owner(m) && !a.deadline());
    a.wheel(wheel_down, {"wheel-press", "", "", false});
    CHECK(sink.events.size()==3 && sink.events.back().clip=="wheel-press");
    a.wheel(wheel_down, {"", "wheel-release", "", false});
    CHECK(sink.events.size()==4 && sink.events.back().clip=="wheel-release");
    a.wheel(wheel_down, {"", "", "", false});
    CHECK(sink.events.size()==4);
    // A wheel pulse does not disturb a held mouse button or its repeat ownership.
    a.down(m, A, click, 0);
    CHECK(a.owner(m)==A);
    const auto held_deadline=a.deadline();
    a.wheel(wheel_down, {"wheel-press", "", "", false});
    CHECK(a.owner(m)==A && a.deadline()==held_deadline);
    a.up(m, A, 1);
    CHECK(!a.owner(m) && sink.events.back().kind==Kind::release);
    // Random volume stays within range and is shared by the press and release of one pulse.
    a.randomize_volume(true);
    bool wheel_varied=false; float wheel_first=0.f;
    for(int i=0;i<16;++i){
        a.wheel(wheel_down, {"wheel-press", "wheel-release", "", false});
        const auto first=sink.events[sink.events.size()-2], second=sink.events.back();
        CHECK(first.gain>=0.5f && first.gain<=1.f && first.gain==second.gain);
        if(!i) wheel_first=first.gain; else wheel_varied=wheel_varied||first.gain!=wheel_first;
    }
    CHECK(wheel_varied);
    a.randomize_volume(false);
    a.wheel(wheel_down, {"wheel-press", "", "", false});
    CHECK(sink.events.back().gain==1.f);
    return EXIT_SUCCESS;
}
