#pragma once

#include <array>
#include <cstdint>
#include <mutex>

#include "key_names.h"

namespace sd {

uint64_t monotonic_now_ms() noexcept;

class InputPoller {
public:
    bool init() noexcept;
    void shutdown() noexcept;

    bool xinput_available() const noexcept {
        std::lock_guard<std::mutex> lock(xinput_mutex_);
        return xinput_get_state_ != nullptr;
    }
    bool is_game_window_foreground() const noexcept;

    bool is_hotkey_pressed(Hotkey hk, uint64_t now_ms) noexcept;

    // Unified interactive capture helper for the overlay panel: returns the first pressed
    // keyboard key or XInput gamepad button (or Hotkey::none()).
    Hotkey poll_any_hotkey() noexcept;

private:
    struct XInputGamepad {
        uint16_t wButtons;
        uint8_t bLeftTrigger;
        uint8_t bRightTrigger;
        int16_t sThumbLX;
        int16_t sThumbLY;
        int16_t sThumbRX;
        int16_t sThumbRY;
    };

    struct XInputState {
        uint32_t dwPacketNumber;
        XInputGamepad Gamepad;
    };

    using XInputGetStateFn = uint32_t(__stdcall*)(uint32_t user_index, XInputState* state);

    uint16_t poll_gamepad_buttons(uint64_t now_ms, bool force_all_slots) noexcept;

    mutable std::mutex xinput_mutex_;
    void* xinput_module_ = nullptr;
    XInputGetStateFn xinput_get_state_ = nullptr;
    std::array<bool, 4> slot_connected_{false, false, false, false};
    std::array<uint64_t, 4> slot_next_retry_ms_{0, 0, 0, 0};
};

} // namespace sd
