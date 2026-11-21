#pragma once

#include <sml/plugin_api.h>

#include <atomic>
#include <cstdint>
#include <mutex>
#include <string_view>

#include "filter.h"
#include "key_names.h"

namespace sd {

struct Settings {
    std::atomic<bool> enabled{true};
    std::atomic<uint64_t> hotkey_packed{Hotkey::default_bind().pack()};

    mutable std::mutex filter_mutex;
    FilterRules filter = make_default_filter_rules();
    // Bumped on every set_filter so the game thread re-matches names only after a change.
    std::atomic<uint32_t> filter_generation{1};

    Hotkey get_hotkey() const noexcept {
        return Hotkey::unpack(hotkey_packed.load(std::memory_order_relaxed));
    }

    void set_hotkey(Hotkey hk) noexcept {
        hotkey_packed.store(hk.pack(), std::memory_order_relaxed);
    }

    FilterRules copy_filter() const {
        std::lock_guard<std::mutex> lock(filter_mutex);
        return filter;
    }

    void set_filter(FilterRules next) {
        std::lock_guard<std::mutex> lock(filter_mutex);
        filter = std::move(next);
        filter_generation.fetch_add(1u, std::memory_order_release);
    }
};

bool parse_bool(std::string_view text, bool& out_value) noexcept;

void load_settings(const SmlHost* host, Settings& settings);
void save_settings(const SmlHost* host, const Settings& settings);

} // namespace sd
