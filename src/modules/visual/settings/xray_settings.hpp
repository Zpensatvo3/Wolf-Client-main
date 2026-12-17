#pragma once

#include "../../core/setting_schema.hpp"
#include <string>
#include <vector>

namespace module_settings
{
    struct xray
    {
        bool full_bright = true;
        bool show_fluids = true;
        bool show_containers = true;
        bool exposed_only = false;
        std::vector<std::string> selected_blocks = {
            "minecraft:diamond_ore", "minecraft:deepslate_diamond_ore",
            "minecraft:ancient_debris",
            "minecraft:emerald_ore", "minecraft:deepslate_emerald_ore",
            "minecraft:gold_ore", "minecraft:deepslate_gold_ore", "minecraft:nether_gold_ore",
            "minecraft:iron_ore", "minecraft:deepslate_iron_ore",
            "minecraft:redstone_ore", "minecraft:deepslate_redstone_ore",
            "minecraft:lapis_ore", "minecraft:deepslate_lapis_ore",
            "minecraft:coal_ore", "minecraft:deepslate_coal_ore",
            "minecraft:copper_ore", "minecraft:deepslate_copper_ore",
            "minecraft:nether_quartz_ore",
            "minecraft:obsidian", "minecraft:crying_obsidian"
        };
        bool operator==(const xray&) const = default;

        static std::span<const modules::settings::descriptor<xray>> schema()
        {
            using model = xray;
            using setting = modules::settings::descriptor<model>;
            static const setting fields[]{
                setting::toggle("full_bright", {"Full Bright (Light + Gamma)"}, &model::full_bright),
                setting::toggle("show_fluids", {"Show Lava & Water"}, &model::show_fluids),
                setting::toggle("show_containers", {"Show Chests & Spawners"}, &model::show_containers),
                setting::toggle("exposed_only", {"Exposed Only (Anti-Xray)"}, &model::exposed_only),
                setting::string_list("selected_blocks", {"selected_blocks"}, &model::selected_blocks).hidden(),
            };
            return fields;
        }
    };
}
