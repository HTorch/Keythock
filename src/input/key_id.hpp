#pragma once
#include "core/arbiter.hpp"
#include <string>

namespace keythock {
inline std::string function_id(unsigned number) { return "F" + std::to_string(number); }
inline std::string physical_id(Group g, unsigned scan) {
    if (g == Group::mouse) {
        switch (scan) {
            case 1: return "MouseLeft"; case 2: return "MouseRight"; case 3: return "MouseMiddle";
            case 4: return "MouseBack"; case 5: return "MouseForward";
            case 6: return "MouseWheelUp"; case 7: return "MouseWheelDown";
            case 8: return "MouseWheelLeft"; case 9: return "MouseWheelRight";
        }
    } else {
        static const char* const keys[] = {
            "", "Escape", "Digit1", "Digit2", "Digit3", "Digit4", "Digit5", "Digit6", "Digit7", "Digit8", "Digit9", "Digit0", "Minus", "Equal", "Backspace", "Tab",
            "KeyQ", "KeyW", "KeyE", "KeyR", "KeyT", "KeyY", "KeyU", "KeyI", "KeyO", "KeyP", "BracketLeft", "BracketRight", "Enter", "ControlLeft", "KeyA", "KeyS",
            "KeyD", "KeyF", "KeyG", "KeyH", "KeyJ", "KeyK", "KeyL", "Semicolon", "Quote", "Backquote", "ShiftLeft", "Backslash", "KeyZ", "KeyX", "KeyC", "KeyV",
            "KeyB", "KeyN", "KeyM", "Comma", "Period", "Slash", "ShiftRight", "NumpadMultiply", "AltLeft", "Space", "CapsLock", "F1", "F2", "F3", "F4", "F5",
            "F6", "F7", "F8", "F9", "F10", "NumLock", "ScrollLock", "Numpad7", "Numpad8", "Numpad9", "NumpadSubtract", "Numpad4", "Numpad5", "Numpad6", "NumpadAdd", "Numpad1",
            "Numpad2", "Numpad3", "Numpad0", "NumpadDecimal", "", "", "IntlBackslash", "F11", "F12"
        };
        if (scan < sizeof(keys)/sizeof(keys[0]) && keys[scan][0]) return keys[scan];
        switch (scan) {
            case 0x11c: return "NumpadEnter"; case 0x11d: return "ControlRight"; case 0x135: return "NumpadDivide";
            case 0x137: return "PrintScreen"; case 0x138: return "AltRight"; case 0x147: return "Home";
            case 0x148: return "ArrowUp"; case 0x149: return "PageUp"; case 0x14b: return "ArrowLeft";
            case 0x14d: return "ArrowRight"; case 0x14f: return "End"; case 0x150: return "ArrowDown";
            case 0x151: return "PageDown"; case 0x152: return "Insert"; case 0x153: return "Delete";
            case 0x15b: return "MetaLeft"; case 0x15c: return "MetaRight"; case 0x15d: return "ContextMenu";
            case 0x245: case 0x21d: return "Pause"; case 0x70: return "KanaMode"; case 0x73: return "IntlRo";
            case 0x79: return "Convert"; case 0x7b: return "NonConvert"; case 0x7d: return "IntlYen";
        }
    }
    return "Scan" + std::to_string(scan);
}
}
