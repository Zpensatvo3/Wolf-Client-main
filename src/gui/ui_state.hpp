#pragma once

#include <imgui/imgui.h>
#include <array>

namespace gui::ui_state
{
    struct hud_placement
    {
        float x = 10.f, y = 10.f, scale = 1.f;
        bool visible = true;
    };

    enum hud_index { watermark, arraylist, performance, coordinates, overlay_count };

    struct preferences
    {
        bool reduce_motion = false;
        bool backdrop_blur = true;
        bool accent_glow = true;
        float accent_speed = 1.0f;
        float panel_opacity = 0.76f;
        float backdrop_dim = 0.f;
        bool show_profiler = false;
        bool has_hud_layout = false;
        // FPS/BPS and coordinates use a right inset and a fraction of available vertical space.
        std::array<hud_placement, overlay_count> hud_layout{{
            {10, 10, 1}, {10, 10, 1.12f}, {8, .72f, 1}, {8, .51f, 1}
        }};
    };

    preferences& get_preferences();
    void load_preferences();
    void mark_preferences_dirty();
}
