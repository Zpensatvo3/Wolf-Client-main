#pragma once

#include "../../core/setting_schema.hpp"
#include <string>
#include <vector>

namespace module_settings
{
    struct macro
    {
        int cooldown_ms = 250;
        bool block_in_menus = true;
        std::vector<std::string> entries{};
        bool operator==(const macro&) const = default;

        static std::span<const modules::settings::descriptor<macro>> schema()
        {
            using model = macro;
            using setting = modules::settings::descriptor<model>;
            static const setting fields[]{
                setting::integer("cooldown_ms", {"Cooldown"}, &model::cooldown_ms, 0, 5000, "%d ms"),
                setting::toggle("block_in_menus", {"Block In Menus"}, &model::block_in_menus),
                setting::string_list("entries", {"entries"}, &model::entries).hidden(),
            };
            return fields;
        }
    };
}
