#pragma once

#include <cstddef>
#include <cstdint>

namespace sd::game {

// All patterns, opcode offsets, and struct layouts verified in IDA Pro 9.5 against
// ShadowOfWar.exe Steam x64 v1.0.8874.0
// (SHA-256 ed0d95cabb033cd66aaa99d699374881846c3cb03ec345f1123d82d45e0bdaef).
// Every pattern below has exactly 1 match across all 7 executable sections.
// Sequence records (+0x158) carry no name flag, so they are not used for filtering.

// 0x43D3FC: PlayerPresentationMgr::Update(void* mgr)
// Single caller 0x43D2E5 (in 0x43D2DC); standard x64 __fastcall, zero live volatile registers.
inline constexpr const char* kPatPresMgrUpdate =
    "40 53 48 83 EC 20 48 83 64 24 30 00 48 8B D9 48 8B 89 00 01 00 00 48 85 C9 75 10";

// 0x17A4410: PlayerPresentationMgr::OnInputAction(void* mgr, int action_id)
// Anchor for RIP-resolving GameClientShell, IsFadeLocked, and AdvanceSequence.
inline constexpr const char* kPatPresMgrOnInputAction =
    "40 53 48 83 EC 20 4C 8B D1 81 EA 06 01 00 00 0F 84 ?? ?? ?? ?? 83 EA 04 74";
inline constexpr std::size_t kOffMovGameClientShell = 0x35; // 48 8B 05 <rel32> -> 0x26FFA98
inline constexpr std::size_t kOffCallIsFadeLocked = 0x46;   // E8 <rel32> -> 0x380370
inline constexpr std::size_t kOffJmpAdvanceSequence = 0x9F; // E9 <rel32> -> 0x679480

// 0x37B67C: PresentationSequence::IsPausedOrBlocked(const void* seq)
// True when seq+0x78 != 0 or simulation dt == 0.0f (Pause menu and Army/Intel screen).
inline constexpr const char* kPatSeqIsPausedOrBlocked =
    "48 8B 05 ?? ?? ?? ?? 48 8B 50 08 33 C0 48 85 D2 74 16 F3 0F 10 42 30 38 41 78";

// 0x18BDB0: Record_GetName(const void* record) -> const char*
inline constexpr const char* kPatRecordGetName =
    "48 85 C9 74 18 F6 41 01 02 74 12 48 8B 41 20 48 85 C0 74 01 C3";

// GameClientShell (*0x26FFA98)
inline constexpr std::size_t kClientShellUiMgrOffset = 0xE38;

// PlayerPresentationMgr (mgr passed to Update)
inline constexpr std::size_t kPresMgrActiveSeqOffset = 0x100;
// m_bCancelEnabled: written only by SetCancelEnabled (0x17A5268) with the entered element's
// AdvanceOnInput bool (TransitionElement 0x5D20C4 -> 0x5D34F6). OnInputAction gates the native
// Presentation_Cancel (0x10A) -> AdvanceSequence(mgr, 6) path on it (0x17A449C).
inline constexpr std::size_t kPresMgrCancelEnabledOffset = 0x609;
inline constexpr std::size_t kPresMgrResumeEnabledOffset = 0x60A;

// PresentationSequence (*(mgr + 0x100))
inline constexpr std::size_t kSeqCurrentElemIdxOffset = 0x060;
inline constexpr std::size_t kSeqElemCountOffset = 0x064;
inline constexpr std::size_t kSeqAdvanceBitsOffset = 0x06C;
inline constexpr std::size_t kSeqFinishedOffset = 0x076;
inline constexpr std::size_t kSeqIdentifyEnabledOffset = 0x07A;
inline constexpr std::size_t kSeqEventRecordOffset = 0x148;
inline constexpr std::size_t kSeqElementRecordOffset = 0x168;
// Dialog vector: append/update-only for the life of the sequence (0x430318 finds by
// speaker+dialog, overwrites or appends; only ctor 0x4342F0 / dtor 0x433D94 clear it).
inline constexpr std::size_t kSeqDialogsBeginOffset = 0x6A0;
inline constexpr std::size_t kSeqDialogsEndOffset = 0x6A8;
inline constexpr std::size_t kSeqDialogEntrySize = 0x070;
inline constexpr std::size_t kSeqDialogSpeakerOffset = 0x020;
inline constexpr std::size_t kSeqDialogRecordOffset = 0x050;
// Larger counts are treated as corrupt; the guard then fails closed (no skip).
inline constexpr std::size_t kMaxDialogEntriesSanity = 4096;

// Native Presentation_Cancel (0x10A) advance bit
inline constexpr uint32_t kAdvanceBitCancel = 6u;

} // namespace sd::game
