#pragma once

#include "../../core/setting_schema.hpp"

namespace module_settings
{
    struct strafe
    {
        int mode = 0; // 0 = Normal, 1 = Air Only, 2 = Combat
        int hold_ticks = 6;
        int jitter_ticks = 3;
        bool natural_gap = true;
        bool sprint_only = true;
        bool pause_on_hurt = true;
        int hurt_grace_ticks = 2;
        bool pause_while_sneaking = true;
        bool pause_while_using_item = true;
        bool operator==(const strafe&) const = default;

        static std::span<const modules::settings::descriptor<strafe>> schema()
        {
            using model = strafe;
            using setting = modules::settings::descriptor<model>;
            static constexpr modules::settings::label modes[]{{"Normal"}, {"Air Only"}, {"Combat"}};
            static const setting fields[]{
                setting::choice("mode", {"Mode"}, &model::mode, modes)
                    .section("Strafe Input").tip("Weaves A/D using real KeyBindings on client ticks (zero setVelocity)."),
                setting::integer("hold_ticks", {"Hold Ticks"}, &model::hold_ticks, 2, 20, "%d ticks")
                    .tip("Base ticks held on each side before switching direction."),
                setting::integer("jitter_ticks", {"Delay Jitter"}, &model::jitter_ticks, 0, 8, "%d ticks")
                    .tip("Random extra ticks added per side so hold cadence never repeats mechanically."),
                setting::toggle("natural_gap", {"Natural Switch Gap"}, &model::natural_gap)
                    .tip("Inserts a brief 0-1 tick neutral gap between A and D transitions."),
                setting::toggle("sprint_only", {"Sprint Only"}, &model::sprint_only)
                    .section("Safety Guards").tip("Only weave while sprinting forward so careful movement stays untouched."),
                setting::toggle("pause_on_hurt", {"Pause On Hurt"}, &model::pause_on_hurt)
                    .tip("Temporarily releases strafe during damage/knockback ticks."),
                setting::integer("hurt_grace_ticks", {"Hurt Grace"}, &model::hurt_grace_ticks, 0, 10, "%d ticks")
                    .when([](const model& c) { return c.pause_on_hurt; })
                    .tip("Extra ticks to wait after knockback before resuming."),
                setting::toggle("pause_while_sneaking", {"Pause While Sneaking"}, &model::pause_while_sneaking),
                setting::toggle("pause_while_using_item", {"Pause While Using Items"}, &model::pause_while_using_item),
            };
            return fields;
        }
    };
}
