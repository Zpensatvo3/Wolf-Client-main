#pragma once
#include "../../core/setting_schema.hpp"

namespace module_settings
{
    struct crystal_aura
    {
        int target_mode = 0;
        int switch_delay_ms = 60;
        int confirm_timeout_ms = 1200;
        bool place_enabled = true, break_enabled = true, auto_switch = true, restore_slot = true;
        bool support = true, damage_check = true;
        int place_delay_ms = 100, break_delay_ms = 100;
        float target_range = 6.f, place_range = 4.5f, break_range = 3.f;
        float min_damage = 2.f, max_self_damage = 12.f;
        bool operator==(const crystal_aura&) const = default;
        static std::span<const modules::settings::descriptor<crystal_aura>> schema()
        {
            using d = modules::settings::descriptor<crystal_aura>;
            static const modules::settings::label targets[]{
                {"Players"}, {"Players + Mobs"},
                {"Mobs Only (Test)"}
            };
            static const d fields[]{
                d::choice("target_mode", {"Targets"}, &crystal_aura::target_mode, targets)
                    .section("Targeting").tip("Choose whether Crystal Aura targets players, mobs, or both."),
                d::toggle("place_enabled", {"Place Crystals"}, &crystal_aura::place_enabled)
                    .section("Placement & Break").tip("Automatically places end crystals on valid obsidian/bedrock."),
                d::toggle("break_enabled", {"Break Crystals"}, &crystal_aura::break_enabled)
                    .tip("Detonates nearby crystals that deal profitable target damage."),
                d::toggle("auto_switch", {"Auto Switch"}, &crystal_aura::auto_switch)
                    .tip("Temporarily swaps to obsidian/crystals in your hotbar."),
                d::toggle("restore_slot", {"Restore Slot"}, &crystal_aura::restore_slot)
                    .when([](const crystal_aura& s) { return s.auto_switch; })
                    .tip("Returns to your previous hotbar slot after crystal actions."),
                d::toggle("support", {"Place Obsidian Support"}, &crystal_aura::support)
                    .when([](const crystal_aura& s) { return s.place_enabled; })
                    .tip("Places an obsidian block underneath when no crystal base exists."),
                d::number("target_range", {"Target Range"}, &crystal_aura::target_range, 1.f, 12.f, "%.1f")
                    .section("Ranges & Delays"),
                d::number("place_range", {"Place Range"}, &crystal_aura::place_range, 1.f, 6.f, "%.1f")
                    .when([](const crystal_aura& s) { return s.place_enabled; }),
                d::number("break_range", {"Break Range"}, &crystal_aura::break_range, 1.f, 6.f, "%.1f")
                    .when([](const crystal_aura& s) { return s.break_enabled; }),
                d::integer("place_delay_ms", {"Place Delay"}, &crystal_aura::place_delay_ms, 0, 1000, "%d ms")
                    .when([](const crystal_aura& s) { return s.place_enabled; }),
                d::integer("break_delay_ms", {"Break Delay"}, &crystal_aura::break_delay_ms, 0, 1000, "%d ms")
                    .when([](const crystal_aura& s) { return s.break_enabled; }),
                d::toggle("damage_check", {"Self / Friend Protection"}, &crystal_aura::damage_check)
                    .section("Safety & Sync").tip("Blocks explosions that exceed Max Self Damage or harm friends."),
                d::number("min_damage", {"Minimum Target Damage"}, &crystal_aura::min_damage, 0.f, 36.f, "%.1f"),
                d::number("max_self_damage", {"Maximum Self Damage"}, &crystal_aura::max_self_damage, 0.f, 36.f, "%.1f")
                    .when([](const crystal_aura& s) { return s.damage_check; }),
                d::integer("switch_delay_ms", {"Slot Switch Delay"}, &crystal_aura::switch_delay_ms, 50, 300, "%d ms")
                    .tip("Delay after switching hotbar slots before interacting."),
                d::integer("confirm_timeout_ms", {"Result Timeout"}, &crystal_aura::confirm_timeout_ms, 500, 3000, "%d ms")
                    .tip("Maximum wait time for server placement/break confirmation.")
            };
            return fields;
        }
    };
}
