#pragma once
#include "../../core/setting_schema.hpp"

namespace module_settings
{
    struct ambience
    {
        // Northern Lights (Aurora Borealis)
        bool northern_lights = true;
        int aurora_palette = 0; // 0: Arctic, 1: Theme, 2: Solar, 3: Mystic, 4: Custom
        float aurora_primary[4]{ 0.10f, 0.96f, 0.62f, 1.0f };
        float aurora_secondary[4]{ 0.58f, 0.28f, 0.98f, 1.0f };
        int aurora_quality = 1; // 0: Subtle, 1: Rich, 2: Epic
        float aurora_intensity = 0.95f;
        float aurora_speed = 1.0f;
        float aurora_height = 0.34f;

        // Celestial sky elements
        bool stars = true;
        float star_brightness = 0.90f;
        bool shooting_stars = true;
        bool horizon_glow = true;
        float sky_contrast = 0.32f;

        // 3D World-space ambient particles
        int particles = 1; // 0: Off, 1: Fireflies, 2: Snowfall, 3: Sakura, 4: Stardust, 5: Embers
        int particle_count = 36;
        float particle_scale = 1.0f;
        float particle_opacity = 0.85f;

        // Client-side world mood (time & weather)
        int world_time = 0; // 0: Off, 1: Sunset, 2: Twilight, 3: Midnight, 4: Dawn, 5: Custom
        int custom_time = 18000;
        int weather = 0; // 0: Off, 1: Clear, 2: Rain, 3: Thunder

        bool operator==(const ambience&) const = default;

        static std::span<const modules::settings::descriptor<ambience>> schema()
        {
            using d = modules::settings::descriptor<ambience>;
            static constexpr modules::settings::label palettes[]{
                { "Arctic" }, { "Theme" }, { "Solar" }, { "Mystic" }, { "Custom" }
            };
            static constexpr modules::settings::label qualities[]{
                { "Subtle" }, { "Rich" }, { "Epic" }
            };
            static constexpr modules::settings::label particle_styles[]{
                { "Off" }, { "Fireflies" }, { "Snowfall" }, { "Sakura" }, { "Stardust" }, { "Embers" }
            };
            static constexpr modules::settings::label times[]{
                { "Off" }, { "Sunset" }, { "Twilight" }, { "Midnight" }, { "Dawn" }, { "Custom" }
            };
            static constexpr modules::settings::label weathers[]{
                { "Off" }, { "Clear" }, { "Rain" }, { "Thunder" }
            };
            static const d fields[]{
                d::toggle("northern_lights", { "Northern Lights" }, &ambience::northern_lights),
                d::choice("aurora_palette", { "Aurora Palette" }, &ambience::aurora_palette, palettes)
                    .when([](const ambience& c) { return c.northern_lights || c.horizon_glow || c.particles == 4; }),
                d::color("aurora_primary", { "Aurora Primary" }, &ambience::aurora_primary)
                    .when([](const ambience& c) { return c.aurora_palette == 4 && (c.northern_lights || c.horizon_glow || c.particles == 4); }),
                d::color("aurora_secondary", { "Aurora Secondary" }, &ambience::aurora_secondary)
                    .when([](const ambience& c) { return c.aurora_palette == 4 && (c.northern_lights || c.horizon_glow || c.particles == 4); }),
                d::choice("aurora_quality", { "Aurora Curtains" }, &ambience::aurora_quality, qualities)
                    .when([](const ambience& c) { return c.northern_lights; }),
                d::number("aurora_intensity", { "Aurora Intensity" }, &ambience::aurora_intensity, 0.15f, 1.50f, "%.2f")
                    .when([](const ambience& c) { return c.northern_lights; }),
                d::number("aurora_speed", { "Aurora Speed" }, &ambience::aurora_speed, 0.1f, 3.0f, "%.1fx")
                    .when([](const ambience& c) { return c.northern_lights || c.shooting_stars; }),
                d::number("aurora_height", { "Aurora Elevation" }, &ambience::aurora_height, 0.15f, 0.65f, "%.2f")
                    .when([](const ambience& c) { return c.northern_lights; }),
                d::toggle("stars", { "Starfield" }, &ambience::stars),
                d::number("star_brightness", { "Star Brightness" }, &ambience::star_brightness, 0.15f, 1.50f, "%.2f")
                    .when([](const ambience& c) { return c.stars; }),
                d::toggle("shooting_stars", { "Shooting Stars" }, &ambience::shooting_stars),
                d::toggle("horizon_glow", { "Horizon Glow" }, &ambience::horizon_glow),
                d::number("sky_contrast", { "Sky Contrast" }, &ambience::sky_contrast, 0.0f, 0.85f, "%.2f")
                    .when([](const ambience& c) { return c.northern_lights || c.stars || c.shooting_stars || c.horizon_glow; }),
                d::choice("particles", { "Ambient Particles" }, &ambience::particles, particle_styles),
                d::integer("particle_count", { "Particle Density" }, &ambience::particle_count, 12, 80, "%d")
                    .when([](const ambience& c) { return c.particles != 0; }),
                d::number("particle_scale", { "Particle Size" }, &ambience::particle_scale, 0.5f, 2.0f, "%.2f")
                    .when([](const ambience& c) { return c.particles != 0; }),
                d::number("particle_opacity", { "Particle Opacity" }, &ambience::particle_opacity, 0.15f, 1.0f, "%.2f")
                    .when([](const ambience& c) { return c.particles != 0; }),
                d::choice("world_time", { "World Time" }, &ambience::world_time, times),
                d::integer("custom_time", { "Custom Time" }, &ambience::custom_time, 0, 24000, "%d")
                    .when([](const ambience& c) { return c.world_time == 5; }),
                d::choice("weather", { "Weather" }, &ambience::weather, weathers),
            };
            return fields;
        }
    };
}
