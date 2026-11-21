#pragma once

#include <sml/plugin_api.h>

#include "config.h"
#include "input.h"
#include "stats.h"

namespace sd::hooks {

void install(const SmlHost* host, Settings& settings, Stats& stats);
void shutdown(const SmlHost* host) noexcept;

// Shared input poller access for panel keybind capture (render thread calls
// poll_any_keyboard_vk / poll_any_gamepad_button only while capturing_bind is true).
InputPoller& input_poller() noexcept;

} // namespace sd::hooks
