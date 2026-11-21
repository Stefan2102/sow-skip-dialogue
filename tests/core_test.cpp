#include <sml/plugin_api.h>

#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <map>
#include <string>
#include <utility>

#include "config.h"
#include "filter.h"
#include "key_names.h"
#include "skip_state.h"

namespace {

int g_failures = 0;

void check_impl(bool cond, const char* expr, int line) {
    if (!cond) {
        std::fprintf(stderr, "FAIL line %d: %s\n", line, expr);
        ++g_failures;
    }
}

#define CHECK(expr) check_impl((expr), #expr, __LINE__)

void test_key_names_and_hotkey() {
    CHECK(sd::format_vk(sd::kDefaultKeyboardVk) == "Space");
    CHECK(sd::format_vk(sd::kVkNone) == "None");
    CHECK(sd::format_vk('F') == "F");
    CHECK(sd::format_vk('7') == "7");
    CHECK(sd::format_vk(0x70u) == "F1");
    CHECK(sd::format_vk(0x7Bu) == "F12");
    CHECK(sd::format_vk(0x63u) == "Num3");
    CHECK(sd::format_vk(0xABu) == "0xAB");

    uint32_t vk = 0;
    CHECK(sd::parse_vk("space", vk) && vk == 0x20u);
    CHECK(sd::parse_vk("  F  ", vk) && vk == 'F');
    CHECK(sd::parse_vk("f9", vk) && vk == 0x78u);
    CHECK(sd::parse_vk("Esc", vk) && vk == 0x1Bu);
    CHECK(sd::parse_vk("Return", vk) && vk == 0x0Du);
    CHECK(sd::parse_vk("Num5", vk) && vk == 0x65u);
    CHECK(sd::parse_vk("0x20", vk) && vk == 0x20u);
    CHECK(sd::parse_vk("None", vk) && vk == sd::kVkNone);
    CHECK(!sd::parse_vk("", vk));
    CHECK(!sd::parse_vk("F25", vk));
    CHECK(!sd::parse_vk("0x1FF", vk));
    CHECK(!sd::parse_vk("NotAKey", vk));

    CHECK(sd::format_gamepad_button(sd::kGamepadB) == "B");
    CHECK(sd::format_gamepad_button(sd::kGamepadNone) == "None");
    CHECK(sd::format_gamepad_button(sd::kGamepadRightShoulder) == "RB");

    uint16_t mask = 0;
    CHECK(sd::parse_gamepad_button("b", mask) && mask == sd::kGamepadB);
    CHECK(sd::parse_gamepad_button("Circle", mask) && mask == sd::kGamepadB);
    CHECK(sd::parse_gamepad_button("Cross", mask) && mask == sd::kGamepadA);
    CHECK(sd::parse_gamepad_button("L1", mask) && mask == sd::kGamepadLeftShoulder);
    CHECK(sd::parse_gamepad_button("Options", mask) && mask == sd::kGamepadStart);
    CHECK(sd::parse_gamepad_button("None", mask) && mask == sd::kGamepadNone);
    CHECK(sd::parse_gamepad_button("0x4000", mask) && mask == sd::kGamepadX);
    CHECK(!sd::parse_gamepad_button("Bogus", mask));
    CHECK(!sd::parse_gamepad_button("0x10000", mask));

    // Unified Hotkey parse/format/pack round-trips
    sd::Hotkey hk{};
    CHECK(sd::format_hotkey(sd::Hotkey::default_bind()) == "Space");
    CHECK(sd::format_hotkey(sd::Hotkey::gamepad(sd::kGamepadB)) == "Gamepad:B");
    CHECK(sd::format_hotkey(sd::Hotkey::none()) == "None");

    CHECK(sd::parse_hotkey("Space", hk) && hk == sd::Hotkey::keyboard(0x20u));
    CHECK(sd::parse_hotkey("Gamepad:Circle", hk) && hk == sd::Hotkey::gamepad(sd::kGamepadB));
    CHECK(sd::parse_hotkey("Pad:LB", hk) && hk == sd::Hotkey::gamepad(sd::kGamepadLeftShoulder));
    CHECK(sd::parse_hotkey("None", hk) && hk == sd::Hotkey::none());
    CHECK(!sd::parse_hotkey("Gamepad:Bogus", hk));
    CHECK(sd::Hotkey::unpack(sd::Hotkey::gamepad(sd::kGamepadX).pack()) ==
          sd::Hotkey::gamepad(sd::kGamepadX));
    CHECK(sd::Hotkey::unpack(sd::Hotkey::keyboard('F').pack()) == sd::Hotkey::keyboard('F'));
}

void test_wildcards_and_filter() {
    CHECK(sd::wildcard_match_ci("*Ambush*", "Nemesis_Ambush_Intro"));
    CHECK(sd::wildcard_match_ci("*ambush*", "NEMESIS_AMBUSH"));
    CHECK(sd::wildcard_match_ci("GP_?_*", "gp_1_Bruz"));
    CHECK(!sd::wildcard_match_ci("GP_?_*", "GP_12_Bruz"));
    CHECK(sd::wildcard_match_ci("*", ""));
    CHECK(sd::wildcard_match_ci("****a****b****", "xxAyyBzz"));
    CHECK(!sd::wildcard_match_ci("a*b", "ac"));

    const auto list = sd::split_pattern_list(" *Dominat* ; *Shame*, \n *GP_* ; ; ");
    CHECK(list.size() == 3u);
    CHECK(list[0] == "*Dominat*");
    CHECK(list[1] == "*Shame*");
    CHECK(list[2] == "*GP_*");
    CHECK(sd::join_pattern_list(list) == "*Dominat*;*Shame*;*GP_*");

    const sd::FilterRules def = sd::make_default_filter_rules();

    // Names below are real Event/Element records seen in mods/loader.log (Steam v1.0.8874.0).
    // The Dominate/LastChance names are hypothetical: the default BlockList has not been
    // checked against a Presentation/* gamedb dump yet.
    CHECK(sd::match_name_rules("Ambush_Tackle_EVT", "Ambush_Tackle_HoldVO_ELM", def) ==
          sd::NameRule::None);
    CHECK(sd::match_name_rules("Taunt_EVT", "Taunt_Melee_Camera_ELM", def) ==
          sd::NameRule::None);
    CHECK(sd::match_name_rules("Nemesis_Dominate_EVT", "Dominate_Choice_ELM", def) ==
          sd::NameRule::Block);
    CHECK(sd::match_name_rules("RangeShowdown_EVT", "LastChance_QTE_ELM", def) ==
          sd::NameRule::Block);
    CHECK(sd::match_name_rules("", "", def) == sd::NameRule::None);

    sd::FilterRules custom = def;
    custom.allow_list = {"*Dominate_Choice*"};
    CHECK(sd::match_name_rules("Nemesis_Dominate_EVT", "Dominate_Choice_ELM", custom) ==
          sd::NameRule::Allow);

    // Speaking beat, not authored as advanceable: forced skip allowed.
    sd::PresentationSnapshot speaking{};
    speaking.has_dialog = true;
    CHECK(sd::evaluate_presentation(speaking) == sd::SkipDecision::Allow);

    sd::PresentationSnapshot identify{};
    identify.identify_enabled = true;
    CHECK(sd::evaluate_presentation(identify) == sd::SkipDecision::Allow);

    // Silent camera beat (e.g. Taunt_Melee_Camera_ELM after a spoken line): left alone.
    sd::PresentationSnapshot silent{};
    CHECK(sd::evaluate_presentation(silent) == sd::SkipDecision::SkipNoDialogOrIdentify);

    // Engine gate open: native Presentation_Cancel behaviour, names and dialog irrelevant.
    sd::PresentationSnapshot native = silent;
    native.cancel_enabled = true;
    native.name_rule = sd::NameRule::Block;
    CHECK(sd::evaluate_presentation(native) == sd::SkipDecision::Allow);

    sd::PresentationSnapshot blocked = speaking;
    blocked.name_rule = sd::NameRule::Block;
    CHECK(sd::evaluate_presentation(blocked) == sd::SkipDecision::SkipBlockedByRule);

    sd::PresentationSnapshot allowed = silent;
    allowed.name_rule = sd::NameRule::Allow;
    CHECK(sd::evaluate_presentation(allowed) == sd::SkipDecision::Allow);

    // Structural guards beat AllowList and the native gate.
    sd::PresentationSnapshot paused = native;
    paused.paused = true;
    CHECK(sd::evaluate_presentation(paused) == sd::SkipDecision::SkipPaused);

    sd::PresentationSnapshot faded = native;
    faded.fade_locked = true;
    CHECK(sd::evaluate_presentation(faded) == sd::SkipDecision::SkipFadeLocked);

    sd::PresentationSnapshot modal = allowed;
    modal.resume_enabled = true;
    CHECK(sd::evaluate_presentation(modal) == sd::SkipDecision::SkipResumeModal);

    sd::PresentationSnapshot finished = native;
    finished.finished = true;
    CHECK(sd::evaluate_presentation(finished) == sd::SkipDecision::SkipFinished);
}

void test_dialog_tracker() {
    sd::DialogTracker t;
    const uintptr_t seq = 0x1000u;

    // Opening element already added one line when first seen.
    CHECK(t.update(seq, 0, 1, true));
    CHECK(t.update(seq, 0, 1, true));
    // Silent camera element: list still holds the old line, but nothing new was added.
    CHECK(!t.update(seq, 1, 1, true));
    CHECK(!t.update(seq, 1, 1, true));
    // Next speaker: the transition appended a line.
    CHECK(t.update(seq, 2, 2, true));
    // Line added mid-element also counts.
    CHECK(!t.update(seq, 3, 2, true));
    CHECK(t.update(seq, 3, 3, true));
    // Unreadable vector fails closed.
    CHECK(!t.update(seq, 3, 0, false));
    // New sequence at a new address.
    CHECK(!t.update(0x2000u, 0, 0, true));
    CHECK(t.update(0x2000u, 0, 1, true));
    // Same address reused by a fresh sequence: shrink resets the baseline.
    CHECK(t.update(0x2000u, 0, 1, true));
    CHECK(!t.update(0x2000u, 1, 0, true));
    // No sequence.
    CHECK(!t.update(0, 0, 5, true));
}

void test_skip_state_machine() {
    sd::SkipStateMachine sm;
    const uintptr_t seq1 = 0x1000u;
    const uintptr_t seq2 = 0x2000u;

    // Player holding Space in combat before ambush starts
    sd::SkipTickInput in{};
    in.now_ms = 1000;
    in.seq_token = 0;
    in.raw_pressed = true;
    CHECK(!sm.update(in));

    // Ambush starts while Space still held -> must NOT fire
    in.now_ms = 1016;
    in.seq_token = seq1;
    in.element_idx = 0;
    in.eligible = true;
    CHECK(!sm.update(in));

    // Still held on next frame -> no rising edge -> must NOT fire
    in.now_ms = 1032;
    CHECK(!sm.update(in));

    // Release and press fresh -> FIRES immediately (engine MinDuration handles blend pacing)
    in.now_ms = 1048;
    in.raw_pressed = false;
    CHECK(!sm.update(in));
    in.now_ms = 1064;
    in.raw_pressed = true;
    CHECK(sm.update(in));

    // Second tap on SAME element -> deduplicated
    in.now_ms = 1080;
    in.raw_pressed = false;
    CHECK(!sm.update(in));
    in.now_ms = 1096;
    in.raw_pressed = true;
    CHECK(!sm.update(in));

    // Engine advances to element 1 -> fresh press fires
    in.now_ms = 1200;
    in.element_idx = 1;
    in.raw_pressed = false;
    CHECK(!sm.update(in));
    in.now_ms = 1216;
    in.raw_pressed = true;
    CHECK(sm.update(in));

    // Pause (e.g. Intel screen opened) and closed with hotkey held
    in.now_ms = 1300;
    in.element_idx = 2;
    in.paused_or_blocked = true;
    in.raw_pressed = false;
    CHECK(!sm.update(in));

    // Unpause -> triggers fixed post-unpause debounce [1400, 1600)
    in.now_ms = 1400;
    in.paused_or_blocked = false;
    in.raw_pressed = true;
    CHECK(!sm.update(in));

    // Fresh tap inside post-unpause debounce -> blocked
    in.now_ms = 1450;
    in.raw_pressed = false;
    CHECK(!sm.update(in));
    in.now_ms = 1500;
    in.raw_pressed = true;
    CHECK(!sm.update(in));

    // Fresh tap after post-unpause debounce -> FIRES
    in.now_ms = 1600;
    in.raw_pressed = false;
    CHECK(!sm.update(in));
    in.now_ms = 1616;
    in.raw_pressed = true;
    CHECK(sm.update(in));

    // Already-advancing flag blocks firing on element 3
    in.now_ms = 1700;
    in.element_idx = 3;
    in.already_advancing = true;
    in.raw_pressed = false;
    CHECK(!sm.update(in));
    in.now_ms = 1716;
    in.raw_pressed = true;
    CHECK(!sm.update(in));

    // New FollowUpEvent sequence resets per-element dedup
    in.now_ms = 1800;
    in.seq_token = seq2;
    in.element_idx = 0;
    in.already_advancing = false;
    in.raw_pressed = false;
    CHECK(!sm.update(in));
    in.now_ms = 1816;
    in.raw_pressed = true;
    CHECK(sm.update(in));
}

struct MockIni {
    std::map<std::pair<std::string, std::string>, std::string> values;
};

MockIni* g_mock_ini = nullptr;

SmlStatus mock_config_get(const SmlHost* /*host*/, const char* section, const char* key,
                          char* buffer, size_t capacity, size_t* out_length) {
    if (g_mock_ini == nullptr) {
        return SML_FAILED;
    }
    const auto it = g_mock_ini->values.find({section, key});
    if (it == g_mock_ini->values.end()) {
        return SML_NOT_FOUND;
    }
    const std::string& val = it->second;
    if (out_length != nullptr) {
        *out_length = val.size();
    }
    if (capacity < val.size() + 1) {
        return SML_BUFFER_TOO_SMALL;
    }
    std::memcpy(buffer, val.c_str(), val.size() + 1);
    return SML_OK;
}

SmlStatus mock_config_set(const SmlHost* /*host*/, const char* section, const char* key,
                          const char* value) {
    if (g_mock_ini == nullptr) {
        return SML_FAILED;
    }
    g_mock_ini->values[{section, key}] = value != nullptr ? value : "";
    return SML_OK;
}

void test_config() {
    MockIni ini{};
    g_mock_ini = &ini;

    SmlHost host{};
    host.size = sizeof(SmlHost);
    host.api_version = SML_API_VERSION;
    host.config_get = &mock_config_get;
    host.config_set = &mock_config_set;

    // Missing INI writes minimal defaults (Space hotkey, enabled)
    sd::Settings settings{};
    sd::load_settings(&host, settings);
    CHECK(settings.enabled.load());
    CHECK(settings.get_hotkey() == sd::Hotkey::default_bind());
    CHECK((ini.values[{"General", "Hotkey"}] == "Space"));
    CHECK(ini.values.find({"General", "CutAudioOnSkip"}) == ini.values.end());

    // Mutate INI (including gamepad hotkey & oversized BlockList > 1024 bytes)
    ini.values[{"General", "Enabled"}] = "false";
    ini.values[{"General", "Hotkey"}] = "Gamepad:B";
    std::string big_block;
    for (int i = 0; i < 80; ++i) {
        if (i > 0) {
            big_block += ';';
        }
        big_block += "*PatternNumber_" + std::to_string(i) + "*";
    }
    ini.values[{"Filter", "BlockList"}] = big_block;
    ini.values[{"Filter", "AllowList"}] = "*CustomAllow*";

    sd::Settings loaded{};
    sd::load_settings(&host, loaded);
    CHECK(!loaded.enabled.load());
    CHECK(loaded.get_hotkey() == sd::Hotkey::gamepad(sd::kGamepadB));
    const auto flt = loaded.copy_filter();
    CHECK(flt.block_list.size() == 80u);
    CHECK(flt.allow_list.size() == 1u && flt.allow_list[0] == "*CustomAllow*");

    g_mock_ini = nullptr;
}

} // namespace

int main() {
    test_key_names_and_hotkey();
    test_wildcards_and_filter();
    test_dialog_tracker();
    test_skip_state_machine();
    test_config();

    if (g_failures != 0) {
        std::fprintf(stderr, "%d check(s) failed\n", g_failures);
        return EXIT_FAILURE;
    }
    std::printf("All core_test checks passed.\n");
    return EXIT_SUCCESS;
}
