# sow-skip-dialogue

[sow-modloader](https://github.com/Stefan2102/sow-modloader) plugin for *Middle-earth: Shadow of War* (Steam x64 v1.0.8874.0) that skips Nemesis captain introductions, ambushes, betrayals, and speeches on keypress using pure non-destructive runtime hooks. No game files or save data are modified.

## Features

- **Safe Presentation Skipping:** Advances active Nemesis captain speeches one beat/speaker per press through the engine's own `AdvanceSequence(mgr, 6)` (`Presentation_Cancel`) path, respecting the authored `MinDuration` camera-blend timer. Skipping the last beat ends the presentation through the engine's normal end path.
- **Native gate first:** Beats the designers marked advanceable (`AdvanceOnInput`) skip exactly like the game's own cancel. Other beats are only force-skipped while a line is being spoken (or the identify prompt is up) and their names pass `BlockList`/`AllowList`.
- **Single Rebindable Hotkey:** Defaults to `Space` only; click **Rebind** in the overlay to bind any keyboard key or XInput controller button (or **Reset** to restore `Space`).
- **Built-in Safety Guards:** Rising-edge debounce across presentation start, fixed `200 ms` post-unpause debounce, pause/Intel screen detection (`IsPausedOrBlocked`), fade-lock and modal-resume guards, overlay-open guard, and wildcard `BlockList` / `AllowList` filtering on Event/Element record names. The default `BlockList` targets Dominate/Shame/Recruit, Last Chance, story and tutorial presentations, but its names are not yet verified against a `Presentation/*` gamedb dump.
- **Minimal Overlay Panel:** Press `Insert` → **Skip Dialogue** to toggle skipping on/off or rebind the hotkey at runtime.

## Settings

Auto-created at `x64/mods/skip-dialogue/skip-dialogue.ini`:

| Key | Default | Description |
|---|---|---|
| `[General] Enabled` | `true` | `false` disables skipping while keeping the plugin loaded |
| `[General] Hotkey` | `Space` | Keyboard key (`Space`, `F`, `Tab`, …) or controller button (`Gamepad:B`, `Gamepad:LB`, …) |
| `[Filter] BlockList` | 12 built-in patterns | Semicolon-separated wildcards (`*`, `?`) never skipped unless in `AllowList` |
| `[Filter] AllowList` | *(empty)* | Semicolon-separated wildcards overriding `BlockList` (hard structural guards still apply) |

- Default `BlockList`: `*Dominat*`, `*Interrogat*`, `*Shame*`, `*Recruit*`, `*LastChance*`, `*Tutorial*`, `*GP_*`, `*SQ_*`, `*Cine_*`, `*Quest*`, `*Shaming*`, `*Branding*`.
- Patterns match Event (`*_EVT`) and Element (`*_ELM`) record names; Sequence records are unnamed. Names of skipped beats are logged to `x64/mods/loader.log`.
- `CutAudioOnSkip` from older INIs is ignored: a skipped line stops on its own (tested in game).

## How It Works

Resolves 4 unique executable byte patterns with opcode-checked RIP-relative lookups on `SML_EVENT_GAME_READY` and installs one LTCG-clean hook on `PlayerPresentationMgr::Update` (`0x43D3FC`). The detour runs on the game thread under SEH + `try/catch` and a `thread_local` reentrancy guard; a fault turns skipping off for the session and the game keeps running. On a skip it calls `AdvanceSequence(mgr, 6)` (`0x679480`) and logs the beat. `SML_EVENT_SHUTDOWN` only stops processing and releases XInput; the hook is left in place (removing it could free the trampoline under a running game thread).

## Building

Requires Visual Studio 2022 (MSVC x64, C++20), CMake ≥ 3.24, and `sow-modloader` cloned beside this repository. The overlay-open guard uses `SmlHost::ui_overlay_visible` when the loader has it and falls back to this panel's draw time on older loaders (override via `-DSOW_MODLOADER_DIR=<path>`).

```bash
cmake --preset msvc-x64
cmake --build --preset release
ctest --preset release
```

## Installing

```bash
cmake --install build --config Release --prefix "<game folder>/x64"
```

Installs to `x64/mods/skip-dialogue/skip-dialogue.dll`. Delete the `x64/mods/skip-dialogue/` folder to uninstall.

## Documentation

- [docs/architecture.md](docs/architecture.md) — module layout, lifecycle, and threading model
- [docs/hooks-and-presentations.md](docs/hooks-and-presentations.md) — verified byte patterns, RIP targets, LTCG ABI audit, and struct offsets

## License

GPL-3.0, see [LICENSE](LICENSE). Uses `sow-modloader`'s plugin API header under its plugin exception.
