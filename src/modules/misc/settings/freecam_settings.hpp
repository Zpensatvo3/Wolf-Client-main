#pragma once

#include "../../core/setting_schema.hpp"

namespace module_settings
{
    struct freecam
    {
        int flight_mode = 0;      // 0 = Horizontal, 1 = 3D Look
        int control_mode = 0;     // 0 = Camera, 1 = Player (parked camera)
        float speed = 1.0f;
        float vertical_speed = 0.8f;
        float sprint_multiplier = 2.0f;
        float slow_multiplier = 0.35f;
        float smoothing = 0.25f;
        int max_distance = 0;     // 0 = Unlimited
        bool lock_player_rotation = true;
        bool disable_on_damage = true;
        bool reset_on_enable = true;
        bool show_body_box = true;
        bool show_body_tracer = true;
        bool show_hud = true;
        bool operator==(const freecam&) const = default;

        static std::span<const modules::settings::descriptor<freecam>> schema()
        {
            using model = freecam;
            using setting = modules::settings::descriptor<model>;
            static constexpr modules::settings::label flight_modes[]{{"Horizontal"}, {"3D Look"}};
            static constexpr modules::settings::label control_modes[]{{"Camera"}, {"Player"}};
            static const setting fields[]{
                setting::choice("flight_mode", {"Flight Mode"}, &model::flight_mode, flight_modes),
                setting::choice("control_mode", {"Control Target"}, &model::control_mode, control_modes),
                setting::number("speed", {"Horizontal Speed"}, &model::speed, 0.1f, 5.0f, "%.1f"),
                setting::number("vertical_speed", {"Vertical Speed"}, &model::vertical_speed, 0.1f, 5.0f, "%.1f"),
                setting::number("sprint_multiplier", {"Sprint Multiplier"}, &model::sprint_multiplier, 1.0f, 4.0f, "%.1fx"),
                setting::number("slow_multiplier", {"Precision (Alt)"}, &model::slow_multiplier, 0.1f, 1.0f, "%.2fx"),
                setting::number("smoothing", {"Smoothness"}, &model::smoothing, 0.0f, 0.92f, "%.2f"),
                setting::integer("max_distance", {"Max Distance (0=Off)"}, &model::max_distance, 0, 256, "%d m"),
                setting::toggle("lock_player_rotation", {"Lock Player Rotation"}, &model::lock_player_rotation)
                    .when([](const model& c) { return c.control_mode == 0; }),
                setting::toggle("disable_on_damage", {"Disable On Damage"}, &model::disable_on_damage),
                setting::toggle("reset_on_enable", {"Reset On Enable"}, &model::reset_on_enable),
                setting::toggle("show_body_box", {"Show Body Box"}, &model::show_body_box),
                setting::toggle("show_body_tracer", {"Show Body Tracer"}, &model::show_body_tracer),
                setting::toggle("show_hud", {"Show Telemetry HUD"}, &model::show_hud),
            };
            return fields;
        }
    };
}
