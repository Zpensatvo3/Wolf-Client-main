#pragma once
#include "../../core/setting_schema.hpp"

namespace module_settings
{
    struct auto_pre_hit
    {
        int preferred_sword_slot = 1;
        bool operator==(const auto_pre_hit&) const = default;
        static std::span<const modules::settings::descriptor<auto_pre_hit>> schema()
        {
            using model = auto_pre_hit;
            using setting = modules::settings::descriptor<model>;
            static const setting fields[]{
                setting::integer("preferred_sword_slot", {"Preferred Sword Slot"}, &model::preferred_sword_slot, 1, 9, "Slot %d"),
            };
            return fields;
        }
    };
}
