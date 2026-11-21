#include "panel.h"

#include <imgui.h>
#include <windows.h>

#include <string>

#include "guard.h"
#include "hooks.h"
#include "input.h"
#include "key_names.h"

static_assert(SML_IMGUI_VERSION == IMGUI_VERSION_NUM,
              "sow-skip-dialogue must compile the exact Dear ImGui version vendored by "
              "sow-modloader");

namespace sd::panel {

namespace {

struct PanelContext {
    const SmlHost* host = nullptr;
    Settings* settings = nullptr;
    Stats* stats = nullptr;
    bool imgui_ready = false;
    bool faulted = false; // draw body faulted once; only a static notice is drawn after
    bool capturing = false;
    uint64_t capture_start_ms = 0;
};

PanelContext g_ctx{};

constexpr uint64_t kCaptureArmDelayMs = 150u;
constexpr uint64_t kCaptureTimeoutMs = 8000u;

bool ensure_imgui(const SmlHost* host) noexcept {
    if (g_ctx.imgui_ready) {
        return true;
    }
    if (host == nullptr || !SML_HOST_HAS(host, ui_imgui_context)) {
        return false;
    }
    void* context = nullptr;
    SmlUiAllocFn alloc = nullptr;
    SmlUiFreeFn free_fn = nullptr;
    void* user = nullptr;
    if (host->ui_imgui_context(host, &context, &alloc, &free_fn, &user) != SML_OK) {
        return false;
    }
    ImGui::SetCurrentContext(static_cast<ImGuiContext*>(context));
    ImGui::SetAllocatorFunctions(alloc, free_fn, user);
    g_ctx.imgui_ready = true;
    return true;
}

void tooltip(const char* text) {
    if (ImGui::IsItemHovered(ImGuiHoveredFlags_DelayShort)) {
        ImGui::BeginTooltip();
        ImGui::PushTextWrapPos(ImGui::GetFontSize() * 34.0f);
        ImGui::TextUnformatted(text);
        ImGui::PopTextWrapPos();
        ImGui::EndTooltip();
    }
}

void set_capturing(bool active, uint64_t now_ms) noexcept {
    g_ctx.capturing = active;
    g_ctx.capture_start_ms = now_ms;
    if (g_ctx.stats != nullptr) {
        g_ctx.stats->capturing_bind.store(active, std::memory_order_release);
    }
}

void draw_body(const SmlHost* host) {
    if (!ensure_imgui(host) || g_ctx.settings == nullptr || g_ctx.stats == nullptr) {
        return;
    }

    const uint64_t now_ms = monotonic_now_ms();
    g_ctx.stats->last_panel_draw_ms.store(now_ms, std::memory_order_release);

    Settings& settings = *g_ctx.settings;
    Stats& stats = *g_ctx.stats;

    if (g_ctx.capturing && !stats.capturing_bind.load(std::memory_order_acquire)) {
        g_ctx.capturing = false;
    }

    if (g_ctx.capturing) {
        if ((GetAsyncKeyState(VK_ESCAPE) & 0x8000) != 0 ||
            (now_ms - g_ctx.capture_start_ms) > kCaptureTimeoutMs) {
            set_capturing(false, now_ms);
        } else if ((now_ms - g_ctx.capture_start_ms) >= kCaptureArmDelayMs) {
            const Hotkey pressed = hooks::input_poller().poll_any_hotkey();
            if (pressed.kind != HotkeyKind::None) {
                settings.set_hotkey(pressed);
                save_settings(host, settings);
                set_capturing(false, now_ms);
            }
        }
    }

    ImGui::TextColored(ImVec4(0.86f, 0.69f, 0.28f, 1.00f), "Skip Dialogue v1.0.0");
    ImGui::TextWrapped(
        "Skips Nemesis captain introductions, ambushes, betrayals, and speeches on keypress. "
        "Changes apply immediately and save to skip-dialogue.ini.");
    ImGui::Spacing();

    const bool ready = stats.game_ready_ran.load(std::memory_order_acquire);
    const uint32_t active = stats.hooks_active.load(std::memory_order_relaxed);
    const uint32_t total = stats.hooks_total.load(std::memory_order_relaxed);

    if (stats.faulted.load(std::memory_order_acquire)) {
        ImGui::TextColored(ImVec4(0.90f, 0.40f, 0.35f, 1.00f),
                           "Status: Disabled after a fault — check mods/loader.log");
    } else if (!ready) {
        ImGui::TextDisabled("Status: Waiting for game initialization...");
    } else if (active == total && total > 0u) {
        ImGui::TextColored(ImVec4(0.45f, 0.85f, 0.50f, 1.00f),
                           "Status: Active (%u/%u hook installed)", active, total);
    } else {
        ImGui::TextColored(ImVec4(0.90f, 0.40f, 0.35f, 1.00f),
                           "Status: Hook failed (%u/%u) — check mods/loader.log", active, total);
    }

    ImGui::Spacing();
    ImGui::Separator();
    ImGui::Spacing();

    bool enabled = settings.enabled.load(std::memory_order_relaxed);
    if (ImGui::Checkbox("Enable Skip Dialogue", &enabled)) {
        settings.enabled.store(enabled, std::memory_order_relaxed);
        save_settings(host, settings);
    }

    ImGui::Spacing();

    const std::string hk_label = format_hotkey(settings.get_hotkey());
    ImGui::Text("Hotkey: %s", hk_label.c_str());
    ImGui::SameLine(180.0f);
    if (g_ctx.capturing) {
        if (ImGui::Button("Press key or controller button (Esc to cancel)")) {
            set_capturing(false, now_ms);
        }
    } else {
        if (ImGui::Button("Rebind")) {
            set_capturing(true, now_ms);
        }
        tooltip("Press any keyboard key or XInput controller button to bind.");
        ImGui::SameLine();
        if (ImGui::Button("Reset")) {
            settings.set_hotkey(Hotkey::default_bind());
            save_settings(host, settings);
        }
        tooltip("Reset hotkey to Space.");
    }
}

bool draw_guarded_body(void* host) {
    try {
        draw_body(static_cast<const SmlHost*>(host));
        return true;
    } catch (...) {
        return false;
    }
}

void draw(const SmlHost* host, void* /*user*/) {
    if (g_ctx.faulted) {
        if (g_ctx.imgui_ready) {
            ImGui::TextDisabled("Skip Dialogue panel disabled after a fault (see mods/loader.log).");
        }
        return;
    }
    unsigned long code = 0;
    const GuardResult result = guarded_call(&draw_guarded_body, const_cast<SmlHost*>(host), &code);
    if (result == GuardResult::Ok) {
        return;
    }
    g_ctx.faulted = true;
    if (g_ctx.stats != nullptr) {
        g_ctx.stats->capturing_bind.store(false, std::memory_order_release);
    }
    if (host != nullptr && host->log != nullptr) {
        host->log(host, SML_LOG_ERROR, "Skip Dialogue panel faulted (%s 0x%08lX); panel disabled",
                  result == GuardResult::SehException ? "exception" : "C++ exception", code);
    }
}

} // namespace

void register_panel(const SmlHost* host, Settings& settings, Stats& stats) {
    if (host == nullptr || !SML_HOST_HAS(host, ui_register_panel)) {
        return;
    }
    g_ctx.host = host;
    g_ctx.settings = &settings;
    g_ctx.stats = &stats;
    g_ctx.imgui_ready = false;
    g_ctx.capturing = false;

    const SmlStatus status =
        host->ui_register_panel(host, "Skip Dialogue", SML_IMGUI_VERSION, &draw, nullptr);
    if (status != SML_OK) {
        host->log(host, SML_LOG_WARN, "ui_register_panel failed (%d)", static_cast<int>(status));
    }
}

} // namespace sd::panel
