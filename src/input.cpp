#include "input.h"

#include <windows.h>

namespace sd {

namespace {

constexpr uint64_t kDisconnectedSlotRetryMs = 1000u;

constexpr uint16_t kAllBindableGamepadMask =
    kGamepadDPadUp | kGamepadDPadDown | kGamepadDPadLeft | kGamepadDPadRight | kGamepadStart |
    kGamepadBack | kGamepadLeftThumb | kGamepadRightThumb | kGamepadLeftShoulder |
    kGamepadRightShoulder | kGamepadA | kGamepadB | kGamepadX | kGamepadY;

bool is_bindable_vk(uint32_t vk) noexcept {
    if (vk == VK_LBUTTON || vk == VK_RBUTTON || vk == VK_INSERT || vk == VK_ESCAPE ||
        vk == VK_LWIN || vk == VK_RWIN) {
        return false;
    }
    if (vk == VK_SHIFT || vk == VK_CONTROL || vk == VK_MENU) {
        return false; // Prefer specific L/R variants so capture doesn't double-match.
    }
    return vk >= 0x04u && vk <= 0xFEu;
}

} // namespace

uint64_t monotonic_now_ms() noexcept {
    return static_cast<uint64_t>(GetTickCount64());
}

bool InputPoller::init() noexcept {
    std::lock_guard<std::mutex> lock(xinput_mutex_);
    if (xinput_get_state_ != nullptr) {
        return true;
    }
    static constexpr const wchar_t* kXInputDlls[] = {
        L"xinput1_4.dll",
        L"xinput1_3.dll",
        L"xinput9_1_0.dll",
    };
    for (const wchar_t* name : kXInputDlls) {
        HMODULE mod = LoadLibraryW(name);
        if (mod == nullptr) {
            continue;
        }
        auto fn = reinterpret_cast<XInputGetStateFn>(GetProcAddress(mod, "XInputGetState"));
        if (fn != nullptr) {
            xinput_module_ = mod;
            xinput_get_state_ = fn;
            slot_connected_.fill(false);
            slot_next_retry_ms_.fill(0);
            return true;
        }
        FreeLibrary(mod);
    }
    return false;
}

void InputPoller::shutdown() noexcept {
    std::lock_guard<std::mutex> lock(xinput_mutex_);
    xinput_get_state_ = nullptr;
    if (xinput_module_ != nullptr) {
        FreeLibrary(static_cast<HMODULE>(xinput_module_));
        xinput_module_ = nullptr;
    }
    slot_connected_.fill(false);
    slot_next_retry_ms_.fill(0);
}

bool InputPoller::is_game_window_foreground() const noexcept {
    const HWND fg = GetForegroundWindow();
    if (fg == nullptr) {
        return false;
    }
    DWORD pid = 0;
    GetWindowThreadProcessId(fg, &pid);
    return pid != 0 && pid == GetCurrentProcessId();
}

uint16_t InputPoller::poll_gamepad_buttons(uint64_t now_ms, bool force_all_slots) noexcept {
    std::lock_guard<std::mutex> lock(xinput_mutex_);
    if (xinput_get_state_ == nullptr) {
        return 0u;
    }
    uint16_t combined = 0u;
    for (uint32_t i = 0; i < 4u; ++i) {
        if (!force_all_slots && !slot_connected_[i] && now_ms < slot_next_retry_ms_[i]) {
            continue;
        }
        XInputState state{};
        if (xinput_get_state_(i, &state) == ERROR_SUCCESS) {
            slot_connected_[i] = true;
            combined |= state.Gamepad.wButtons;
        } else {
            slot_connected_[i] = false;
            slot_next_retry_ms_[i] = now_ms + kDisconnectedSlotRetryMs;
        }
    }
    return combined;
}

bool InputPoller::is_hotkey_pressed(Hotkey hk, uint64_t now_ms) noexcept {
    if (hk.kind == HotkeyKind::Keyboard && hk.code != kVkNone && hk.code <= 0xFEu) {
        return (GetAsyncKeyState(static_cast<int>(hk.code)) & 0x8000) != 0;
    }
    if (hk.kind == HotkeyKind::Gamepad && hk.code != kGamepadNone) {
        const uint16_t buttons = poll_gamepad_buttons(now_ms, false);
        return (buttons & static_cast<uint16_t>(hk.code)) != 0u;
    }
    return false;
}

Hotkey InputPoller::poll_any_hotkey() noexcept {
    for (uint32_t vk = 0x04u; vk <= 0xFEu; ++vk) {
        if (!is_bindable_vk(vk)) {
            continue;
        }
        if ((GetAsyncKeyState(static_cast<int>(vk)) & 0x8000) != 0) {
            return Hotkey::keyboard(vk);
        }
    }
    const uint16_t buttons = poll_gamepad_buttons(monotonic_now_ms(), true) & kAllBindableGamepadMask;
    if (buttons != 0u) {
        const uint16_t lowest = static_cast<uint16_t>(buttons & static_cast<uint16_t>(~buttons + 1u));
        return Hotkey::gamepad(lowest);
    }
    return Hotkey::none();
}

} // namespace sd
