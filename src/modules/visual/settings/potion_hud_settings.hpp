#pragma once
#include "../../core/setting_schema.hpp"

namespace module_settings
{
    struct potion_hud
    {
        float pos_x = 18.f;
        float pos_y = 220.f;
        float scale = 1.0f;
        float opacity = 0.85f;
        bool show_when_empty = false;
        bool color_by_effect = false;

        bool operator==(const potion_hud&) const = default;

        static std::span<const modules::settings::descriptor<potion_hud>> schema()
        {
            using d = modules::settings::descriptor<potion_hud>;
            static const d fields[]{
                d::number("pos_x", { "Position X" }, &potion_hud::pos_x, 0.f, 3840.f, "%.0f"),
                d::number("pos_y", { "Position Y" }, &potion_hud::pos_y, 0.f, 2160.f, "%.0f"),
                d::number("scale", { "Scale" }, &potion_hud::scale, 0.50f, 2.0f, "%.2fx"),
                d::number("opacity", { "Opacity" }, &potion_hud::opacity, 0.25f, 1.0f, "%.2f"),
                d::toggle("show_when_empty", { "Show When Empty" }, &potion_hud::show_when_empty),
                d::toggle("color_by_effect", { "Color Names By Effect" }, &potion_hud::color_by_effect)
            };
            return fields;
        }
    };
}
