#include <sml/plugin_api.h>

#include "config.h"
#include "guard.h"
#include "hooks.h"
#include "panel.h"
#include "stats.h"

namespace {

const SmlHost* g_host = nullptr;
sd::Settings g_settings{};
sd::Stats g_stats{};

// Each entry point runs under SEH + try/catch so a fault is logged and contained here; the
// loader's own guard stays the last line of defence.
void log_entry_fault(const char* where, sd::GuardResult result, unsigned long code) noexcept {
    if (g_host == nullptr || g_host->log == nullptr) {
        return;
    }
    if (result == sd::GuardResult::SehException) {
        g_host->log(g_host, SML_LOG_ERROR, "%s faulted (exception 0x%08lX)", where, code);
    } else {
        g_host->log(g_host, SML_LOG_ERROR, "%s threw a C++ exception", where);
    }
}

bool load_body(void* /*ctx*/) {
    try {
        g_host->log(g_host, SML_LOG_INFO,
                    "Loading Skip Dialogue (game %u.%u.%u.%u, loader %u.%u.%u)",
                    g_host->game_version.major, g_host->game_version.minor,
                    g_host->game_version.build, g_host->game_version.revision,
                    g_host->loader_version.major, g_host->loader_version.minor,
                    g_host->loader_version.build);
        sd::load_settings(g_host, g_settings);
        sd::panel::register_panel(g_host, g_settings, g_stats);
        return true;
    } catch (...) {
        return false;
    }
}

bool game_ready_body(void* /*ctx*/) {
    try {
        sd::hooks::install(g_host, g_settings, g_stats);
        return true;
    } catch (...) {
        return false;
    }
}

bool shutdown_body(void* /*ctx*/) {
    sd::hooks::shutdown(g_host);
    return true;
}

} // namespace

SML_EXPORT const SmlPluginInfo* sml_plugin_info(void) {
    static const SmlPluginInfo info = {
        SML_API_VERSION,
        "Skip Dialogue",
        "1.0.0",
        "sow-skip-dialogue",
        "Safely skip Nemesis captain speeches and dialogues on keypress",
    };
    return &info;
}

SML_EXPORT bool sml_plugin_load(const SmlHost* host) {
    if (host == nullptr) {
        return false;
    }
    g_host = host;
    unsigned long code = 0;
    const sd::GuardResult result = sd::guarded_call(&load_body, nullptr, &code);
    if (result != sd::GuardResult::Ok) {
        log_entry_fault("sml_plugin_load", result, code);
        return false; // nothing hooked yet; the loader unloads us cleanly
    }
    return true;
}

SML_EXPORT void sml_plugin_event(SmlEvent event) {
    if (g_host == nullptr) {
        return;
    }
    sd::GuardedBody body = nullptr;
    const char* where = nullptr;
    if (event == SML_EVENT_GAME_READY) {
        body = &game_ready_body;
        where = "SML_EVENT_GAME_READY";
    } else if (event == SML_EVENT_SHUTDOWN) {
        body = &shutdown_body;
        where = "SML_EVENT_SHUTDOWN";
    } else {
        return;
    }
    unsigned long code = 0;
    const sd::GuardResult result = sd::guarded_call(body, nullptr, &code);
    if (result != sd::GuardResult::Ok) {
        g_stats.faulted.store(true, std::memory_order_release);
        log_entry_fault(where, result, code);
    }
}
