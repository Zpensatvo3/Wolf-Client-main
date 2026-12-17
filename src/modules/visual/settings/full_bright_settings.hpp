#pragma once

#include "../../core/setting_schema.hpp"

namespace module_settings
{
    struct full_bright
    {
        int mode = 0; // 0 = Gamma, 1 = Night Vision
        bool operator==(const full_bright&) const = default;

        static std::span<const modules::settings::descriptor<full_bright>> schema()
        {
            using d = modules::settings::descriptor<full_bright>;
            static constexpr modules::settings::label modes[]{
                {"Gamma"},
                {"Night Vision"}
            };
            static const d fields[]{
                d::choice("mode", {"Mode"}, &full_bright::mode, modes),
            };
            return fields;
        }
    };
}
