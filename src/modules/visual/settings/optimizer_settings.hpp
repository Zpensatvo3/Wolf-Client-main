#pragma once
#include "../../core/setting_schema.hpp"

namespace module_settings
{
    struct optimizer
    {
        bool no_fire = true;
        bool no_water = true;
        bool no_hurt_cam = false;
        bool mini_totem = true;
        float totem_scale = 0.50f;
        float totem_y = -0.15f;

        bool no_entity_shadows = true;
        int particle_mode = 1;
        float entity_distance = 0.85f;

        bool operator==(const optimizer&) const = default;

        static std::span<const modules::settings::descriptor<optimizer>> schema()
        {
            using d = modules::settings::descriptor<optimizer>;
            static constexpr modules::settings::label particles[]{
                { "Vanilla" }, { "Decreased" }, { "Minimal" }
            };
            static const d fields[]{
                d::toggle("no_fire", { "No Fire Overlay" }, &optimizer::no_fire),
                d::toggle("no_water", { "No Water Overlay" }, &optimizer::no_water),
                d::toggle("no_hurt_cam", { "No Hurt Cam" }, &optimizer::no_hurt_cam),
                d::toggle("mini_totem", { "Mini Totem" }, &optimizer::mini_totem),
                d::number("totem_scale", { "Totem Scale" }, &optimizer::totem_scale, 0.25f, 1.0f, "%.2fx")
                    .when([](const optimizer& c) { return c.mini_totem; }),
                d::number("totem_y", { "Totem Vertical Offset" }, &optimizer::totem_y, -0.40f, 0.40f, "%+.2f")
                    .when([](const optimizer& c) { return c.mini_totem; }),
                d::toggle("no_entity_shadows", { "Disable Entity Shadows" }, &optimizer::no_entity_shadows),
                d::choice("particle_mode", { "Particles" }, &optimizer::particle_mode, particles),
                d::number("entity_distance", { "Entity Distance" }, &optimizer::entity_distance, 0.50f, 1.0f, "%.2fx")
            };
            return fields;
        }
    };
}
