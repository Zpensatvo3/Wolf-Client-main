#include "../src/ui/settings_renderer.hpp"
#include "../src/modules/combat/legit_aim_config.hpp"
#include "../src/modules/combat/trigger_config.hpp"
#include "../src/modules/visual/settings/chams_settings.hpp"
#include "../src/modules/misc/settings/fast_exp_settings.hpp"
#include "../src/modules/visual/settings/radar_settings.hpp"
#include "../src/modules/misc/settings/pot_refill_settings.hpp"
#include "../src/modules/combat/settings/crystal_aura_settings.hpp"
#include "../src/modules/combat/settings/anchor_macro_settings.hpp"
#include "../src/modules/client/settings/nameprotect_settings.hpp"
#include <cassert>
#include <set>
#include <string>

namespace {
    std::string current;
    std::set<std::string> drawn;
    int selected_index = -1;
    float float_low = 0, float_high = 0;
    int int_low = 0, int_high = 0;
}
namespace ImGui {
    void PushID(const char* id) { current = id; }
    void PopID() {}
}
namespace gui {
    void option_section(const char*) {}
    void option_tooltip(const char*) {}
    bool option_toggle(const char*, bool*) { drawn.insert(current); return false; }
    bool option_slider(const char*, float*, float low, float high, const char*, ImGuiSliderFlags) {
        drawn.insert(current); float_low = low; float_high = high; return false;
    }
    bool option_slider(const char*, int*, int low, int high, const char*, ImGuiSliderFlags) {
        drawn.insert(current); int_low = low; int_high = high; return false;
    }
    bool option_range(const char*, float* value, float low, float high, const char*, ImGuiSliderFlags) {
        drawn.insert(current); float_low = low; float_high = high;
        value[0] = 80; value[1] = 90; return true;
    }
    bool option_range(const char*, int*, int low, int high, const char*, ImGuiSliderFlags) {
        drawn.insert(current); int_low = low; int_high = high; return false;
    }
    bool option_combo(const char*, int* value, const char* const[], int count, int) {
        drawn.insert(current); selected_index = *value;
        assert(count > 0); *value = count - 1; return true;
    }
    bool option_color(const char*, float*, ImGuiColorEditFlags) { drawn.insert(current); return false; }
}
int main()
{
    auto legit = legit_aim_engine::config{};
    gui::settings::render(legit, legit_aim_engine::schema());
    assert(selected_index == 0 && legit.point == legit_aim_engine::aim_point::head);
    legit.point = legit_aim_engine::aim_point::upper_body;
    gui::settings::render(legit, legit_aim_engine::schema());
    assert(selected_index == 1);

    trigger_engine::config trigger;
    drawn.clear();
    gui::settings::render(trigger, trigger_engine::schema());
    assert(drawn.contains("miss_chance") && drawn.contains("click_simulation") && !drawn.contains("reaction"));
    assert(trigger.criticals == trigger_engine::critical_mode::crits_or_sprint);
    assert(int_low == 0 && int_high == 100);
    assert(float_low == 50 && float_high == 100);
    assert(trigger.cooldown[0] == .8f && trigger.cooldown[1] == .9f);

    module_settings::chams chams;
    drawn.clear();
    gui::settings::render(chams, module_settings::chams::schema());
    assert(!drawn.contains("visible_color") && drawn.contains("hidden_color") && drawn.contains("glow_strength"));
    chams.theme_color = false; chams.through_walls = false; chams.glow = false;
    drawn.clear();
    gui::settings::render(chams, module_settings::chams::schema());
    assert(drawn.contains("visible_color") && !drawn.contains("hidden_color") && !drawn.contains("glow_strength"));

    module_settings::fast_exp exp;
    drawn.clear();
    gui::settings::render(exp, module_settings::fast_exp::schema());
    assert(!drawn.contains("cps") && int_low == 5 && int_high == 40);
    modules::settings::store<module_settings::fast_exp> store;
    assert(gui::settings::edit(store, module_settings::fast_exp::schema(), [](auto& c) { c.min_cps = 48; }));
    assert(store.read().min_cps == 48);
    assert(gui::settings::edit(store, module_settings::fast_exp::schema(), [](auto& c) { c.min_cps = 999; }));
    assert(store.read().min_cps == 50);
    module_settings::radar radar;
    radar.position_x = 2100;
    gui::settings::render(radar, module_settings::radar::schema().subspan(2, 1));
    assert(float_low == 4 && float_high == 1200 && radar.position_x == 2100);
    assert(modules::settings::normalize(radar, module_settings::radar::schema()) && radar.position_x == 2100);

    module_settings::pot_refill refill;
    drawn.clear();
    gui::settings::render(refill, module_settings::pot_refill::schema());
    assert(drawn.contains("delay_ms") && drawn.contains("random_delay") && drawn.contains("slot_order"));
    assert(!drawn.contains("max_delay_ms") && refill.slot_order == 2);
    refill.random_delay = true;
    refill.delay_ms = 700;
    drawn.clear();
    gui::settings::render(refill, module_settings::pot_refill::schema());
    assert(drawn.contains("max_delay_ms") && int_low == 700 && int_high == 1000);
    module_settings::crystal_aura aura;
    drawn.clear();
    gui::settings::render(aura,module_settings::crystal_aura::schema());
    assert(aura.target_mode == 2); // Combo stub selects Mobs Only.
    assert(drawn == (std::set<std::string>{"target_mode","place_enabled","break_enabled","auto_switch","restore_slot","support","target_range","place_range","break_range","place_delay_ms","break_delay_ms","damage_check","min_damage","max_self_damage","switch_delay_ms","confirm_timeout_ms"}));
    module_settings::anchor_macro anchor;
    drawn.clear();
    gui::settings::render(anchor,module_settings::anchor_macro::schema());
    assert(drawn == (std::set<std::string>{"execution_mode","while_use","stop_on_kill","click_simulation","place_chance",
        "switch_delay","switch_chance","glowstone_delay","glowstone_chance","explode_delay","explode_chance",
        "explode_slot","only_own","only_charge"}));
    assert(anchor.legit_place_delay == 38 && anchor.blatant_place_delay == 0);

    // NameProtect keeps its custom text control but publishes through the shared editor.
    modules::settings::store<module_settings::nameprotect> privacy;
    const auto edit_alias = [&](std::string_view value) {
        return gui::settings::edit(privacy,module_settings::nameprotect::schema(),[&](auto& candidate) {
            if (services::privacy::valid_alias(value)) candidate.alias=value;
        });
    };
    assert(privacy.read().alias == "Protected");
    assert(!edit_alias("Protected"));
    assert(edit_alias("Player_123"));
    const auto snapshot = privacy.read();
    for (const auto invalid : {"", "Has Space", "Bad!", "abcdefghijklmnopq", "\xc3\xa7"}) {
        assert(!edit_alias(invalid));
        assert(privacy.read().alias == snapshot.alias);
    }
    assert(edit_alias("abcdefghijklmnop"));
    assert(privacy.read().alias == "abcdefghijklmnop");
    assert(snapshot.alias == "Player_123");
}
