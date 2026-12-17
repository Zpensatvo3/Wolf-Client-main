#pragma once
#include "../../core/setting_schema.hpp"

namespace module_settings
{
    struct glint
    {
        int style = 0;
        int color_mode = 0;
        float color[4]{ .45f, .72f, 1.0f, 1.0f };
        float secondary_color[4]{ .92f, .40f, 1.0f, 1.0f };
        float intensity = 1.0f;
        float speed = 1.0f;
        float scale = 1.0f;
        bool pulse = false;
        bool items = true;
        bool armor = true;

        bool operator==(const glint&) const = default;

        static std::span<const modules::settings::descriptor<glint>> schema()
        {
            using d = modules::settings::descriptor<glint>;
            static constexpr modules::settings::label styles[]{
                { "Vanilla Tint" }, { "Smooth Wave" }, { "Sparkle" },
                { "Diagonal Stripes" }, { "Grid" }, { "Off (Hide)" }
            };
            static constexpr modules::settings::label color_modes[]{
                { "Custom" }, { "Theme" }, { "Rainbow" }, { "Dual Gradient" }
            };
            static const d fields[]{
                d::choice("style", { "Style" }, &glint::style, styles),
                d::choice("color_mode", { "Color Mode" }, &glint::color_mode, color_modes)
                    .when([](const glint& c) { return c.style != 5; }),
                d::color("color", { "Primary Color" }, &glint::color)
                    .when([](const glint& c) { return c.style != 5 && (c.color_mode == 0 || c.color_mode == 3); }),
                d::color("secondary_color", { "Secondary Color" }, &glint::secondary_color)
                    .when([](const glint& c) { return c.style != 5 && c.color_mode == 3; }),
                d::number("intensity", { "Intensity" }, &glint::intensity, 0.1f, 2.0f, "%.2fx")
                    .when([](const glint& c) { return c.style != 5; }),
                d::number("scale", { "Pattern Scale" }, &glint::scale, 0.5f, 3.0f, "%.2fx")
                    .when([](const glint& c) { return c.style >= 1 && c.style <= 4; }),
                d::toggle("pulse", { "Pulse" }, &glint::pulse)
                    .when([](const glint& c) { return c.style != 5; }),
                d::number("speed", { "Animation Speed" }, &glint::speed, 0.1f, 4.0f, "%.1fx")
                    .when([](const glint& c) { return c.style != 5 && (c.color_mode == 2 || c.color_mode == 3 || c.pulse || c.style == 2); }),
                d::toggle("items", { "Apply to Items" }, &glint::items),
                d::toggle("armor", { "Apply to Armor" }, &glint::armor)
            };
            return fields;
        }
    };
}
