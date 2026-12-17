#pragma once

#include "../../core/setting_schema.hpp"

namespace module_settings
{
    struct fly
    {
        int mode = 0;               // 0 = Motion, 1 = Abilities, 2 = Glide
        float speed = 1.2f;
        float vertical_speed = 1.0f;
        float sprint_multiplier = 1.5f;
        float glide_speed = 0.06f;
        bool anti_kick = true;
        int anti_kick_interval = 35;
        bool stop_on_disable = true;
        bool operator==(const fly&) const = default;

        static std::span<const modules::settings::descriptor<fly>> schema()
        {
            using model = fly;
            using setting = modules::settings::descriptor<model>;
            static constexpr modules::settings::label modes[]{
                {"Motion"}, {"Abilities"}, {"Glide"}
            };
            static const setting fields[]{
                setting::choice("mode", {"Mode"}, &model::mode, modes),
                setting::number("speed", {"Horizontal Speed"}, &model::speed, 0.2f, 5.0f, "%.1f"),
                setting::number("vertical_speed", {"Vertical Speed"}, &model::vertical_speed, 0.2f, 4.0f, "%.1f")
                    .when([](const model& c) { return c.mode == 0; }),
                setting::number("sprint_multiplier", {"Sprint Multiplier"}, &model::sprint_multiplier, 1.0f, 3.0f, "%.1fx")
                    .when([](const model& c) { return c.mode != 1; }),
                setting::number("glide_speed", {"Glide Descent"}, &model::glide_speed, 0.01f, 0.40f, "%.2f")
                    .when([](const model& c) { return c.mode == 2; }),
                setting::toggle("anti_kick", {"Anti-Kick"}, &model::anti_kick),
                setting::integer("anti_kick_interval", {"Anti-Kick Interval"}, &model::anti_kick_interval, 15, 75, "%d ticks")
                    .when([](const model& c) { return c.anti_kick; }),
                setting::toggle("stop_on_disable", {"Stop On Disable"}, &model::stop_on_disable),
            };
            return fields;
        }
    };
}
