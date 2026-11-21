#pragma once

#include <cstdint>
#include <string>
#include <string_view>

namespace sd {

inline constexpr uint32_t kVkNone = 0x00u;
inline constexpr uint32_t kDefaultKeyboardVk = 0x20u; // VK_SPACE

inline constexpr uint16_t kGamepadNone = 0x0000u;
inline constexpr uint16_t kGamepadDPadUp = 0x0001u;
inline constexpr uint16_t kGamepadDPadDown = 0x0002u;
inline constexpr uint16_t kGamepadDPadLeft = 0x0004u;
inline constexpr uint16_t kGamepadDPadRight = 0x0008u;
inline constexpr uint16_t kGamepadStart = 0x0010u;
inline constexpr uint16_t kGamepadBack = 0x0020u;
inline constexpr uint16_t kGamepadLeftThumb = 0x0040u;
inline constexpr uint16_t kGamepadRightThumb = 0x0080u;
inline constexpr uint16_t kGamepadLeftShoulder = 0x0100u;
inline constexpr uint16_t kGamepadRightShoulder = 0x0200u;
inline constexpr uint16_t kGamepadA = 0x1000u;
inline constexpr uint16_t kGamepadB = 0x2000u;
inline constexpr uint16_t kGamepadX = 0x4000u;
inline constexpr uint16_t kGamepadY = 0x8000u;

enum class HotkeyKind : uint32_t {
    None = 0,
    Keyboard = 1,
    Gamepad = 2,
};

struct Hotkey {
    HotkeyKind kind = HotkeyKind::Keyboard;
    uint32_t code = kDefaultKeyboardVk;

    static constexpr Hotkey none() noexcept { return {HotkeyKind::None, 0u}; }
    static constexpr Hotkey keyboard(uint32_t vk) noexcept {
        return vk == kVkNone ? none() : Hotkey{HotkeyKind::Keyboard, vk};
    }
    static constexpr Hotkey gamepad(uint16_t mask) noexcept {
        return mask == kGamepadNone ? none() : Hotkey{HotkeyKind::Gamepad, mask};
    }
    static constexpr Hotkey default_bind() noexcept { return keyboard(kDefaultKeyboardVk); }

    constexpr uint64_t pack() const noexcept {
        return (static_cast<uint64_t>(kind) << 32) | static_cast<uint64_t>(code);
    }
    static constexpr Hotkey unpack(uint64_t packed) noexcept {
        const auto k = static_cast<HotkeyKind>(packed >> 32);
        const auto c = static_cast<uint32_t>(packed & 0xFFFFFFFFu);
        if (k == HotkeyKind::Keyboard) {
            return keyboard(c);
        }
        if (k == HotkeyKind::Gamepad) {
            return gamepad(static_cast<uint16_t>(c));
        }
        return none();
    }

    constexpr bool operator==(const Hotkey&) const noexcept = default;
};

std::string format_vk(uint32_t vk);
bool parse_vk(std::string_view text, uint32_t& out_vk);

std::string format_gamepad_button(uint16_t mask);
bool parse_gamepad_button(std::string_view text, uint16_t& out_mask);

std::string format_hotkey(Hotkey hk);
bool parse_hotkey(std::string_view text, Hotkey& out_hk);

} // namespace sd
