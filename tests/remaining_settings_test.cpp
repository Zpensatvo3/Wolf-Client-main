#define main existing_config_fields_round_trip_test
#include "config_fields_test.cpp"
#undef main
#include "../src/modules/combat/settings/shield_breaker_settings.hpp"
#include "../src/modules/combat/settings/anti_bot_settings.hpp"
#include "../src/modules/client/settings/notifications_settings.hpp"
#include "../src/modules/combat/settings/mace_swap_settings.hpp"
#include "../src/modules/combat/settings/hit_crystal_settings.hpp"
#include "../src/modules/combat/settings/crystal_aura_settings.hpp"
#include "../src/modules/combat/settings/auto_totem_settings.hpp"
#include "../src/modules/misc/settings/fast_exp_settings.hpp"
#include "../src/modules/misc/settings/trajectories_settings.hpp"
#include "../src/modules/visual/settings/player_esp_settings.hpp"
#include "../src/modules/visual/settings/storage_esp_settings.hpp"
#include "../src/modules/visual/settings/item_esp_settings.hpp"
#include "../src/modules/visual/settings/block_esp_settings.hpp"
#include "../src/modules/visual/settings/radar_settings.hpp"
#include "../src/modules/visual/settings/nametag_settings.hpp"
#include "../src/modules/visual/settings/chams_settings.hpp"
#include "../src/modules/render/settings/watermark_settings.hpp"
#include "../src/modules/render/settings/arraylist_settings.hpp"
#include "../src/modules/combat/anchor_config.hpp"
#include "../src/modules/combat/settings/anchor_macro_settings.hpp"
#include "../src/modules/combat/blatant_aim_config.hpp"
#include "../src/modules/combat/legit_aim_config.hpp"
#include <limits>
#include <iostream>
#include <typeinfo>
#include <cassert>
#include <set>
#include "../src/modules/core/settings_store.hpp"

template<class Model>
class settings_fixture final : public modules::module
{
public:
    settings_fixture() : module("utility_fixture") {}
    modules::settings::store<Model> settings;
    void visit_config(modules::config_visitor& visitor) override
    {
        settings.visit(visitor, Model::schema());
    }
};

template<class Model>
void check_contract(std::initializer_list<const char*> expected)
{
    settings_fixture<Model> owner;
    const Model initial;
    const auto encoded = owner.export_config_settings();
    assert(owner.validate_config_settings(encoded) && owner.settings.read() == initial);
    assert(owner.apply_config_settings(encoded) && owner.settings.read() == initial);
    assert(owner.apply_config_settings("{}") && owner.settings.read() == initial);
    std::set<std::string> keys;
    for (const auto& d : Model::schema())
    {
        assert(keys.insert(d.key).second);
        assert(encoded.find(std::string("\"") + d.key + "\":") != std::string::npos);
        const auto saved = owner.export_config_settings();
        const std::string invalid = std::string("{\"") + d.key + "\":\"bad\"}";
        assert(!owner.validate_config_settings(invalid));
        assert(!owner.apply_config_settings(invalid));
        assert(owner.export_config_settings() == saved);
        if (d.type == modules::settings::control::integer)
        {
            for (const char* value : {"0.5", "2147483648", "-2147483649", "1e999"})
            {
                assert(!owner.apply_config_settings(std::string("{\"") + d.key + "\":" + value + "}"));
                assert(owner.export_config_settings() == saved);
            }
        }
    }
    const std::set<std::string> required(expected.begin(), expected.end());
    for (const auto& key : required)
        if (!keys.count(key)) std::cerr << typeid(Model).name() << " missing: " << key << '\n';
    for (const auto& key : keys)
        if (!required.count(key)) std::cerr << typeid(Model).name() << " unexpected: " << key << '\n';
    assert(keys == required);
}

class anchor_fixture final : public modules::module
{
public:
    anchor_fixture() : module("anchor_fixture") {}
    anchor_engine::config settings;
    void visit_config(modules::config_visitor& v) override { modules::settings::visit(v, settings, anchor_engine::schema()); }
};
class blatant_fixture final : public modules::module
{
public:
    blatant_fixture() : module("blatant_fixture") {}
    blatant_aim_engine::config settings;
    void visit_config(modules::config_visitor& v) override { blatant_aim_engine::visit_config(v, settings); }
};

int main()
{
    check_contract<module_settings::anchor_macro>({"execution_mode","while_use","stop_on_kill","click_simulation","place_chance",
        "switch_delay","switch_chance","glowstone_delay","glowstone_chance","explode_delay","explode_chance",
        "explode_slot","only_own","only_charge","switch_back","mode",
        "legit_switch_delay","legit_place_delay","legit_charge_delay","legit_detonate_delay","legit_return_delay",
        "legit_randomize","legit_variance","legit_hybrid_slot_input","legit_camera_movement","legit_camera_strength",
        "blatant_switch_delay","blatant_place_delay","blatant_charge_delay","blatant_detonate_delay","blatant_return_delay",
        "blatant_randomize","blatant_variance","blatant_hybrid_slot_input","blatant_camera_movement","blatant_camera_strength"});
    settings_fixture<module_settings::anchor_macro> macro;
    assert(macro.apply_config_settings(R"({"mode":1,"blatant_place_delay":9999,"blatant_variance":-2})"));
    assert(macro.settings.read().blatant_place_delay == 500 && macro.settings.read().blatant_variance == 0);
    assert(macro.apply_config_settings(R"({"execution_mode":1})"));
    assert(macro.settings.read().execution_mode == 1);
    assert(macro.settings.read().switch_back); // Legacy profiles omit this field.
    const auto macro_saved = macro.export_config_settings();
    assert(!macro.apply_config_settings(R"({"mode":2,"legit_switch_delay":5})"));
    assert(macro.export_config_settings() == macro_saved);
    assert(!macro.apply_config_settings(R"({"execution_mode":2})"));
    assert(macro.export_config_settings() == macro_saved);
    check_contract<module_settings::crystal_aura>({"target_mode","place_enabled","break_enabled","auto_switch","restore_slot","support","target_range","place_range","break_range","place_delay_ms","break_delay_ms","damage_check","min_damage","max_self_damage","switch_delay_ms","confirm_timeout_ms"});
    settings_fixture<module_settings::crystal_aura> aura;
    assert(aura.apply_config_settings(R"({"switch_delay_ms":9999,"confirm_timeout_ms":9999})"));
    const auto aura_settings = aura.settings.read();
    assert(aura_settings.switch_delay_ms == 300 && aura_settings.confirm_timeout_ms == 3000);
    assert(aura_settings.target_mode == 0);
    assert(aura.apply_config_settings(R"({"target_mode":2})"));
    assert(aura.settings.read().target_mode == 2);
    const auto aura_saved = aura.export_config_settings();
    assert(!aura.apply_config_settings(R"({"target_mode":3})"));
    assert(aura.export_config_settings() == aura_saved);
    using namespace module_settings;
    check_contract<notifications>({"position","duration","max_visible","module_changes","operation_results"});
    assert(notifications{}.module_changes && notifications{}.operation_results && notifications{}.max_visible == 3);
    check_contract<anti_bot>({"check_player_list","spawn_grace_ticks","missing_list_ticks"});
    assert(anti_bot_default_enabled && anti_bot{}.check_player_list);
    assert(anti_bot{}.spawn_grace_ticks == 40 && anti_bot{}.missing_list_ticks == 40);
    check_contract<shield_breaker>({"axe_slot","switch_back","return_delay"});
    assert(shield_breaker{}.config_axe_slot==1 && shield_breaker{}.switch_back && shield_breaker{}.return_delay==50);
    check_contract<mace_swap>({"preferred_mace_slot","return_delay"});
    check_contract<hit_crystal>({"auto_switch","restore_slot","place_delay","break_delay"});
    check_contract<auto_totem>({"mode","delay","jitter","hotbar","totem_slot","auto_switch","force_totem","auto_open","stay_open_for"});
    assert(auto_totem{}.delay == 0 && auto_totem{}.jitter == 3 && auto_totem{}.hotbar && auto_totem{}.totem_slot == 1 &&
        !auto_totem{}.auto_switch && !auto_totem{}.force_totem && !auto_totem{}.auto_open);
    check_contract<fast_exp>({"min_cps","max_cps","cps"});
    check_contract<trajectories>({"show_bows","show_throwables","show_potions","show_landing_marker","show_flight_time","line_thickness","max_ticks"});
    check_contract<player_esp>({"esp_mode","box_thickness","box_rounding","corner_length","box_outline","box_fill","fill_opacity","gradient_box",
        "use_theme_color","esp_color","esp_color_secondary","show_health","health_position","health_color_mode","health_custom_color","health_text",
        "show_names","show_distance","name_background","show_tracers","tracer_origin","ignore_friends","friend_color_override","friend_color",
        "show_invisibles","max_distance","fov","use_game_fov"});
    check_contract<storage_esp>({"show_labels","show_distance","box_style"});
    check_contract<item_esp>({"show_boxes","show_names","show_count","show_distance","use_theme_color","color","line_thickness","fill_opacity"});
    check_contract<block_esp>({"line_thickness","fill_opacity","selected_blocks"});
    check_contract<radar>({"size","range","position_x","position_y","background_opacity","rotate_with_player","show_names","show_distance_rings","show_cardinals","show_player_count"});
    check_contract<nametag>({"scale","show_health","show_armor","show_durability"});
    check_contract<chams>({"opacity","glow","glow_strength","glow_radius","through_walls","theme_color","ignore_friends","visible_color","hidden_color"});
    check_contract<watermark>({"scale","position_x","position_y"});
    check_contract<arraylist>({"scale","position_x","position_y","bar_glow","text_shadow","bg_opacity","bar_width","show_keybinds"});

    settings_fixture<block_esp> blocks;
    assert(blocks.apply_config_settings(R"({"selected_blocks":["minecraft:stone","minecraft:diamond_ore"]})"));
    assert(blocks.settings.read().selected_blocks == (std::vector<std::string>{"minecraft:stone","minecraft:diamond_ore"}));
    const auto block_saved = blocks.export_config_settings();
    assert(!blocks.apply_config_settings(R"({"selected_blocks":["minecraft:stone",12],"range":4})"));
    assert(blocks.export_config_settings() == block_saved);

    settings_fixture<chams> colors;
    assert(colors.apply_config_settings(R"({"visible_color":[-1,2,0.5,0.8],"range":200})"));
    const auto c = colors.settings.read();
    assert(c.visible_color[0] == 0 && c.visible_color[1] == 1 && c.visible_color[2] == .5f);
    assert(colors.export_config_settings().find("\"range\"") == std::string::npos);
    // Old range values import harmlessly but are never re-exported or applied.
    settings_fixture<storage_esp> storage;
    assert(storage.apply_config_settings(R"({"range":4,"show_labels":false})"));
    assert(!storage.settings.read().show_labels);
    assert(storage.export_config_settings().find("\"range\"") == std::string::npos);
    assert(blocks.apply_config_settings(R"({"range":3})"));
    assert(blocks.export_config_settings().find("\"range\"") == std::string::npos);
    settings_fixture<nametag> tags;
    assert(tags.apply_config_settings(R"({"max_distance":16,"show_armor":false})"));
    assert(!tags.settings.read().show_armor);
    assert(tags.export_config_settings().find("max_distance") == std::string::npos);
    const auto color_saved = colors.export_config_settings();
    assert(!colors.apply_config_settings(R"({"visible_color":[0,0,0]})"));
    assert(!colors.apply_config_settings(R"({"hidden_color":[0,0,1e999,1]})"));
    assert(colors.export_config_settings() == color_saved);

    settings_fixture<fast_exp> exp;
    assert(exp.apply_config_settings(R"({"cps":24})"));
    assert(exp.settings.read().min_cps == 22 && exp.settings.read().max_cps == 26 && exp.settings.read().legacy_cps == 0);
    assert(exp.apply_config_settings(R"({"min_cps":10,"max_cps":12,"cps":30})"));
    assert(exp.settings.read().min_cps == 10 && exp.settings.read().max_cps == 12);
    assert(exp.apply_config_settings(R"({"min_cps":1,"max_cps":50})"));
    assert(exp.settings.read().min_cps == 1 && exp.settings.read().max_cps == 50);
    settings_fixture<auto_totem> totem;
    assert(totem.apply_config_settings(R"({"mode":1,"delay":20,"jitter":5,"hotbar":false,"totem_slot":9,"auto_switch":true,"force_totem":true,"auto_open":true,"stay_open_for":18})"));
    assert(totem.settings.read().mode == 1 && totem.settings.read().delay == 20 && totem.settings.read().jitter == 5 && !totem.settings.read().hotbar &&
        totem.settings.read().totem_slot == 9 && totem.settings.read().auto_switch && totem.settings.read().force_totem &&
        totem.settings.read().auto_open && totem.settings.read().stay_open_for == 18);
    settings_fixture<radar> radar_overlay;
    assert(radar_overlay.apply_config_settings(R"({"position_x":2100,"position_y":1300})"));
    assert(radar_overlay.settings.read().position_x == 2100 && radar_overlay.settings.read().position_y == 1300);

    {
        anchor_fixture anchor;
        const auto saved = anchor.export_config_settings();
        assert(anchor.validate_config_settings(saved));
        assert(anchor.apply_config_settings(saved));
        assert(saved.find("\"aim_delay\"") != std::string::npos);
        assert(anchor.apply_config_settings(R"({"camera_jitter":false,"jitter_ms":55,"camera_jitter_strength":0.7,"switch_delay":12})"));
        assert(!anchor.settings.camera_movement && anchor.settings.timing_variance == 55 &&
            anchor.settings.camera_strength == .7f && anchor.settings.switch_delay == 12);
        const auto before = anchor.export_config_settings();
        assert(!anchor.apply_config_settings(R"({"action_delay":45,"camera_jitter":"bad"})"));
        assert(anchor.export_config_settings() == before);
    }
    blatant_fixture aim;
    for (int value : {1,3,4}) {
        assert(aim.apply_config_settings("{\"aim_point\":" + std::to_string(value) + "}"));
        assert(static_cast<int>(aim.settings.point) == value);
    }
    assert(aim.apply_config_settings(R"({"aim_point":0})") && aim.settings.point == blatant_aim_engine::aim_point::body);
    assert(aim.apply_config_settings(R"({"aim_point":2})") && aim.settings.point == blatant_aim_engine::aim_point::adaptive);
    const auto aim_saved = aim.export_config_settings();
    assert(!aim.apply_config_settings(R"({"aim_point":9,"fov":15})"));
    assert(aim.export_config_settings() == aim_saved);
    auto color = chams{};
    color.visible_color[2] = std::numeric_limits<float>::infinity();
    assert(!modules::settings::normalize(color, chams::schema()));
    auto legit = legit_aim_engine::config{};
    legit.point = static_cast<legit_aim_engine::aim_point>(3);
    assert(!modules::settings::normalize(legit, legit_aim_engine::schema()));
    std::cout << "Remaining module contracts: stable keys, defaults, colors, lists, sparse enums, legacy EXP/anchor keys and atomic imports passed\n";
}
