#pragma once

#include "../../core/setting_schema.hpp"

namespace module_settings
{
    struct strafe
    {
        int mode = 0; // 0 = Smooth, 1 = Strict, 2 = Instant
        int air_strength = 65;
        int ground_strength = 35;
        int max_turn_deg = 45;
        bool sprint_only = false;
        bool pause_on_hurt = true;
        int hurt_grace_ticks = 2;
        bool pause_while_sneaking = true;
        bool pause_while_using_item = true;
        bool stop_on_release = false;
        bool operator==(const strafe&) const = default;

        static std::span<const modules::settings::descriptor<strafe>> schema()
        {
            using model = strafe;
            using setting = modules::settings::descriptor<model>;
            static constexpr modules::settings::label modes[]{{"Smooth"}, {"Strict"}, {"Instant"}};
            static const setting fields[]{
                setting::choice("mode", {"Mode"}, &model::mode, modes)
                    .section("Motion").tip("Smooth blends velocity gently; Strict caps turn rate; Instant snaps direction."),
                setting::integer("air_strength", {"Air Strength"}, &model::air_strength, 0, 100, "%d%%")
                    .tip("How strongly airborne horizontal momentum follows movement keys."),
                setting::integer("ground_strength", {"Ground Strength"}, &model::ground_strength, 0, 100, "%d%%")
                    .tip("Ground redirection responsiveness while turning."),
                setting::integer("max_turn_deg", {"Max Turn Angle"}, &model::max_turn_deg, 5, 180, "%d deg")
                    .when([](const model& c) { return c.mode == 1; })
                    .tip("Maximum yaw redirection per tick in Strict mode."),
                setting::toggle("sprint_only", {"Sprint Only"}, &model::sprint_only)
                    .section("Safety Guards").tip("Only assist strafing while sprinting."),
                setting::toggle("pause_on_hurt", {"Pause On Hurt"}, &model::pause_on_hurt)
                    .tip("Temporarily pauses redirection after taking knockback."),
                setting::integer("hurt_grace_ticks", {"Hurt Grace"}, &model::hurt_grace_ticks, 0, 10, "%d ticks")
                    .when([](const model& c) { return c.pause_on_hurt; })
                    .tip("Ticks to wait after damage before resuming strafe."),
                setting::toggle("pause_while_sneaking", {"Pause While Sneaking"}, &model::pause_while_sneaking),
                setting::toggle("pause_while_using_item", {"Pause While Using Items"}, &model::pause_while_using_item),
                setting::toggle("stop_on_release", {"Stop On Release"}, &model::stop_on_release)
                    .tip("Cancels residual drift when movement keys are released (auto-yields to Fast Stop)."),
            };
            return fields;
        }
    };
}
