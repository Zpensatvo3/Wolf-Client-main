#include "anchor_macro.hpp"
#include "../../services/game/world_bridge.hpp"
#include "../../ui/settings_renderer.hpp"

void modules::anchor_macro::render_overlay()
{
    if (lifecycle_reset_.exchange(false,std::memory_order_acq_rel)) cancel_on_client_thread();
    const auto expected_generation = generation_.load(std::memory_order_acquire);
    const auto config = settings_.read();
    services::game::world_bridge::tick_anchor(config,enabled,generation_,expected_generation);
}
void modules::anchor_macro::cancel_on_client_thread()
{
    services::game::world_bridge::cancel_anchor();
}
void modules::anchor_macro::render_options()
{
    const bool changed = gui::settings::edit(settings_, module_settings::anchor_macro::schema(), [](module_settings::anchor_macro& c) {
        const bool is_safe = c.execution_mode == 1 && c.switch_delay == 2 && c.glowstone_delay == 2 && c.explode_delay == 2 && c.click_simulation;
        const bool is_fast = c.execution_mode == 0 && c.switch_delay == 1 && c.glowstone_delay == 1 && c.explode_delay == 1 && !c.click_simulation;
        const bool is_max = c.execution_mode == 0 && c.switch_delay == 0 && c.glowstone_delay == 0 && c.explode_delay == 0 && !c.click_simulation;
        const gui::settings::preset_option presets[]{
            { "Safe", "Legit mode, 2-tick delays, click simulation enabled", is_safe },
            { "Fast", "Normal mode, crisp 1-tick step cadence", is_fast },
            { "Max", "Normal mode, zero-tick instant charge & detonate", is_max }
        };
        const int chosen = gui::settings::render_presets(presets);
        if (chosen == 0) {
            c.execution_mode = 1; c.click_simulation = true;
            c.switch_delay = 2; c.glowstone_delay = 2; c.explode_delay = 2;
            c.place_chance = 95; c.switch_chance = 95; c.glowstone_chance = 95; c.explode_chance = 95;
        } else if (chosen == 1) {
            c.execution_mode = 0; c.click_simulation = false;
            c.switch_delay = 1; c.glowstone_delay = 1; c.explode_delay = 1;
            c.place_chance = 100; c.switch_chance = 100; c.glowstone_chance = 100; c.explode_chance = 100;
        } else if (chosen == 2) {
            c.execution_mode = 0; c.click_simulation = false;
            c.switch_delay = 0; c.glowstone_delay = 0; c.explode_delay = 0;
            c.place_chance = 100; c.switch_chance = 100; c.glowstone_chance = 100; c.explode_chance = 100;
        }
        gui::settings::render(c, module_settings::anchor_macro::schema());
    });
    if (changed)
        generation_.fetch_add(1,std::memory_order_release);
}
