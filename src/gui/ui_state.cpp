#ifndef NOMINMAX
#define NOMINMAX
#endif

#include "ui_state.hpp"
#include <algorithm>
#include <cmath>

namespace
{
    gui::ui_state::preferences state{};
    bool loaded = false;
    void normalize(gui::ui_state::preferences& value)
    {
        value.accent_speed = std::isfinite(value.accent_speed)
            ? std::clamp(value.accent_speed, 0.25f, 2.5f) : 1.0f;
        value.panel_opacity = std::isfinite(value.panel_opacity)
            ? std::clamp(value.panel_opacity, 0.76f, 1.0f) : 0.99f;
        value.backdrop_dim = std::isfinite(value.backdrop_dim)
            ? std::clamp(value.backdrop_dim, 0.0f, 0.85f) : 0.44f;
        for (std::size_t i = 0; i < value.hud_layout.size(); ++i)
        {
            auto& item = value.hud_layout[i];
            const float min_x = i == gui::ui_state::arraylist ? -32768.f : 0.f;
            item.x = std::isfinite(item.x) ? std::clamp(item.x, min_x, 32768.f) : 10.f;
            item.y = std::isfinite(item.y) ? std::clamp(item.y, 0.f, 32768.f) : 10.f;
            item.scale = std::isfinite(item.scale) ? std::clamp(item.scale, .5f, 2.f) : 1.f;
        }
    }
}

gui::ui_state::preferences& gui::ui_state::get_preferences()
{
    if (!loaded) load_preferences();
    return state;
}

void gui::ui_state::load_preferences()
{
    if (loaded) return;
    loaded = true;
    state = {};

    normalize(state);
}

// Layout and theme are session-only.
void gui::ui_state::mark_preferences_dirty() { normalize(state); }
