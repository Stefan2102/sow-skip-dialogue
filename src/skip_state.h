#pragma once

#include <cstddef>
#include <cstdint>

namespace sd {

inline constexpr uint32_t kPostUnpauseDebounceMs = 200u;

struct SkipTickInput {
    uint64_t now_ms = 0;
    uintptr_t seq_token = 0; // 0 when no PresentationSequence is active
    uint32_t element_idx = 0;
    bool paused_or_blocked = false; // game paused, Intel screen, unfocused, overlay open, binding
    bool eligible = false;
    bool already_advancing = false; // engine already has advance bit set for this element
    bool raw_pressed = false;
};

class SkipStateMachine {
public:
    bool update(const SkipTickInput& in) noexcept;
    void reset() noexcept;

    uintptr_t active_seq() const noexcept { return active_seq_; }

private:
    static constexpr uint32_t kNoElement = 0xFFFFFFFFu;

    uintptr_t active_seq_ = 0;
    uint32_t last_triggered_elem_ = kNoElement;
    uint64_t ready_after_ms_ = 0;
    bool was_paused_ = false;
    bool prev_pressed_ = false;
};

// Tracks whether the *current* element speaks. The sequence's dialog vector (seq+0x6A0) only
// grows during a sequence, so "non-empty" says nothing about the current element; growth
// observed since the element was entered does. An entry the engine overwrites in place
// (same speaker + dialog record) is not seen as growth, which fails closed (no skip).
class DialogTracker {
public:
    // `count_valid` is false when the vector could not be read; the result is then false.
    bool update(uintptr_t seq_token, uint32_t element_idx, std::size_t count,
                bool count_valid) noexcept;
    void reset() noexcept;

private:
    static constexpr uint32_t kNoElement = 0xFFFFFFFFu;

    uintptr_t seq_ = 0;
    uint32_t element_ = kNoElement;
    std::size_t last_count_ = 0;
    bool element_has_dialog_ = false;
};

} // namespace sd
