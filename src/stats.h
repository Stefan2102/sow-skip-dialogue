#pragma once

#include <atomic>
#include <cstdint>

namespace sd {

struct Stats {
    std::atomic<bool> game_ready_ran{false};
    std::atomic<uint32_t> hooks_active{0};
    std::atomic<uint32_t> hooks_total{1};
    std::atomic<bool> xinput_loaded{false};
    // Set once the presentation detour faulted; skipping stays off for the session.
    std::atomic<bool> faulted{false};

    // Fallback for loaders without SmlHost::ui_overlay_visible: stamped by panel::draw on the
    // render thread (only while this panel is the selected one).
    std::atomic<uint64_t> last_panel_draw_ms{0};
    std::atomic<bool> capturing_bind{false};
};

} // namespace sd
