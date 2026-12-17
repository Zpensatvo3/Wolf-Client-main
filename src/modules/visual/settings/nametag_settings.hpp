#pragma once
#include "../../core/setting_schema.hpp"

namespace module_settings
{
    struct nametag
    {
        float tag_scale = 1.0f;
        bool show_health = true;
        bool show_armor = true;
        bool show_durability = true;
        bool operator==(const nametag&) const = default;
        static std::span<const modules::settings::descriptor<nametag>> schema()
        {
            using model = nametag;
            using setting = modules::settings::descriptor<model>;
            static const setting fields[]{
                setting::number("scale", {"Scale##nametag"}, &model::tag_scale, 0.55f, 1.75f, "%.2f"),
                setting::toggle("show_health", {"Show Health##nametag"}, &model::show_health),
                setting::toggle("show_armor", {"Show Armor##nametag"}, &model::show_armor),
                setting::toggle("show_durability", {"Show Durability##nametag"}, &model::show_durability)
                    .when([](const model& c) { return c.show_armor; }),
            };
            return fields;
        }
    };
}
