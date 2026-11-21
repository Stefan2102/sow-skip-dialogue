# AGENTS.md — sow-skip-dialogue

## Build & Test
```bash
cmake --preset msvc-x64
cmake --build --preset release
ctest --preset release --output-on-failure
```
- Toolchain: MSVC 2022 x64, C++20, CMake ≥ 3.24, static CRT (`/MT`), `/W4 /permissive- /utf-8`.
- Depends on `sow-modloader` via `-DSOW_MODLOADER_DIR` (default `../sow-modloader`) for `include/sml/plugin_api.h` and `thirdparty/imgui`; never vendor duplicate copies.
- Output artifact: `mods/skip-dialogue/skip-dialogue.dll` (`skip-dialogue.ini`).

## Core Invariants
- **Non-destructive presentation skipping:** Always advance via `PlayerPresentationMgr::AdvanceSequence(mgr, 6)` (`0x679480`) without mutating `MinDuration` (`seq+0x294`). Skipping the last element ends via the engine's normal path (end bit 0 → `End` `0x434818`); elements are never jumped over.
- **Native gate first:** `mgr+0x609` (`AdvanceOnInput` of the entered element, set by `SetCancelEnabled` `0x17A5268`) open → skip is exactly native. Closed → force only when the *current* element added a dialog entry (`DialogTracker`: `seq+0x6A0` only grows) or shows identify, and names pass the filter. Fail closed on unreadable state.
- **LTCG ABI verification:** `PlayerPresentationMgr::Update` (`0x43D3FC`) has one call site (`0x43D2E5`) with zero live volatile registers. Audit any new hook target's callers in IDA before adding a C++ detour.
- **Pattern & opcode safety:** Every pattern in `src/patterns.h` must match exactly once across executable sections; validate instruction opcodes (`48 8B 05`, `E8`, `E9`) before resolving RIP-relative targets.
- **Audio:** No manual voice cutoff: tested in game, a skipped captain line stops on its own (also when nothing speaks after it). Don't reintroduce `KillConversationByCharacter` without an in-game repro.
- **Input safety:** Enforce rising-edge debounce, fixed post-unpause debounce, pause/Intel detection (`IsPausedOrBlocked`), and overlay (`ui_overlay_visible`, guarded by `SML_HOST_HAS`) / focus guards.
- **Fault isolation:** Detour, entry points and panel draw run through `guarded_call` (`src/guard.*`: SEH shell → C++ body with `try/catch`). A fault disables skipping for the session; the detour still always calls `orig`.
- **Shutdown:** `SML_EVENT_SHUTDOWN` runs on a loader worker thread while game threads run: only set `g_shutting_down` and release XInput. Never remove the hook, null `orig`, or touch game-thread state there.
- **Thread safety:** Hooks run on the game thread with `thread_local` reentrancy guards; game-thread state (`SkipStateMachine`, `DialogTracker`, name-rule cache) is touched only there. The filter is copied only when `filter_generation` or the element changes. ImGui panel runs on the render thread and reads shared atomics/mutex snapshots only (zero render-thread game memory dereferences).
- **Testable separation:** Keep pure logic (`config.*`, `filter.*`, `skip_state.*`, `key_names.*`) inside `skip_dialogue_core`, covered by `tests/core_test.cpp`. Test fixtures use real record names from `loader.log`; mark invented ones as hypothetical.

## Docs & Repo Hygiene
- Keep `README.md` and `docs/` (`architecture.md`, `hooks-and-presentations.md`) compact and synced with verified IDA findings.
- Run `ctest --preset release` after every change; never commit `build/`, `*.pdb`, `*.log`, or IDA databases.
