#pragma once

#include "../../core/setting_schema.hpp"

namespace module_settings
{
    struct glow_esp
    {
        int mode = 0;       // 0 = Styled, 1 = Vanilla
        int color_mode = 0; // 0 = Theme, 1 = Custom, 2 = Health
        bool through_walls = true;
        bool pulse = true;
        bool ignore_friends = false;
        bool friend_color_enabled = true;
        bool show_invisible = false;
        float glow_strength = 0.90f;
        float glow_radius = 12.0f;
        float outline_width = 1.6f;
        float inner_tint = 0.10f;
        float visible_color[4]{0.60f, 0.32f, 1.0f, 1.0f};
        float hidden_color[4]{0.94f, 0.25f, 0.36f, 1.0f};
        float friend_color[4]{0.19f, 0.84f, 1.0f, 1.0f};
        bool operator==(const glow_esp&) const = default;

        static std::span<const modules::settings::descriptor<glow_esp>> schema()
        {
            using d = modules::settings::descriptor<glow_esp>;
            static constexpr modules::settings::label modes[]{
                {"Styled"}, {"Vanilla"}
            };
            static constexpr modules::settings::label color_modes[]{
                {"Theme"}, {"Custom"}, {"Health"}
            };
            static const d fields[]{
                d::choice("mode", {"Mode"}, &glow_esp::mode, modes),
                d::choice("color_mode", {"Color Mode"}, &glow_esp::color_mode, color_modes)
                    .when([](const glow_esp& c) { return c.mode == 0; }),
                d::color("visible_color", {"Color"}, &glow_esp::visible_color)
                    .when([](const glow_esp& c) { return c.mode == 0 && c.color_mode == 1; }),
                d::toggle("through_walls", {"Through Walls"}, &glow_esp::through_walls)
                    .when([](const glow_esp& c) { return c.mode == 0; }),
                d::color("hidden_color", {"Hidden Color"}, &glow_esp::hidden_color)
                    .when([](const glow_esp& c) { return c.mode == 0 && c.color_mode == 1 && c.through_walls; }),
                d::number("glow_strength", {"Glow Strength"}, &glow_esp::glow_strength, 0.15f, 1.0f, "%.2f")
                    .when([](const glow_esp& c) { return c.mode == 0; }),
                d::number("glow_radius", {"Glow Spread"}, &glow_esp::glow_radius, 3.0f, 24.0f, "%.0f px")
                    .when([](const glow_esp& c) { return c.mode == 0; }),
                d::number("outline_width", {"Outline Width"}, &glow_esp::outline_width, 0.8f, 3.0f, "%.1f px")
                    .when([](const glow_esp& c) { return c.mode == 0; }),
                d::number("inner_tint", {"Inner Tint"}, &glow_esp::inner_tint, 0.0f, 0.45f, "%.2f")
                    .when([](const glow_esp& c) { return c.mode == 0; }),
                d::toggle("pulse", {"Pulse Glow"}, &glow_esp::pulse)
                    .when([](const glow_esp& c) { return c.mode == 0; }),
                d::toggle("ignore_friends", {"Ignore Friends"}, &glow_esp::ignore_friends)
                    .when([](const glow_esp& c) { return c.mode == 0; }),
                d::toggle("friend_color_enabled", {"Friend Color"}, &glow_esp::friend_color_enabled)
                    .when([](const glow_esp& c) { return c.mode == 0 && !c.ignore_friends; }),
                d::color("friend_color", {"Friend Tint"}, &glow_esp::friend_color)
                    .when([](const glow_esp& c) { return c.mode == 0 && !c.ignore_friends && c.friend_color_enabled; }),
                d::toggle("show_invisible", {"Show Invisible"}, &glow_esp::show_invisible)
                    .when([](const glow_esp& c) { return c.mode == 0; }),
            };
            return fields;
        }
    };
}
