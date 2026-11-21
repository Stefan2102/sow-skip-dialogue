#include "hooks.h"

#include <atomic>
#include <cstdint>
#include <cstring>

#include "filter.h"
#include "guard.h"
#include "patterns.h"
#include "skip_state.h"

namespace sd::hooks {

namespace {

using PresMgrUpdateFn = void(__fastcall*)(void* mgr);
using AdvanceSequenceFn = void(__fastcall*)(void* mgr, int bit);
using IsFadeLockedFn = uint8_t(__fastcall*)(void* ui_mgr);
using IsPausedOrBlockedFn = uint8_t(__fastcall*)(const void* seq);
using GetRecordNameFn = const char*(__fastcall*)(const void* record);

struct ResolvedTargets {
    void* pres_mgr_update = nullptr;
    uintptr_t* game_client_shell = nullptr;
    AdvanceSequenceFn advance_sequence = nullptr;
    IsFadeLockedFn is_fade_locked = nullptr;
    IsPausedOrBlockedFn is_paused_or_blocked = nullptr;
    GetRecordNameFn get_record_name = nullptr;
};

// BlockList/AllowList result for the current element; re-matched only when the element
// or the filter changes, so the game thread does not copy the filter every frame.
struct NameRuleCache {
    uintptr_t seq_token = 0;
    uint32_t element_idx = 0xFFFFFFFFu;
    uint32_t filter_generation = 0;
    NameRule rule = NameRule::None;
};

constexpr uint64_t kOverlayActiveWindowMs = 150u;
constexpr uintptr_t kMinPlausiblePtr = 0x10000u;

const SmlHost* g_host = nullptr;
Settings* g_settings = nullptr;
Stats* g_stats = nullptr;
ResolvedTargets g_targets{};
std::atomic<PresMgrUpdateFn> g_orig_pres_mgr_update{nullptr};
std::atomic<bool> g_shutting_down{false};
std::atomic<bool> g_faulted{false};
SmlHookId g_update_hook_id = 0;

InputPoller g_input{};
// Game-thread only (touched exclusively from the detour).
SkipStateMachine g_skip_state{};
DialogTracker g_dialog_tracker{};
NameRuleCache g_name_cache{};

struct ReentrancyGuard {
    static inline thread_local int depth = 0;
    bool entered = false;

    ReentrancyGuard() noexcept {
        if (depth == 0) {
            entered = true;
        }
        ++depth;
    }
    ~ReentrancyGuard() noexcept { --depth; }

    ReentrancyGuard(const ReentrancyGuard&) = delete;
    ReentrancyGuard& operator=(const ReentrancyGuard&) = delete;
};

bool is_plausible_ptr(const void* ptr) noexcept {
    return reinterpret_cast<uintptr_t>(ptr) >= kMinPlausiblePtr;
}

template <typename T>
T read_at(const void* base, std::size_t offset) noexcept {
    T value{};
    std::memcpy(&value, static_cast<const uint8_t*>(base) + offset, sizeof(T));
    return value;
}

bool find_unique(const SmlHost* host, const char* label, const char* pattern,
                 uintptr_t& out_addr) noexcept {
    uintptr_t matches[2]{};
    size_t count = 0;
    const SmlStatus status = host->pattern_find_all(host, nullptr, pattern, matches, 2, &count);
    if (status != SML_OK || count != 1) {
        host->log(host, SML_LOG_ERROR, "Pattern '%s' expected 1 match, got %zu (status %d)", label,
                  count, static_cast<int>(status));
        return false;
    }
    out_addr = matches[0];
    return true;
}

bool check_opcode(const SmlHost* host, const char* label, uintptr_t addr, const uint8_t* expected,
                  std::size_t len) noexcept {
    const auto* bytes = reinterpret_cast<const uint8_t*>(addr);
    if (std::memcmp(bytes, expected, len) != 0) {
        host->log(host, SML_LOG_ERROR, "Opcode mismatch for '%s' at 0x%llX", label,
                  static_cast<unsigned long long>(addr));
        return false;
    }
    return true;
}

template <typename Fn>
bool resolve_rel32_call_or_jmp(const SmlHost* host, const char* label, uintptr_t site,
                               uint8_t opcode, Fn& out_fn) noexcept {
    if (!check_opcode(host, label, site, &opcode, 1)) {
        return false;
    }
    out_fn = reinterpret_cast<Fn>(sml_rip_target(site, 1, 5));
    return true;
}

bool resolve_all_targets(const SmlHost* host, ResolvedTargets& out) noexcept {
    out = ResolvedTargets{};

    uintptr_t update_addr = 0;
    uintptr_t on_input_addr = 0;
    uintptr_t paused_addr = 0;
    uintptr_t get_name_addr = 0;

    if (!find_unique(host, "PlayerPresentationMgr::Update", game::kPatPresMgrUpdate, update_addr) ||
        !find_unique(host, "PlayerPresentationMgr::OnInputAction", game::kPatPresMgrOnInputAction,
                     on_input_addr) ||
        !find_unique(host, "PresentationSequence::IsPausedOrBlocked",
                     game::kPatSeqIsPausedOrBlocked, paused_addr) ||
        !find_unique(host, "Record_GetName", game::kPatRecordGetName, get_name_addr)) {
        return false;
    }

    static constexpr uint8_t kMovRaxRip[3] = {0x48, 0x8B, 0x05};
    if (!check_opcode(host, "GameClientShell", on_input_addr + game::kOffMovGameClientShell,
                      kMovRaxRip, sizeof(kMovRaxRip))) {
        return false;
    }
    out.game_client_shell = reinterpret_cast<uintptr_t*>(
        sml_rip_target(on_input_addr + game::kOffMovGameClientShell, 3, 7));

    if (!resolve_rel32_call_or_jmp(host, "IsFadeLocked",
                                   on_input_addr + game::kOffCallIsFadeLocked, 0xE8,
                                   out.is_fade_locked) ||
        !resolve_rel32_call_or_jmp(host, "AdvanceSequence",
                                   on_input_addr + game::kOffJmpAdvanceSequence, 0xE9,
                                   out.advance_sequence)) {
        return false;
    }

    out.pres_mgr_update = reinterpret_cast<void*>(update_addr);
    out.is_paused_or_blocked = reinterpret_cast<IsPausedOrBlockedFn>(paused_addr);
    out.get_record_name = reinterpret_cast<GetRecordNameFn>(get_name_addr);
    return true;
}

const char* safe_record_name(const void* record) noexcept {
    if (!is_plausible_ptr(record) || g_targets.get_record_name == nullptr) {
        return "";
    }
    const char* name = g_targets.get_record_name(record);
    return name != nullptr ? name : "";
}

// Reads the sequence's dialog vector (seq+0x6A0). False when it looks corrupt.
bool get_dialog_entries(const void* seq, uintptr_t& out_begin, std::size_t& out_count) noexcept {
    out_begin = 0;
    out_count = 0;
    const uintptr_t begin = read_at<uintptr_t>(seq, game::kSeqDialogsBeginOffset);
    const uintptr_t end = read_at<uintptr_t>(seq, game::kSeqDialogsEndOffset);
    if (begin == 0 && end == 0) {
        return true; // never allocated: empty
    }
    if (begin < kMinPlausiblePtr || end < begin) {
        return false;
    }
    const uintptr_t bytes = end - begin;
    if ((bytes % game::kSeqDialogEntrySize) != 0) {
        return false;
    }
    const std::size_t count = static_cast<std::size_t>(bytes / game::kSeqDialogEntrySize);
    if (count > game::kMaxDialogEntriesSanity) {
        return false;
    }
    out_begin = begin;
    out_count = count;
    return true;
}

void* get_ui_mgr() noexcept {
    if (g_targets.game_client_shell == nullptr) {
        return nullptr;
    }
    const auto* shell = reinterpret_cast<const void*>(*g_targets.game_client_shell);
    if (!is_plausible_ptr(shell)) {
        return nullptr;
    }
    void* ui_mgr = read_at<void*>(shell, game::kClientShellUiMgrOffset);
    return is_plausible_ptr(ui_mgr) ? ui_mgr : nullptr;
}

bool is_overlay_active(uint64_t now_ms) noexcept {
    if (g_stats == nullptr) {
        return false;
    }
    bool open = false;
    if (g_host != nullptr && SML_HOST_HAS(g_host, ui_overlay_visible) &&
        g_host->ui_overlay_visible != nullptr) {
        open = g_host->ui_overlay_visible(g_host);
    } else {
        // Older loader: only knows when this panel itself was drawn recently.
        const uint64_t last_draw = g_stats->last_panel_draw_ms.load(std::memory_order_acquire);
        open = last_draw != 0u && now_ms >= last_draw &&
               (now_ms - last_draw) < kOverlayActiveWindowMs;
    }
    if (!open && g_stats->capturing_bind.load(std::memory_order_acquire)) {
        // Overlay closed or switched tab mid-capture; auto-cancel to avoid wedging input.
        g_stats->capturing_bind.store(false, std::memory_order_release);
    }
    return open || g_stats->capturing_bind.load(std::memory_order_acquire);
}

NameRule current_name_rule(uintptr_t seq_token, uint32_t elem_idx, const void* seq) {
    const uint32_t generation = g_settings->filter_generation.load(std::memory_order_acquire);
    if (g_name_cache.seq_token == seq_token && g_name_cache.element_idx == elem_idx &&
        g_name_cache.filter_generation == generation) {
        return g_name_cache.rule;
    }
    const char* event_name =
        safe_record_name(read_at<const void*>(seq, game::kSeqEventRecordOffset));
    const char* element_name =
        safe_record_name(read_at<const void*>(seq, game::kSeqElementRecordOffset));
    const FilterRules filter = g_settings->copy_filter();
    g_name_cache.rule = match_name_rules(event_name, element_name, filter);
    g_name_cache.seq_token = seq_token;
    g_name_cache.element_idx = elem_idx;
    g_name_cache.filter_generation = generation;
    return g_name_cache.rule;
}

// Game thread only. May throw (std::mutex, allocation); runs only under guarded_call.
void process_presentation_frame(void* mgr) {
    if (!is_plausible_ptr(mgr) || g_settings == nullptr || g_stats == nullptr) {
        return;
    }

    const uint64_t now_ms = monotonic_now_ms();
    const bool focused = g_input.is_game_window_foreground();
    const bool overlay_open = is_overlay_active(now_ms);
    const Hotkey hotkey = g_settings->get_hotkey();
    const bool raw_pressed = focused && !overlay_open && g_input.is_hotkey_pressed(hotkey, now_ms);

    void* seq = read_at<void*>(mgr, game::kPresMgrActiveSeqOffset);
    if (!is_plausible_ptr(seq)) {
        SkipTickInput idle{};
        idle.now_ms = now_ms;
        idle.raw_pressed = raw_pressed;
        g_skip_state.update(idle);
        g_dialog_tracker.reset();
        return;
    }

    const uintptr_t seq_token = reinterpret_cast<uintptr_t>(seq);
    const uint32_t elem_idx = read_at<uint32_t>(seq, game::kSeqCurrentElemIdxOffset);
    const uint32_t elem_count = read_at<uint32_t>(seq, game::kSeqElemCountOffset);
    const uint32_t advance_bits = read_at<uint32_t>(seq, game::kSeqAdvanceBitsOffset);

    uintptr_t dialogs_begin = 0;
    std::size_t dialog_count = 0;
    const bool dialogs_ok = get_dialog_entries(seq, dialogs_begin, dialog_count);
    const bool has_dialog = g_dialog_tracker.update(seq_token, elem_idx, dialog_count, dialogs_ok);

    PresentationSnapshot snap{};
    snap.finished = read_at<uint8_t>(seq, game::kSeqFinishedOffset) != 0u;
    snap.paused = g_targets.is_paused_or_blocked(seq) != 0u;
    snap.identify_enabled = read_at<uint8_t>(seq, game::kSeqIdentifyEnabledOffset) != 0u;
    snap.resume_enabled = read_at<uint8_t>(mgr, game::kPresMgrResumeEnabledOffset) != 0u;
    snap.cancel_enabled = read_at<uint8_t>(mgr, game::kPresMgrCancelEnabledOffset) != 0u;
    snap.has_dialog = has_dialog;
    void* ui_mgr = get_ui_mgr();
    snap.fade_locked = ui_mgr != nullptr && g_targets.is_fade_locked != nullptr &&
                       g_targets.is_fade_locked(ui_mgr) != 0u;
    snap.name_rule = current_name_rule(seq_token, elem_idx, seq);

    const SkipDecision decision = evaluate_presentation(snap);

    SkipTickInput tick{};
    tick.now_ms = now_ms;
    tick.seq_token = seq_token;
    tick.element_idx = elem_idx;
    tick.paused_or_blocked = snap.paused || !focused || overlay_open;
    tick.eligible = (decision == SkipDecision::Allow);
    tick.already_advancing = (advance_bits & (1u << game::kAdvanceBitCancel)) != 0u;
    tick.raw_pressed = raw_pressed;

    if (!g_skip_state.update(tick)) {
        return;
    }
    if (!g_settings->enabled.load(std::memory_order_relaxed)) {
        return;
    }

    g_targets.advance_sequence(mgr, static_cast<int>(game::kAdvanceBitCancel));

    if (g_host != nullptr && g_host->log != nullptr) {
        g_host->log(g_host, SML_LOG_INFO,
                    "Skipped event='%s' elem='%s' (%u/%u, native=%d, dialog=%d)",
                    safe_record_name(read_at<const void*>(seq, game::kSeqEventRecordOffset)),
                    safe_record_name(read_at<const void*>(seq, game::kSeqElementRecordOffset)),
                    elem_idx + 1u, elem_count, snap.cancel_enabled ? 1 : 0, has_dialog ? 1 : 0);
    }
}

bool frame_body(void* mgr) {
    try {
        process_presentation_frame(mgr);
        return true;
    } catch (...) {
        return false;
    }
}

void on_frame_fault(GuardResult result, unsigned long seh_code) noexcept {
    if (g_faulted.exchange(true, std::memory_order_acq_rel)) {
        return;
    }
    if (g_stats != nullptr) {
        g_stats->faulted.store(true, std::memory_order_release);
        g_stats->hooks_active.store(0u, std::memory_order_relaxed);
    }
    if (g_host == nullptr || g_host->log == nullptr) {
        return;
    }
    if (result == GuardResult::SehException) {
        g_host->log(g_host, SML_LOG_ERROR,
                    "Presentation detour faulted (exception 0x%08lX); skipping disabled for this "
                    "session, game continues",
                    seh_code);
    } else {
        g_host->log(g_host, SML_LOG_ERROR,
                    "Presentation detour threw a C++ exception; skipping disabled for this "
                    "session, game continues");
    }
}

// Always forwards to the original Update, including after a fault or during shutdown.
void __fastcall hk_pres_mgr_update(void* mgr) {
    ReentrancyGuard guard;
    if (guard.entered && !g_shutting_down.load(std::memory_order_acquire) &&
        !g_faulted.load(std::memory_order_acquire) &&
        (g_stats == nullptr || !g_stats->faulted.load(std::memory_order_acquire))) {
        unsigned long seh_code = 0;
        const GuardResult result = guarded_call(&frame_body, mgr, &seh_code);
        if (result != GuardResult::Ok) {
            on_frame_fault(result, seh_code);
        }
    }
    const auto orig = g_orig_pres_mgr_update.load(std::memory_order_acquire);
    if (orig != nullptr) {
        orig(mgr);
    }
}

} // namespace

void install(const SmlHost* host, Settings& settings, Stats& stats) {
    if (host == nullptr) {
        return;
    }
    g_shutting_down.store(false, std::memory_order_release);
    g_host = host;
    g_settings = &settings;
    g_stats = &stats;

    stats.hooks_total.store(1u, std::memory_order_relaxed);
    stats.hooks_active.store(0u, std::memory_order_relaxed);

    const bool xinput_ok = g_input.init();
    stats.xinput_loaded.store(xinput_ok, std::memory_order_relaxed);
    host->log(host, SML_LOG_INFO, "Input poller initialized (XInput: %s)",
              xinput_ok ? "available" : "unavailable");

    if (!resolve_all_targets(host, g_targets)) {
        host->log(host, SML_LOG_ERROR,
                  "Failed to resolve presentation patterns; Skip Dialogue hooks disabled");
        stats.game_ready_ran.store(true, std::memory_order_release);
        return;
    }

    void* original = nullptr;
    SmlHookId hook_id = 0;
    SmlStatus st = host->hook_create(host, g_targets.pres_mgr_update,
                                     reinterpret_cast<void*>(&hk_pres_mgr_update), &original,
                                     &hook_id);
    if (st != SML_OK) {
        host->log(host, SML_LOG_ERROR, "hook_create(PlayerPresentationMgr::Update) failed (%d)",
                  static_cast<int>(st));
        stats.game_ready_ran.store(true, std::memory_order_release);
        return;
    }

    g_orig_pres_mgr_update.store(reinterpret_cast<PresMgrUpdateFn>(original),
                                 std::memory_order_release);
    g_update_hook_id = hook_id;

    st = host->hook_enable(host, hook_id);
    if (st != SML_OK) {
        host->log(host, SML_LOG_ERROR, "hook_enable(PlayerPresentationMgr::Update) failed (%d)",
                  static_cast<int>(st));
        host->hook_remove(host, hook_id);
        g_orig_pres_mgr_update.store(nullptr, std::memory_order_release);
        g_update_hook_id = 0;
        stats.game_ready_ran.store(true, std::memory_order_release);
        return;
    }

    stats.hooks_active.store(1u, std::memory_order_relaxed);
    stats.game_ready_ran.store(true, std::memory_order_release);
    host->log(host, SML_LOG_INFO, "Skip Dialogue active (1/1 hook installed, hotkey: %s)",
              format_hotkey(settings.get_hotkey()).c_str());
}

// Runs on the loader's shutdown worker while game threads may still be inside the detour.
// Only flips the flag: removing the hook would free the trampoline under a running thread,
// and game-thread state (skip state, caches) must not be touched from here. Hooks stay
// installed until the process ends.
void shutdown(const SmlHost* /*host*/) noexcept {
    g_shutting_down.store(true, std::memory_order_release);
    g_input.shutdown(); // mutex-protected; a concurrent poll sees XInput as unavailable
    if (g_stats != nullptr) {
        g_stats->hooks_active.store(0u, std::memory_order_relaxed);
    }
}

InputPoller& input_poller() noexcept {
    return g_input;
}

} // namespace sd::hooks
