#include "input/raw_input.hpp"
#include "input/key_id.hpp"
#include "input/repeat_policy.hpp"
#include <windowsx.h>
#include <algorithm>
#include <cstdlib>

namespace keythock {
namespace {
HWND tab_receiver = nullptr;
LRESULT CALLBACK tab_hook(int code, WPARAM message, LPARAM data) {
    if (code == HC_ACTION) {
        const auto& key = *reinterpret_cast<const KBDLLHOOKSTRUCT*>(data);
        if (key.vkCode == VK_TAB) PostMessageW(tab_receiver, tab_input_message, key.flags, 0);
    }
    return CallNextHookEx(nullptr, code, message, data);
}
bool belongs_to(HWND window, HWND root) {
    return window && root && GetAncestor(window, GA_ROOTOWNER) == root;
}
}
bool RawInputSource::start(HWND window) {
    RAWINPUTDEVICE devices[] = {
        {0x01, 0x06, RIDEV_INPUTSINK | RIDEV_DEVNOTIFY, window},
        {0x01, 0x02, RIDEV_INPUTSINK | RIDEV_DEVNOTIFY, window}
    };
    registered_ = RegisterRawInputDevices(devices, 2, sizeof(RAWINPUTDEVICE)) != FALSE;
    if (registered_) {
        tab_receiver = window;
        tab_hook_ = SetWindowsHookExW(WH_KEYBOARD_LL, tab_hook, GetModuleHandleW(nullptr), 0);
    }
    return registered_;
}
void RawInputSource::stop() {
    if (!registered_) return;
    if (tab_hook_) UnhookWindowsHookEx(tab_hook_);
    tab_hook_ = nullptr;
    tab_receiver = nullptr;
    RAWINPUTDEVICE devices[] = {{1, 6, RIDEV_REMOVE, nullptr}, {1, 2, RIDEV_REMOVE, nullptr}};
    RegisterRawInputDevices(devices, 2, sizeof(RAWINPUTDEVICE));
    registered_ = false;
    reset();
}
void RawInputSource::dispatch_tab(DWORD flags, Time now, const InputSoundScope& scope) {
    if (!keyboard_) return;
    constexpr Key tab{0, 0x0f};
    if (flags & LLKHF_UP) {
        core_.up(Group::keyboard, tab, now);
        return;
    }
    const bool alt = (flags & LLKHF_ALTDOWN) != 0;
    const bool editor_active = scope.window && belongs_to(GetForegroundWindow(), scope.window);
    const bool testing = editor_active && scope.typing && GetFocus() == scope.typing;
    if (editor_active && !testing && !alt) return;
    if (testing && before_test_) before_test_();
    auto binding = bank_ ? bank_->binding(Group::keyboard, "Tab") : Binding{"keyboard", "", "", true};
    const bool explicit_repeat = bank_ && bank_->explicit_repeat(Group::keyboard, "Tab").value_or(false);
    if ((!repeat_functions_ && !explicit_repeat) ||
        (!repeat_shortcuts_ && (alt || !shortcut_modifiers_.empty()))) binding.repeat = false;
    core_.down(Group::keyboard, tab, std::move(binding), now);
}
void RawInputSource::reset(){shortcut_modifiers_.clear();quiet_keys_.clear();keyboard_quiet_=false;core_.reset();}
void RawInputSource::repeat_policy(bool functions,bool shortcuts){if(repeat_functions_!=functions||repeat_shortcuts_!=shortcuts){repeat_functions_=functions;repeat_shortcuts_=shortcuts;reset();}}
void RawInputSource::enable(Group group, bool value) {
    auto& flag = group == Group::keyboard ? keyboard_ : mouse_;
    if (flag != value) {
        flag = value;
        core_.reset(group);
        if(group==Group::keyboard){shortcut_modifiers_.clear();quiet_keys_.clear();keyboard_quiet_=false;}
    }
}
bool RawInputSource::enabled(Group group) const { return group == Group::keyboard ? keyboard_ : mouse_; }
void RawInputSource::removed(HANDLE device, Time now) {
    core_.remove_device(reinterpret_cast<std::uintptr_t>(device), now);
    const auto clear_device=[&](auto& keys){
        for(auto it=keys.begin();it!=keys.end();){
            if(it->device==reinterpret_cast<std::uintptr_t>(device))it=keys.erase(it);
            else ++it;
        }
    };
    clear_device(shortcut_modifiers_);
    clear_device(quiet_keys_);
    core_.suppress_repeat(Group::keyboard,!repeat_shortcuts_&&!shortcut_modifiers_.empty(),now);
}
void RawInputSource::dispatch(HRAWINPUT input, Time now, const InputSoundScope& scope) {
    RAWINPUT raw{};
    UINT size = sizeof(raw);
    if (GetRawInputData(input, RID_INPUT, &raw, &size, sizeof(RAWINPUTHEADER)) == UINT(-1)) return;
    if(raw.header.dwType==RIM_TYPEMOUSE && !raw.data.mouse.usButtonFlags) return;
    const bool editor_active=scope.window&&belongs_to(GetForegroundWindow(),scope.window);
    const bool keyboard_test=editor_active&&scope.typing&&GetFocus()==scope.typing;
    const bool keyboard_quiet=editor_active&&!keyboard_test;
    if(keyboard_quiet&&!keyboard_quiet_) core_.reset(Group::keyboard);
    keyboard_quiet_=keyboard_quiet;
    const auto device = reinterpret_cast<std::uintptr_t>(raw.header.hDevice);
    if (raw.header.dwType == RIM_TYPEKEYBOARD && keyboard_) {
        const auto& k = raw.data.keyboard;
        if (tab_hook_ && k.VKey == VK_TAB) return;
        if (k.VKey == 0xff || k.MakeCode == KEYBOARD_OVERRUN_MAKE_CODE) return;
        if (!k.MakeCode && k.VKey != VK_TAB) return;
        unsigned code = k.MakeCode ? k.MakeCode : 0x0f;
        if (k.Flags & RI_KEY_E0) code |= 0x100;
        if (k.Flags & RI_KEY_E1) code |= 0x200;
        // Print Screen can carry an artificial extended Shift prefix.
        if ((k.Flags & RI_KEY_E0) && (k.MakeCode == 0x2a || k.MakeCode == 0x36)) return;
        const Key key{device, code};
        if(shortcut_modifier(code)){
            if(k.Flags&RI_KEY_BREAK)shortcut_modifiers_.erase(key);else shortcut_modifiers_.insert(key);
            core_.suppress_repeat(Group::keyboard,!repeat_shortcuts_&&!shortcut_modifiers_.empty(),now);
        }
        if (k.Flags & RI_KEY_BREAK) {
            quiet_keys_.erase(key);
            core_.up(Group::keyboard, key, now);
        }
        else {
            const bool pause = k.VKey == VK_PAUSE;
            const bool switching_window = k.VKey == VK_TAB && (GetAsyncKeyState(VK_MENU) & 0x8000);
            if(keyboard_quiet && !switching_window){
                // Pause can arrive without a separate key-up packet.
                if(!pause) quiet_keys_.insert(key);
                return;
            }
            if(quiet_keys_.count(key) && !switching_window) return;
            if(keyboard_test&&before_test_) before_test_();
            auto id=pause?std::string("Pause"):physical_id(Group::keyboard,code);
            if (bank_ && k.VKey>=VK_F13 && k.VKey<=VK_F24) {
                const auto extended=function_id(k.VKey-VK_F1+1);
                if (bank_->has_override(Group::keyboard,extended)) id=extended;
            }
            auto binding = bank_ ? bank_->binding(Group::keyboard,id) : Binding{"keyboard", "", "", true};
            const bool explicit_on=bank_&&bank_->explicit_repeat(Group::keyboard,id).value_or(false);
            if (pause || (!repeat_functions_&&!explicit_on&&(function_key(code)||(k.VKey>=VK_F1&&k.VKey<=VK_F24))) || (!repeat_shortcuts_&&!shortcut_modifiers_.empty())) binding.repeat = false;
            if (switching_window && !repeat_shortcuts_) {
                // The system switcher can consume Tab's key-up. Treat each make as a tap.
                core_.up(Group::keyboard, key, now);
                binding.repeat = false;
            }
            core_.down(Group::keyboard, key, std::move(binding), now);
            if (pause || (switching_window && !repeat_shortcuts_)) core_.up(Group::keyboard, key, now);
        }
    } else if (raw.header.dwType == RIM_TYPEMOUSE && mouse_) {
        struct Button { USHORT down, up; unsigned code; };
        constexpr Button buttons[] = {
            {RI_MOUSE_LEFT_BUTTON_DOWN, RI_MOUSE_LEFT_BUTTON_UP, 1},
            {RI_MOUSE_RIGHT_BUTTON_DOWN, RI_MOUSE_RIGHT_BUTTON_UP, 2},
            {RI_MOUSE_MIDDLE_BUTTON_DOWN, RI_MOUSE_MIDDLE_BUTTON_UP, 3},
            {RI_MOUSE_BUTTON_4_DOWN, RI_MOUSE_BUTTON_4_UP, 4},
            {RI_MOUSE_BUTTON_5_DOWN, RI_MOUSE_BUTTON_5_UP, 5}
        };
        const auto flags = raw.data.mouse.usButtonFlags;
        bool mouse_quiet=false, mouse_test=false;
        if(scope.window){
            const auto cursor=GetMessagePos();
            const POINT position{GET_X_LPARAM(cursor),GET_Y_LPARAM(cursor)};
            const auto capture=GetCapture();
            const auto target=capture?capture:WindowFromPoint(position);
            mouse_test=target&&(target==scope.typing||target==scope.click||target==scope.scroll);
            mouse_quiet=!mouse_test&&belongs_to(target,scope.window);
        }
        if(mouse_test&&before_test_) before_test_();
        for (const auto& b : buttons) {
            const Key key{device, b.code};
            if (!mouse_quiet && (flags & b.down)) core_.down(Group::mouse, key, bank_ ? bank_->binding(Group::mouse, physical_id(Group::mouse, b.code)) : Binding{"mouse", "", "", false}, now);
            // An outside click can be released over the editor; keep its release paired.
            if (flags & b.up) core_.up(Group::mouse, key, now);
        }
        if(mouse_quiet) return;
        const int delta = static_cast<SHORT>(raw.data.mouse.usButtonData);
        auto wheel = [&](unsigned positive, unsigned negative) {
            if (!delta || !bank_) return;
            const auto code = delta > 0 ? positive : negative;
            const auto id = physical_id(Group::mouse, code);
            if (!bank_->has_override(Group::mouse, id)) return;
            const auto binding = bank_->binding(Group::mouse, id);
            if (binding.press.empty() && binding.release.empty()) return;
            // A single Raw Input packet can represent several complete wheel detents.
            const int pulses = (std::max)(1, std::abs(delta) / WHEEL_DELTA);
            for (int i = 0; i < pulses; ++i) core_.wheel({device, code}, binding);
        };
        if (flags & RI_MOUSE_WHEEL) wheel(6, 7);
        if (flags & RI_MOUSE_HWHEEL) wheel(9, 8);
    }
}
}
