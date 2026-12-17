#pragma once

#include "../../core/setting_schema.hpp"

namespace module_settings
{
    struct inventory_profile
    {
        int delay_ms = 90;
        bool random_delay = true;
        int max_delay_ms = 145;
        bool only_in_inventory = true;
        bool prefer_best_tier = true;
        int slot_1 = 0;
        int slot_2 = 0;
        int slot_3 = 0;
        int slot_4 = 0;
        int slot_5 = 0;
        int slot_6 = 0;
        int slot_7 = 0;
        int slot_8 = 0;
        int slot_9 = 0;
        bool operator==(const inventory_profile&) const = default;

        static std::span<const modules::settings::descriptor<inventory_profile>> schema()
        {
            using model = inventory_profile;
            using setting = modules::settings::descriptor<model>;
            static constexpr modules::settings::label categories[]{
                {"Off"}, {"Sword"}, {"Axe"}, {"Pickaxe"}, {"Shovel"},
                {"Bow / Crossbow"}, {"Mace"}, {"Blocks"}, {"Ender Pearl"}, {"Golden Apple"},
                {"Food"}, {"Totem"}, {"Potion"}, {"Wind Charge"}, {"Water Bucket"},
                {"End Crystal"}, {"Anchor"}, {"Glowstone"}, {"Shield"}, {"Cobweb"}, {"Firework"},
            };
            static const setting fields[]{
                setting::integer("delay_ms", {"Swap Delay"}, &model::delay_ms, 30, 600, "%d ms"),
                setting::toggle("random_delay", {"Randomize Delay"}, &model::random_delay),
                setting::integer("max_delay_ms", {"Max Delay"}, &model::max_delay_ms, 30, 800, "%d ms", &model::delay_ms)
                    .when([](const model& c) { return c.random_delay; }),
                setting::toggle("only_in_inventory", {"Only In Inventory"}, &model::only_in_inventory),
                setting::toggle("prefer_best_tier", {"Prefer Best Tier"}, &model::prefer_best_tier),
                setting::choice("slot_1", {"Hotbar 1"}, &model::slot_1, categories),
                setting::choice("slot_2", {"Hotbar 2"}, &model::slot_2, categories),
                setting::choice("slot_3", {"Hotbar 3"}, &model::slot_3, categories),
                setting::choice("slot_4", {"Hotbar 4"}, &model::slot_4, categories),
                setting::choice("slot_5", {"Hotbar 5"}, &model::slot_5, categories),
                setting::choice("slot_6", {"Hotbar 6"}, &model::slot_6, categories),
                setting::choice("slot_7", {"Hotbar 7"}, &model::slot_7, categories),
                setting::choice("slot_8", {"Hotbar 8"}, &model::slot_8, categories),
                setting::choice("slot_9", {"Hotbar 9"}, &model::slot_9, categories),
            };
            return fields;
        }
    };
}
