# Hooks & Presentations — ShadowOfWar.exe (v1.0.8874.0)

Verified in IDA Pro 9.5 against Steam x64 `ShadowOfWar.exe` v1.0.8874.0 (SHA-256 `ed0d95cabb033cd66aaa99d699374881846c3cb03ec345f1123d82d45e0bdaef`, base `0x140000000`).

## Unique Patterns & Resolved Targets (`src/patterns.h`)

All 4 patterns match **exactly once** across all 7 executable sections (`.arch`, `.sdata`, `.bss`, `.rsrc`, `.sbss`, `.text1`, `.bind`). Every RIP-relative target validates its leading opcode before resolving via `sml_rip_target`.

| Anchor | RVA | Role / Resolved Targets |
|---|---|---|
| `kPatPresMgrUpdate` | `0x43D3FC` | **Hooked:** `PlayerPresentationMgr::Update(void* mgr)`. Single caller `0x43D2E5` (`0x43D2DC`); standard `__fastcall`, only callee-saved `rbx` live across call (zero LTCG volatile-register hazard). |
| `kPatPresMgrOnInputAction` | `0x17A4410` | RIP-resolves `GameClientShell` (`0x26FFA98` at `+0x35`), `IsFadeLocked` (`0x380370` at `+0x46`), `AdvanceSequence` (`0x679480` at `+0x9F`). |
| `kPatSeqIsPausedOrBlocked` | `0x37B67C` | `uint8_t(const void* seq)` — true when `seq+0x78 != 0` or simulation `dt == 0.0f` (Pause & Intel/Army screen). |
| `kPatRecordGetName` | `0x18BDB0` | `const char*(const void* record)` — record name, or empty when the record has no name flag (`[rec+1] & 2`). |

## Native Cancel Gate
- `OnInputAction` handles `0x10A` `Presentation_Cancel` only when `byte [mgr+0x609] != 0` (`0x17A449C`), then tail-jumps to `AdvanceSequence(mgr, 6)`.
- `+0x609` is written only by `SetCancelEnabled` (`0x17A5268`, also (un)registers the input listener). Sole caller: `TransitionElement` (`0x5D20C4`, call `0x5D34F6`) with the entered element's `AdvanceOnInput` bool (descriptor `0x142894D18`, built by `0x1630D60`, default false).
- The mod reads it every frame: open → skip is exactly native; closed → forced skip under the dialog/identify + name policy.

## Dialog Vector (`seq+0x6A0`)
- Stride `0x70`: speaker `+0x20`, dialog record `+0x50`. Second vector at `+0x6B8` gets the same entries.
- `TransitionElement` (`0x5D3673`) and `0x5D1E2C` call `0x430318`: find by (speaker, dialog) → overwrite, else append. Only ctor `0x4342F0` / dtor `0x433D94` clear it. So it **only grows** within a sequence.
- "Current element speaks" = count grew since the element was entered (`DialogTracker`). An in-place overwrite (same speaker + line) is missed → fails closed.

## Voice on Skip
Tested in game: a skipped captain line stops on its own, also when no later element speaks. No mod-side cutoff. Static tracing (3 calls deep from `AdvanceElement`/`TransitionElement`/`End`) finds no stop/kill post (opcodes `4`/`5`), so the stop happens deeper (not yet located).

## Ending
Advancing the last element: `AdvanceElement` (`0x432220`) increments `seq+0x60`; `PresentationSequence::Update` (`0x37A0CC`) sets end bit 0 (`0x1170E24`) once `idx >= count` and runs `End` — the engine's normal end path.

## Key Runtime Offsets
- **`GameClientShell` (`*0x26FFA98`):** `+0xA28` `ConversationManager*`, `+0xE38` `CUIMgr*` (`+0x160` `FadeMgr*`).
- **`PlayerPresentationMgr`:** `+0x100` active `PresentationSequence*`, `+0x609` `m_bCancelEnabled` (`AdvanceOnInput`), `+0x60A` `m_bResumeEnabled`.
- **`PresentationSequence`:** `+0x60` `currentElementIdx`, `+0x64` `elementCount`, `+0x6C` `advanceBits` (bit `6` = `Presentation_Cancel`), `+0x76` `finished`, `+0x78` `paused`, `+0x7A` `identifyEnabled` (`Press X` inspect), `+0x148` Event record (`*_EVT`), `+0x158` Sequence record (**unnamed**, not filtered), `+0x168` Element record (`*_ELM`), `+0x294` `MinDuration` (untouched; `0x37AF64` holds the latched bit until it expires), `+0x6A0`..`+0x6A8` dialog vector.

## Unverified
- Default `BlockList` names vs real Dominate/Shame/Recruit/Last Chance records (needs a `Presentation/*` gamedb dump).
- Where the engine stops a skipped line (see Voice on Skip).
