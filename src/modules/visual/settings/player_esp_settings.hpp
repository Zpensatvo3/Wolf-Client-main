#pragma once
#include "../../core/setting_schema.hpp"

namespace module_settings
{
    struct player_esp
    {
        int esp_mode = 0; // 0: 2D Box, 1: Corners, 2: 3D Box, 3: None
        float box_thickness = 1.5f;
        float box_rounding = 2.0f;
        float corner_length = 0.28f;
        bool box_outline = true;
        bool box_fill = false;
        float fill_opacity = 0.16f;
        bool gradient_box = false;

        bool use_theme_color = false;
        float esp_color[4] = { 0.35f, 0.75f, 1.0f, 1.0f };
        float esp_color_secondary[4] = { 0.72f, 0.42f, 1.0f, 1.0f };
        bool friend_color_override = true;
        float friend_color[4] = { 0.25f, 0.95f, 0.55f, 1.0f };
        bool ignore_friends = false;
        bool show_invisibles = true;

        bool show_health = true;
        int health_position = 0;   // 0: Left, 1: Right, 2: Bottom
        int health_color_mode = 0; // 0: Dynamic, 1: Custom, 2: Theme
        float health_custom_color[4] = { 0.30f, 0.92f, 0.52f, 1.0f };
        bool health_text = false;

        bool show_names = true;
        bool show_distance = true;
        bool name_background = true;

        bool show_tracers = false;
        int tracer_origin = 0; // 0: Bottom, 1: Center

        float max_distance = 128.f;
        float fov_value = 70.f;
        bool use_game_fov = true;

        bool operator==(const player_esp&) const = default;

        static std::span<const modules::settings::descriptor<player_esp>> schema()
        {
            using model = player_esp;
            using setting = modules::settings::descriptor<model>;
            static constexpr modules::settings::label esp_mode_labels[]{
                {"2D Box"}, {"Corners"}, {"3D Box"}, {"None"}
            };
            static constexpr modules::settings::label health_pos_labels[]{
                {"Left"}, {"Right"}, {"Bottom"}
            };
            static constexpr modules::settings::label health_color_labels[]{
                {"Dynamic"}, {"Custom"}, {"Theme"}
            };
            static constexpr modules::settings::label tracer_origin_labels[]{
                {"Bottom"}, {"Center"}
            };
            static const setting fields[]{
                setting::choice("esp_mode", {"Style"}, &model::esp_mode, esp_mode_labels)
                    .section("Box Geometry").tip("Select clean 2D frame, corner brackets, 3D wireframe, or bars only."),
                setting::number("box_thickness", {"Thickness"}, &model::box_thickness, 0.5f, 5.0f, "%.1f")
                    .when([](const model& c) { return c.esp_mode != 3; }),
                setting::number("box_rounding", {"Rounding"}, &model::box_rounding, 0.0f, 10.0f, "%.1f")
                    .when([](const model& c) { return c.esp_mode == 0; }),
                setting::number("corner_length", {"Corner Length"}, &model::corner_length, 0.12f, 0.45f, "%.2f")
                    .when([](const model& c) { return c.esp_mode == 1; }),
                setting::toggle("box_outline", {"Box Outline"}, &model::box_outline)
                    .when([](const model& c) { return c.esp_mode != 3; })
                    .tip("Adds a crisp 1px dark outer stroke for contrast on bright terrain."),
                setting::toggle("box_fill", {"Box Fill"}, &model::box_fill)
                    .when([](const model& c) { return c.esp_mode == 0 || c.esp_mode == 1; }),
                setting::number("fill_opacity", {"Fill Opacity"}, &model::fill_opacity, 0.0f, 0.65f, "%.2f")
                    .when([](const model& c) { return c.esp_mode == 2 || ((c.esp_mode == 0 || c.esp_mode == 1) && c.box_fill); }),
                setting::toggle("gradient_box", {"Vertical Gradient"}, &model::gradient_box)
                    .when([](const model& c) { return c.esp_mode != 3; }),

                setting::toggle("use_theme_color", {"Use Theme Color"}, &model::use_theme_color)
                    .section("Colors").tip("Syncs ESP box colors with the active OneStep UI theme."),
                setting::color("esp_color", {"ESP Color"}, &model::esp_color)
                    .when([](const model& c) { return !c.use_theme_color; }),
                setting::color("esp_color_secondary", {"Secondary Color"}, &model::esp_color_secondary)
                    .when([](const model& c) { return !c.use_theme_color && c.gradient_box && c.esp_mode != 3; }),

                setting::toggle("show_health", {"Show Health"}, &model::show_health)
                    .section("Health Bar"),
                setting::choice("health_position", {"Health Side"}, &model::health_position, health_pos_labels)
                    .when([](const model& c) { return c.show_health; }),
                setting::choice("health_color_mode", {"Health Color"}, &model::health_color_mode, health_color_labels)
                    .when([](const model& c) { return c.show_health; }),
                setting::color("health_custom_color", {"Health Custom Color"}, &model::health_custom_color)
                    .when([](const model& c) { return c.show_health && c.health_color_mode == 1; }),
                setting::toggle("health_text", {"Health Value"}, &model::health_text)
                    .when([](const model& c) { return c.show_health; }),

                setting::toggle("show_names", {"Show Names"}, &model::show_names)
                    .section("Labels & Tracers"),
                setting::toggle("show_distance", {"Show Distance"}, &model::show_distance),
                setting::toggle("name_background", {"Label Backdrop"}, &model::name_background)
                    .when([](const model& c) { return c.show_names || c.show_distance; }),
                setting::toggle("show_tracers", {"Tracers"}, &model::show_tracers),
                setting::choice("tracer_origin", {"Tracer Origin"}, &model::tracer_origin, tracer_origin_labels)
                    .when([](const model& c) { return c.show_tracers; }),

                setting::toggle("ignore_friends", {"Ignore Friends"}, &model::ignore_friends)
                    .section("Filters & Projection"),
                setting::toggle("friend_color_override", {"Highlight Friends"}, &model::friend_color_override)
                    .when([](const model& c) { return !c.ignore_friends; }),
                setting::color("friend_color", {"Friend Color"}, &model::friend_color)
                    .when([](const model& c) { return !c.ignore_friends && c.friend_color_override; }),
                setting::toggle("show_invisibles", {"Show Invisibles"}, &model::show_invisibles),
                setting::number("max_distance", {"Max Distance"}, &model::max_distance, 16.f, 256.f, "%.0fm"),
                setting::toggle("use_game_fov", {"Use Game FOV"}, &model::use_game_fov),
                setting::number("fov", {"FOV"}, &model::fov_value, 30.f, 120.f, "%.0f")
                    .when([](const model& c) { return !c.use_game_fov; }),
            };
            return fields;
        }
    };
}
