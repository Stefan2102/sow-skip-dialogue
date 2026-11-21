#include "config.h"

#include <cctype>
#include <string>

namespace sd {

namespace {

constexpr const char* kSectionGeneral = "General";
constexpr const char* kSectionFilter = "Filter";

std::string_view trim_ascii(std::string_view sv) noexcept {
    while (!sv.empty() && std::isspace(static_cast<unsigned char>(sv.front())) != 0) {
        sv.remove_prefix(1);
    }
    while (!sv.empty() && std::isspace(static_cast<unsigned char>(sv.back())) != 0) {
        sv.remove_suffix(1);
    }
    return sv;
}

bool equals_ci(std::string_view a, std::string_view b) noexcept {
    if (a.size() != b.size()) {
        return false;
    }
    for (std::size_t i = 0; i < a.size(); ++i) {
        if (std::tolower(static_cast<unsigned char>(a[i])) !=
            std::tolower(static_cast<unsigned char>(b[i]))) {
            return false;
        }
    }
    return true;
}

bool read_ini_string(const SmlHost* host, const char* section, const char* key, std::string& out) {
    if (host == nullptr || host->config_get == nullptr) {
        return false;
    }
    char buf[1024]{};
    size_t len = 0;
    SmlStatus st = host->config_get(host, section, key, buf, sizeof(buf), &len);
    if (st == SML_OK) {
        out.assign(buf, len);
        return true;
    }
    if (st == SML_BUFFER_TOO_SMALL && len > 0 && len < 65536u) {
        std::string big(len + 1, '\0');
        size_t len2 = 0;
        if (host->config_get(host, section, key, big.data(), big.size(), &len2) == SML_OK) {
            big.resize(len2);
            out = std::move(big);
            return true;
        }
    }
    return false;
}

void write_ini_string(const SmlHost* host, const char* section, const char* key,
                      const char* value) {
    if (host != nullptr && host->config_set != nullptr) {
        host->config_set(host, section, key, value);
    }
}

} // namespace

bool parse_bool(std::string_view text, bool& out_value) noexcept {
    const std::string_view sv = trim_ascii(text);
    if (equals_ci(sv, "true") || equals_ci(sv, "1") || equals_ci(sv, "yes") ||
        equals_ci(sv, "on")) {
        out_value = true;
        return true;
    }
    if (equals_ci(sv, "false") || equals_ci(sv, "0") || equals_ci(sv, "no") ||
        equals_ci(sv, "off")) {
        out_value = false;
        return true;
    }
    return false;
}

void load_settings(const SmlHost* host, Settings& settings) {
    bool any_missing = false;
    std::string raw;

    if (read_ini_string(host, kSectionGeneral, "Enabled", raw)) {
        bool v = true;
        if (parse_bool(raw, v)) {
            settings.enabled.store(v, std::memory_order_relaxed);
        }
    } else {
        any_missing = true;
    }

    if (read_ini_string(host, kSectionGeneral, "Hotkey", raw)) {
        Hotkey hk = Hotkey::default_bind();
        if (parse_hotkey(raw, hk)) {
            settings.set_hotkey(hk);
        }
    } else {
        any_missing = true;
    }

    FilterRules filter = make_default_filter_rules();
    if (read_ini_string(host, kSectionFilter, "BlockList", raw)) {
        filter.block_list = split_pattern_list(raw);
    } else {
        any_missing = true;
    }

    if (read_ini_string(host, kSectionFilter, "AllowList", raw)) {
        filter.allow_list = split_pattern_list(raw);
    } else {
        any_missing = true;
    }

    settings.set_filter(std::move(filter));

    if (any_missing) {
        save_settings(host, settings);
    }
}

void save_settings(const SmlHost* host, const Settings& settings) {
    write_ini_string(host, kSectionGeneral, "Enabled",
                     settings.enabled.load(std::memory_order_relaxed) ? "true" : "false");

    const std::string hk = format_hotkey(settings.get_hotkey());
    write_ini_string(host, kSectionGeneral, "Hotkey", hk.c_str());

    const FilterRules filter = settings.copy_filter();
    const std::string block = join_pattern_list(filter.block_list);
    const std::string allow = join_pattern_list(filter.allow_list);
    write_ini_string(host, kSectionFilter, "BlockList", block.c_str());
    write_ini_string(host, kSectionFilter, "AllowList", allow.c_str());
}

} // namespace sd
