#include "strafe.hpp"
#include "../../gui/gui.hpp"
#include "../../platform/jni/jni_context.hpp"
#include "../../services/game/world_bridge.hpp"
#include "../../ui/settings_renderer.hpp"

modules::strafe::strafe() : module("strafe", "Movement", "strafe") {}
modules::strafe::~strafe() = default;

void modules::strafe::on_enable(::cache&)
{
    generation_.fetch_add(1, std::memory_order_release);
    reset_requested_.store(true, std::memory_order_release);
}

void modules::strafe::on_disable(::cache&)
{
    generation_.fetch_add(1, std::memory_order_release);
    reset_requested_.store(true, std::memory_order_release);
}

void modules::strafe::on_render_shutdown()
{
    generation_.fetch_add(1, std::memory_order_release);
    services::game::world_bridge::cancel_strafe();
}

void modules::strafe::render_overlay()
{
    if (!platform::jni_context::bind_current_thread())
    {
        reset_requested_.store(true, std::memory_order_release);
        return;
    }
    const HWND window = gui::get_window();
    const bool focused = window && GetForegroundWindow() == window;
    if (!enabled || !focused || gui::draw || gui::loader_visible || gui::should_unload)
    {
        if (reset_requested_.exchange(false, std::memory_order_acq_rel) || !enabled || !focused || gui::draw || gui::should_unload)
            services::game::world_bridge::cancel_strafe();
        return;
    }
    if (reset_requested_.exchange(false, std::memory_order_acq_rel))
        services::game::world_bridge::cancel_strafe();

    const auto config = settings_.read();
    const auto expected = generation_.load(std::memory_order_acquire);
    services::game::world_bridge::tick_strafe(config, enabled, generation_, expected);
}

void modules::strafe::render_options()
{
    gui::settings::edit(settings_, module_settings::strafe::schema(), [](module_settings::strafe& c) {
        const bool is_combat = c.mode == 2 && c.hold_ticks == 6 && c.jitter_ticks == 3 && c.natural_gap && c.sprint_only && c.pause_on_hurt && c.hurt_grace_ticks == 2;
        const bool is_air = c.mode == 1 && c.hold_ticks == 5 && c.jitter_ticks == 3 && c.natural_gap && c.sprint_only && c.pause_on_hurt && c.hurt_grace_ticks == 2;
        const bool is_aggressive = c.mode == 0 && c.hold_ticks == 4 && c.jitter_ticks == 2 && !c.natural_gap && !c.sprint_only && !c.pause_on_hurt;
        const gui::settings::preset_option presets[]{
            { "Legit Combat", "Weaves A/D only while fighting with humanized jitter and gaps", is_combat },
            { "Air Weave", "Only alternates A/D mid-air while sprinting forward", is_air },
            { "Aggressive", "Faster ground and air A/D weaving while moving forward", is_aggressive }
        };
        const int chosen = gui::settings::render_presets(presets);
        if (chosen == 0) {
            c.mode = 2; c.hold_ticks = 6; c.jitter_ticks = 3; c.natural_gap = true;
            c.sprint_only = true; c.pause_on_hurt = true; c.hurt_grace_ticks = 2;
            c.pause_while_sneaking = true; c.pause_while_using_item = true;
        } else if (chosen == 1) {
            c.mode = 1; c.hold_ticks = 5; c.jitter_ticks = 3; c.natural_gap = true;
            c.sprint_only = true; c.pause_on_hurt = true; c.hurt_grace_ticks = 2;
            c.pause_while_sneaking = true; c.pause_while_using_item = true;
        } else if (chosen == 2) {
            c.mode = 0; c.hold_ticks = 4; c.jitter_ticks = 2; c.natural_gap = false;
            c.sprint_only = false; c.pause_on_hurt = false; c.hurt_grace_ticks = 0;
            c.pause_while_sneaking = true; c.pause_while_using_item = true;
        }
    });
    gui::settings::render(settings_, module_settings::strafe::schema());
}
