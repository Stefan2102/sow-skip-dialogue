# Architecture — sow-skip-dialogue

## Module Split
- **`skip_dialogue_core` (pure static library, covered by `tests/core_test.cpp`):**
  - `src/key_names.*` — unified `Hotkey` (keyboard VK or XInput button) parsing, formatting, and atomic packing.
  - `src/filter.*` — case-insensitive `*`/`?` wildcard matching, default `BlockList`, `match_name_rules` (Event + Element names → `NameRule`), and `evaluate_presentation` (structural guards → native gate → name rule → dialog/identify).
  - `src/skip_state.*` — `SkipStateMachine` (rising-edge latch across presentation start, fixed `200 ms` post-unpause debounce, per-element dedup) and `DialogTracker` (did the *current* element add a dialog entry).
  - `src/config.*` — minimal INI persistence (`[General]` `Enabled`, `Hotkey`; `[Filter]` `BlockList`, `AllowList`) and `filter_generation` change counter.
  - `src/stats.h` — shared runtime status flags (`faulted`, overlay fallback timestamp).
- **`skip_dialogue` (API v2 DLL):**
  - `src/patterns.h` — verified RVAs, 1-match byte patterns, opcode offsets, and struct offsets.
  - `src/guard.*` — `guarded_call`: `__try/__except` shell around a C++ body that catches its own exceptions.
  - `src/input.*` — Win32 foreground/key polling + mutex-synchronized dynamic XInput loader (`xinput1_4.dll` → `xinput1_3.dll` → `xinput9_1_0.dll`) + unified keyboard/gamepad rebind capture.
  - `src/hooks.*` — pattern resolution at `SML_EVENT_GAME_READY`, single MinHook detour on `PlayerPresentationMgr::Update`, `AdvanceSequence(mgr, 6)` dispatch.
  - `src/panel.*` — minimal Dear ImGui v1.93.0 panel inside `sow-modloader`'s `Insert` overlay.
  - `src/plugin.cpp` — `sml_plugin_info`, `sml_plugin_load`, `sml_plugin_event`, each under `guarded_call`.

## Lifecycle
- **Load:** read INI, register panel. A fault returns `false` (nothing hooked yet).
- **`SML_EVENT_GAME_READY`:** resolve patterns, create + enable the `Update` hook.
- **`SML_EVENT_SHUTDOWN`:** runs on a loader worker thread while game threads still run. Only sets `g_shutting_down` and releases XInput. The hook stays installed: removing it frees the trampoline a game thread may be executing; the process exit releases it.

## Threading & Safety Model
- **Game thread (`hk_pres_mgr_update`):** `thread_local ReentrancyGuard`, then `guarded_call(frame_body)`. Reads game state, runs `DialogTracker` + `SkipStateMachine`, calls `AdvanceSequence(mgr, 6)`. Always forwards to `orig(mgr)`, also after a fault or during shutdown. A fault sets `faulted`: skipping is off for the session, the game continues.
- **Game-thread-only state:** `SkipStateMachine`, `DialogTracker`, name-rule cache (re-matched when the element or `filter_generation` changes; no per-frame filter copy).
- **Render thread (`panel::draw`):** `guarded_call`; never dereferences game pointers. Reads atomics; stamps `last_panel_draw_ms` (overlay fallback for loaders without `ui_overlay_visible`).
- **Overlay guard:** hotkey ignored while `SmlHost::ui_overlay_visible` is true (any tab), because `GetAsyncKeyState`/XInput bypass the overlay's input blocking.
- **Hard structural guards (never overridable):** finished, paused (`IsPausedOrBlocked`: Pause menu, Intel/Army screen), fade-locked (`IsFadeLocked`), modal `Presentation_Resume`.
- **Skip policy:** native gate (`mgr+0x609`) open → allow. Closed → `AllowList` allows, `BlockList` blocks, else allow only when the current element speaks or shows identify. Unreadable dialog vector → no skip.
