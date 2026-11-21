#include "skip_state.h"

namespace sd {

void SkipStateMachine::reset() noexcept {
    active_seq_ = 0;
    last_triggered_elem_ = kNoElement;
    ready_after_ms_ = 0;
    was_paused_ = false;
    prev_pressed_ = false;
}

bool SkipStateMachine::update(const SkipTickInput& in) noexcept {
    const bool rising_edge = in.raw_pressed && !prev_pressed_;
    prev_pressed_ = in.raw_pressed;

    if (in.seq_token == 0) {
        active_seq_ = 0;
        last_triggered_elem_ = kNoElement;
        ready_after_ms_ = 0;
        was_paused_ = false;
        return false;
    }

    if (in.seq_token != active_seq_) {
        // Require a fresh press after the presentation starts; the engine's own MinDuration
        // timer handles camera blend pacing.
        active_seq_ = in.seq_token;
        last_triggered_elem_ = kNoElement;
        ready_after_ms_ = 0;
        was_paused_ = in.paused_or_blocked;
        return false;
    }

    if (in.paused_or_blocked) {
        was_paused_ = true;
        return false;
    }

    if (was_paused_) {
        // Brief fixed debounce after unpausing (e.g. closing Pause or Intel/Army screen).
        was_paused_ = false;
        ready_after_ms_ = in.now_ms + static_cast<uint64_t>(kPostUnpauseDebounceMs);
        return false;
    }

    if (in.now_ms < ready_after_ms_) {
        return false;
    }

    if (!in.eligible || in.already_advancing || !rising_edge) {
        return false;
    }

    if (last_triggered_elem_ == in.element_idx) {
        return false;
    }

    last_triggered_elem_ = in.element_idx;
    return true;
}

void DialogTracker::reset() noexcept {
    seq_ = 0;
    element_ = kNoElement;
    last_count_ = 0;
    element_has_dialog_ = false;
}

bool DialogTracker::update(uintptr_t seq_token, uint32_t element_idx, std::size_t count,
                           bool count_valid) noexcept {
    if (seq_token == 0) {
        reset();
        return false;
    }
    if (seq_token != seq_) {
        // A new sequence starts with an empty vector; entries already present when first
        // seen were added by its opening element.
        seq_ = seq_token;
        element_ = element_idx;
        last_count_ = 0;
        element_has_dialog_ = false;
    }
    if (element_idx != element_) {
        element_ = element_idx;
        element_has_dialog_ = false;
    }
    if (!count_valid) {
        element_has_dialog_ = false;
        return false;
    }
    if (count < last_count_) {
        // Shrinking means a different sequence object reused the same address.
        last_count_ = 0;
        element_has_dialog_ = false;
    }
    if (count > last_count_) {
        element_has_dialog_ = true;
    }
    last_count_ = count;
    return element_has_dialog_;
}

} // namespace sd
