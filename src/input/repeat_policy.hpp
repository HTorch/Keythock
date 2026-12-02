#pragma once
namespace keythock {
inline constexpr bool shortcut_modifier(unsigned scan) {
    return scan==0x1d || scan==0x11d || scan==0x38 || scan==0x138 || scan==0x15b || scan==0x15c;
}
inline constexpr bool function_key(unsigned scan) {
    return shortcut_modifier(scan) || scan==0x01 || scan==0x0f || scan==0x2a || scan==0x36 || scan==0x3a ||
        (scan>=0x3b && scan<=0x46) || scan==0x57 || scan==0x58 || (scan>=0x64 && scan<=0x6f) ||
        scan==0x137 || scan==0x15d || scan==0x245 || scan==0x21d || scan==0x70 || scan==0x79 || scan==0x7b;
}
}
