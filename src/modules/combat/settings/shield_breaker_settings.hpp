#pragma once
#include "../../core/setting_schema.hpp"

namespace module_settings
{
    struct shield_breaker
    {
        int config_axe_slot = 1;
        bool switch_back = true;
        int return_delay = 50;
        bool operator==(const shield_breaker&) const = default;
        static std::span<const modules::settings::descriptor<shield_breaker>> schema()
        {
            using model = shield_breaker;
            using setting = modules::settings::descriptor<model>;
            static const setting fields[]{
                setting::integer("axe_slot", {"Preferred Axe Slot"}, &model::config_axe_slot, 1, 9, "Slot %d")
                    .tip("Hotbar axe slot checked first when attacking a blocking player."),
                setting::toggle("switch_back", {"Switch Back"}, &model::switch_back)
                    .tip("Restore your previous hotbar slot on the next tick after breaking the shield."),
                setting::integer("return_delay", {"Return Delay"}, &model::return_delay, 0, 250, "%d ms")
                    .when([](const shield_breaker& c) { return c.switch_back; })
                    .tip("Minimum delay after your attack before switching back."),
            };
            return fields;
        }
    };
}
