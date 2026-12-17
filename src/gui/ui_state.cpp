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
        if (!std::isfinite(value.window_position.x)) value.window_position.x = 0.0f;
        if (!std::isfinite(value.window_position.y)) value.window_position.y = 0.0f;
        if (!std::isfinite(value.window_size.x)) value.window_size.x = 1280.0f;
        if (!std::isfinite(value.window_size.y)) value.window_size.y = 620.0f;
        value.version = 1;
        value.layout = static_cast<gui::ui_state::layout_mode>(
            std::clamp(static_cast<int>(value.layout), 0, 1));
        value.energy = static_cast<gui::ui_state::energy_quality>(
            std::clamp(static_cast<int>(value.energy), 0, 2));
        value.window_size.x = std::clamp(value.window_size.x, 980.0f, 1800.0f);
        value.window_size.y = std::clamp(value.window_size.y, 520.0f, 1100.0f);
        for (auto& item : value.hud_layout)
        {
            item.x = std::isfinite(item.x) ? std::clamp(item.x, 0.f, 32768.f) : 10.f;
            item.y = std::isfinite(item.y) ? std::clamp(item.y, 0.f, 32768.f) : 10.f;
            item.scale = std::isfinite(item.scale) ? std::clamp(item.scale, .5f, 2.f) : 1.f;
        }
        value.hud_layout[2].scale = 1.2f;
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
void gui::ui_state::flush_preferences(bool, bool) {}

