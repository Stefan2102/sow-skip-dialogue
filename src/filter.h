#pragma once

#include <string>
#include <string_view>
#include <vector>

namespace sd {

inline constexpr const char* kDefaultBlockList =
    "*Dominat*;*Interrogat*;*Shame*;*Recruit*;*LastChance*;*Tutorial*;"
    "*GP_*;*SQ_*;*Cine_*;*Quest*;*Shaming*;*Branding*";

// Outcome of BlockList/AllowList name matching for one element (cached per element).
enum class NameRule {
    None = 0,
    Allow,
    Block,
};

struct PresentationSnapshot {
    NameRule name_rule = NameRule::None;
    bool finished = false;
    bool paused = false;
    bool fade_locked = false;
    bool resume_enabled = false;
    bool cancel_enabled = false; // engine's own AdvanceOnInput gate (mgr+0x609)
    bool identify_enabled = false;
    bool has_dialog = false; // current element started or continued a dialog line
};

struct FilterRules {
    std::vector<std::string> block_list;
    std::vector<std::string> allow_list;
};

enum class SkipDecision {
    Allow = 0,
    SkipFinished,
    SkipPaused,
    SkipFadeLocked,
    SkipResumeModal,
    SkipBlockedByRule,
    SkipNoDialogOrIdentify,
};

bool wildcard_match_ci(std::string_view pattern, std::string_view text) noexcept;
std::vector<std::string> split_pattern_list(std::string_view raw);
std::string join_pattern_list(const std::vector<std::string>& patterns);

FilterRules make_default_filter_rules();

// Matches the Event and Element record names (Sequence records are unnamed in the game).
// AllowList wins over BlockList.
NameRule match_name_rules(std::string_view event_name, std::string_view element_name,
                          const FilterRules& rules) noexcept;

SkipDecision evaluate_presentation(const PresentationSnapshot& snap) noexcept;

} // namespace sd
