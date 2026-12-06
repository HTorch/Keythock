#pragma once
#include <windows.h>
#include "core/arbiter.hpp"
#include "assets/sound_bank.hpp"
#include <set>
#include <functional>

namespace keythock {
constexpr UINT tab_input_message = WM_APP + 4;
struct InputSoundScope {
    HWND window = nullptr;
    HWND typing = nullptr, click = nullptr, scroll = nullptr;
};
class RawInputSource {
public:
    explicit RawInputSource(Arbiter& core, std::function<void()> before_test = {})
        : core_(core), before_test_(std::move(before_test)) {}
    bool start(HWND window);
    void stop();
    void dispatch(HRAWINPUT input, Time now, const InputSoundScope& scope);
    void dispatch_tab(DWORD flags, Time now, const InputSoundScope& scope);
    void removed(HANDLE device, Time now);
    void enable(Group group, bool enabled);
    bool enabled(Group group) const;
    void reset();
    void repeat_policy(bool functions,bool shortcuts);
    void set_bank(std::shared_ptr<const SoundBank> bank) { bank_ = std::move(bank); }
private:
    Arbiter& core_;
    std::function<void()> before_test_;
    bool registered_ = false;
    HHOOK tab_hook_ = nullptr;
    bool keyboard_ = true, mouse_ = true;
    bool repeat_functions_=false, repeat_shortcuts_=false;
    bool keyboard_quiet_=false;
    std::set<Key> shortcut_modifiers_;
    std::set<Key> quiet_keys_;
    std::shared_ptr<const SoundBank> bank_;
};
}
