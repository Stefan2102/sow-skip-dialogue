#include "filter.h"

#include <cctype>

namespace sd {

namespace {

bool matches_any_pattern(const std::vector<std::string>& patterns, std::string_view event_name,
                         std::string_view element_name) noexcept {
    for (const auto& pat : patterns) {
        if (pat.empty()) {
            continue;
        }
        if ((!event_name.empty() && wildcard_match_ci(pat, event_name)) ||
            (!element_name.empty() && wildcard_match_ci(pat, element_name))) {
            return true;
        }
    }
    return false;
}

std::string_view trim_ascii(std::string_view sv) noexcept {
    while (!sv.empty() && std::isspace(static_cast<unsigned char>(sv.front())) != 0) {
        sv.remove_prefix(1);
    }
    while (!sv.empty() && std::isspace(static_cast<unsigned char>(sv.back())) != 0) {
        sv.remove_suffix(1);
    }
    return sv;
}

} // namespace

bool wildcard_match_ci(std::string_view pattern, std::string_view text) noexcept {
    std::size_t p = 0;
    std::size_t t = 0;
    std::size_t star_p = std::string_view::npos;
    std::size_t star_t = 0;

    while (t < text.size()) {
        if (p < pattern.size() &&
            (pattern[p] == '?' ||
             std::tolower(static_cast<unsigned char>(pattern[p])) ==
                 std::tolower(static_cast<unsigned char>(text[t])))) {
            ++p;
            ++t;
        } else if (p < pattern.size() && pattern[p] == '*') {
            star_p = p++;
            star_t = t;
        } else if (star_p != std::string_view::npos) {
            p = star_p + 1;
            t = ++star_t;
        } else {
            return false;
        }
    }

    while (p < pattern.size() && pattern[p] == '*') {
        ++p;
    }
    return p == pattern.size();
}

std::vector<std::string> split_pattern_list(std::string_view raw) {
    std::vector<std::string> out;
    std::size_t start = 0;
    while (start <= raw.size()) {
        std::size_t end = start;
        while (end < raw.size() && raw[end] != ';' && raw[end] != ',' && raw[end] != '\n' &&
               raw[end] != '\r') {
            ++end;
        }
        const std::string_view token = trim_ascii(raw.substr(start, end - start));
        if (!token.empty()) {
            out.emplace_back(token);
        }
        if (end == raw.size()) {
            break;
        }
        start = end + 1;
    }
    return out;
}

std::string join_pattern_list(const std::vector<std::string>& patterns) {
    std::string out;
    for (std::size_t i = 0; i < patterns.size(); ++i) {
        if (i > 0) {
            out.push_back(';');
        }
        out.append(patterns[i]);
    }
    return out;
}

FilterRules make_default_filter_rules() {
    FilterRules rules{};
    rules.block_list = split_pattern_list(kDefaultBlockList);
    return rules;
}

NameRule match_name_rules(std::string_view event_name, std::string_view element_name,
                          const FilterRules& rules) noexcept {
    if (matches_any_pattern(rules.allow_list, event_name, element_name)) {
        return NameRule::Allow;
    }
    if (matches_any_pattern(rules.block_list, event_name, element_name)) {
        return NameRule::Block;
    }
    return NameRule::None;
}

SkipDecision evaluate_presentation(const PresentationSnapshot& snap) noexcept {
    // Hard structural invariants always win, even over AllowList and the native gate.
    if (snap.finished) {
        return SkipDecision::SkipFinished;
    }
    if (snap.paused) {
        return SkipDecision::SkipPaused;
    }
    if (snap.fade_locked) {
        return SkipDecision::SkipFadeLocked;
    }
    if (snap.resume_enabled) {
        return SkipDecision::SkipResumeModal;
    }

    // The element itself is authored as advanceable (AdvanceOnInput): pressing the hotkey
    // does exactly what the game's own Presentation_Cancel would do.
    if (snap.cancel_enabled) {
        return SkipDecision::Allow;
    }

    // Otherwise the skip forces an advance the designers did not expose; only allow it on
    // beats that are speaking (or showing the identify prompt) and not excluded by name.
    if (snap.name_rule == NameRule::Allow) {
        return SkipDecision::Allow;
    }
    if (snap.name_rule == NameRule::Block) {
        return SkipDecision::SkipBlockedByRule;
    }
    if (!snap.identify_enabled && !snap.has_dialog) {
        return SkipDecision::SkipNoDialogOrIdentify;
    }
    return SkipDecision::Allow;
}

} // namespace sd
