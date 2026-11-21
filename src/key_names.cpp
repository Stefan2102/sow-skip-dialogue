#include "key_names.h"

#include <array>
#include <cctype>
#include <charconv>
#include <cstdio>

namespace sd {

namespace {

struct NamedVk {
    uint32_t vk;
    const char* name;
};

constexpr std::array<NamedVk, 33> kNamedVks = {{
    {kVkNone, "None"},
    {0x04u, "MouseMiddle"},
    {0x05u, "Mouse4"},
    {0x06u, "Mouse5"},
    {0x08u, "Backspace"},
    {0x09u, "Tab"},
    {0x0Du, "Enter"},
    {0x10u, "Shift"},
    {0x11u, "Ctrl"},
    {0x12u, "Alt"},
    {0x14u, "CapsLock"},
    {0x1Bu, "Escape"},
    {0x20u, "Space"},
    {0x21u, "PageUp"},
    {0x22u, "PageDown"},
    {0x23u, "End"},
    {0x24u, "Home"},
    {0x25u, "Left"},
    {0x26u, "Up"},
    {0x27u, "Right"},
    {0x28u, "Down"},
    {0x2Du, "Insert"},
    {0x2Eu, "Delete"},
    {0xA0u, "LShift"},
    {0xA1u, "RShift"},
    {0xA2u, "LCtrl"},
    {0xA3u, "RCtrl"},
    {0xA4u, "LAlt"},
    {0xA5u, "RAlt"},
    {0xBAu, "Semicolon"},
    {0xC0u, "Grave"},
    {0xDBu, "LBracket"},
    {0xDDu, "RBracket"},
}};

struct NamedGamepadButton {
    uint16_t mask;
    const char* name;
};

constexpr std::array<NamedGamepadButton, 15> kGamepadButtons = {{
    {kGamepadNone, "None"},
    {kGamepadA, "A"},
    {kGamepadB, "B"},
    {kGamepadX, "X"},
    {kGamepadY, "Y"},
    {kGamepadLeftShoulder, "LB"},
    {kGamepadRightShoulder, "RB"},
    {kGamepadBack, "Back"},
    {kGamepadStart, "Start"},
    {kGamepadLeftThumb, "LS"},
    {kGamepadRightThumb, "RS"},
    {kGamepadDPadUp, "DPadUp"},
    {kGamepadDPadDown, "DPadDown"},
    {kGamepadDPadLeft, "DPadLeft"},
    {kGamepadDPadRight, "DPadRight"},
}};

constexpr std::array<NamedGamepadButton, 11> kGamepadAliases = {{
    {kGamepadA, "Cross"},
    {kGamepadB, "Circle"},
    {kGamepadX, "Square"},
    {kGamepadY, "Triangle"},
    {kGamepadLeftShoulder, "L1"},
    {kGamepadRightShoulder, "R1"},
    {kGamepadLeftThumb, "L3"},
    {kGamepadRightThumb, "R3"},
    {kGamepadBack, "Select"},
    {kGamepadBack, "View"},
    {kGamepadStart, "Options"},
}};

std::string_view trim_ascii(std::string_view sv) noexcept {
    while (!sv.empty() && std::isspace(static_cast<unsigned char>(sv.front())) != 0) {
        sv.remove_prefix(1);
    }
    while (!sv.empty() && std::isspace(static_cast<unsigned char>(sv.back())) != 0) {
        sv.remove_suffix(1);
    }
    return sv;
}

bool equals_ci(std::string_view a, std::string_view b) noexcept {
    if (a.size() != b.size()) {
        return false;
    }
    for (std::size_t i = 0; i < a.size(); ++i) {
        if (std::tolower(static_cast<unsigned char>(a[i])) !=
            std::tolower(static_cast<unsigned char>(b[i]))) {
            return false;
        }
    }
    return true;
}

bool starts_with_ci(std::string_view text, std::string_view prefix) noexcept {
    return text.size() >= prefix.size() && equals_ci(text.substr(0, prefix.size()), prefix);
}

bool parse_uint(std::string_view sv, uint32_t& out) noexcept {
    int base = 10;
    if (sv.size() > 2 && sv[0] == '0' && (sv[1] == 'x' || sv[1] == 'X')) {
        sv.remove_prefix(2);
        base = 16;
    }
    if (sv.empty()) {
        return false;
    }
    uint32_t value = 0;
    const auto [ptr, ec] = std::from_chars(sv.data(), sv.data() + sv.size(), value, base);
    if (ec != std::errc{} || ptr != sv.data() + sv.size()) {
        return false;
    }
    out = value;
    return true;
}

} // namespace

std::string format_vk(uint32_t vk) {
    for (const auto& entry : kNamedVks) {
        if (entry.vk == vk) {
            return entry.name;
        }
    }
    if ((vk >= '0' && vk <= '9') || (vk >= 'A' && vk <= 'Z')) {
        return std::string(1, static_cast<char>(vk));
    }
    if (vk >= 0x70u && vk <= 0x87u) {
        return "F" + std::to_string(vk - 0x70u + 1u);
    }
    if (vk >= 0x60u && vk <= 0x69u) {
        return "Num" + std::to_string(vk - 0x60u);
    }
    char buf[16]{};
    std::snprintf(buf, sizeof(buf), "0x%02X", vk & 0xFFu);
    return buf;
}

bool parse_vk(std::string_view text, uint32_t& out_vk) {
    const std::string_view sv = trim_ascii(text);
    if (sv.empty()) {
        return false;
    }
    for (const auto& entry : kNamedVks) {
        if (equals_ci(sv, entry.name)) {
            out_vk = entry.vk;
            return true;
        }
    }
    if (equals_ci(sv, "Esc")) {
        out_vk = 0x1Bu;
        return true;
    }
    if (equals_ci(sv, "Return")) {
        out_vk = 0x0Du;
        return true;
    }
    if (sv.size() == 1) {
        const unsigned char c = static_cast<unsigned char>(sv[0]);
        if (c >= '0' && c <= '9') {
            out_vk = c;
            return true;
        }
        const unsigned char up = static_cast<unsigned char>(std::toupper(c));
        if (up >= 'A' && up <= 'Z') {
            out_vk = up;
            return true;
        }
    }
    if (sv.size() >= 2 && (sv[0] == 'F' || sv[0] == 'f')) {
        uint32_t n = 0;
        if (parse_uint(sv.substr(1), n) && n >= 1u && n <= 24u) {
            out_vk = 0x70u + (n - 1u);
            return true;
        }
    }
    if (sv.size() == 4 && equals_ci(sv.substr(0, 3), "Num") && sv[3] >= '0' && sv[3] <= '9') {
        out_vk = 0x60u + static_cast<uint32_t>(sv[3] - '0');
        return true;
    }
    uint32_t raw = 0;
    if (parse_uint(sv, raw) && raw <= 0xFEu) {
        out_vk = raw;
        return true;
    }
    return false;
}

std::string format_gamepad_button(uint16_t mask) {
    for (const auto& opt : kGamepadButtons) {
        if (opt.mask == mask) {
            return opt.name;
        }
    }
    char buf[16]{};
    std::snprintf(buf, sizeof(buf), "0x%04X", static_cast<unsigned>(mask));
    return buf;
}

bool parse_gamepad_button(std::string_view text, uint16_t& out_mask) {
    const std::string_view sv = trim_ascii(text);
    if (sv.empty()) {
        return false;
    }
    for (const auto& opt : kGamepadButtons) {
        if (equals_ci(sv, opt.name)) {
            out_mask = opt.mask;
            return true;
        }
    }
    for (const auto& alias : kGamepadAliases) {
        if (equals_ci(sv, alias.name)) {
            out_mask = alias.mask;
            return true;
        }
    }
    uint32_t raw = 0;
    if (parse_uint(sv, raw) && raw <= 0xFFFFu) {
        out_mask = static_cast<uint16_t>(raw);
        return true;
    }
    return false;
}

std::string format_hotkey(Hotkey hk) {
    if (hk.kind == HotkeyKind::Keyboard && hk.code != kVkNone) {
        return format_vk(hk.code);
    }
    if (hk.kind == HotkeyKind::Gamepad && hk.code != kGamepadNone) {
        return "Gamepad:" + format_gamepad_button(static_cast<uint16_t>(hk.code));
    }
    return "None";
}

bool parse_hotkey(std::string_view text, Hotkey& out_hk) {
    const std::string_view sv = trim_ascii(text);
    if (sv.empty()) {
        return false;
    }
    if (equals_ci(sv, "None")) {
        out_hk = Hotkey::none();
        return true;
    }
    if (starts_with_ci(sv, "Gamepad:")) {
        uint16_t mask = 0;
        if (!parse_gamepad_button(sv.substr(8), mask)) {
            return false;
        }
        out_hk = Hotkey::gamepad(mask);
        return true;
    }
    if (starts_with_ci(sv, "Pad:")) {
        uint16_t mask = 0;
        if (!parse_gamepad_button(sv.substr(4), mask)) {
            return false;
        }
        out_hk = Hotkey::gamepad(mask);
        return true;
    }
    uint32_t vk = 0;
    if (!parse_vk(sv, vk)) {
        return false;
    }
    out_hk = Hotkey::keyboard(vk);
    return true;
}

} // namespace sd
