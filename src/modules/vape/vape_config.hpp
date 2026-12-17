#pragma once

#include "../core/setting_schema.hpp"

namespace vape_settings
{
    struct config
    {
        bool weapons_only = true, protect_blocks = true, ignore_invisibles = true;
        float range = 4.8f, fov = 140.f, horizontal = 6.5f, vertical = 5.f;
        bool aim_vertical = false, strafe_increase = true, require_mouse = true;
        int sort = 0;
        int aim_mode = 1, target_area = 1; // Default to Adaptive + Closest
        bool operator==(const config&) const = default;
    };

    using setting = modules::settings::descriptor<config>;
    using label = modules::settings::label;

    inline std::span<const setting> schema()
    {
        static constexpr label engines[]{{"Simple"}, {"Adaptive"}};
        static constexpr label areas[]{{"Center"}, {"Closest"}};
        static constexpr label sorting[]{{"Angle"}, {"Distance"}, {"Health"},
            {"Armor"}, {"Threat"}};
        static const setting aim[]{
            setting::number("horizontal_speed", {"Tracking Speed"}, &config::horizontal, .1f, 20.f),
            setting::number("range", {"Range"}, &config::range, 1.f, 8.f, "%.1f m"),
            setting::number("fov", {"FOV"}, &config::fov, 10.f, 360.f, "%.0f deg"),
            setting::toggle("require_mouse", {"Click Only"}, &config::require_mouse),
            setting::toggle("weapons_only", {"Weapons Only"}, &config::weapons_only),
            setting::choice("engine", {"Mode"}, &config::aim_mode, engines),
            setting::toggle("aim_vertical", {"Vertical Aim"}, &config::aim_vertical),
            setting::number("vertical_speed", {"Vertical Speed"}, &config::vertical, .1f, 20.f, "%.1f", &config::aim_vertical),
            setting::toggle("strafe_increase", {"Strafe Boost"}, &config::strafe_increase),
            setting::choice("target_area", {"Aim Point"}, &config::target_area, areas),
            setting::choice("sort", {"Priority"}, &config::sort, sorting),
            setting::toggle("protect_blocks", {"Ignore Breaking Blocks"}, &config::protect_blocks),
            setting::toggle("ignore_invisibles", {"Ignore Invisibles"}, &config::ignore_invisibles),
        };
        return aim;
    }

    inline std::span<const setting> basic_schema() { return schema().first(5); }
    inline std::span<const setting> advanced_schema() { return schema().subspan(5); }

    inline bool normalize(config& candidate)
    {
        return modules::settings::normalize(candidate, schema());
    }
    inline bool visit(modules::config_visitor& visitor, config& live)
    {
        return modules::settings::visit(visitor, live, schema(), "Vape: invalid or non-finite settings.");
    }
}
