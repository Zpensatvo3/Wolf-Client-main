#include "../../ui/settings_renderer.hpp"
#include "jump_reset.hpp"
#include "../../services/game/world_bridge.hpp"
#include "../../gui/gui.hpp"
#include "../../gui/widgets.hpp"
#include <imgui/imgui.h>


void modules::jump_reset::request_reset()
{
    std::lock_guard lock(settings_mutex);
    reset_generation.fetch_add(1, std::memory_order_release);
}
void modules::jump_reset::on_enable(::cache&) { request_reset(); }
void modules::jump_reset::on_disable(::cache&) { request_reset(); }
void modules::jump_reset::cancel_on_client_thread()
{
    services::game::world_bridge::cancel_jump();
}
void modules::jump_reset::render_overlay()
{
    // Java owns game reads, damage decisions, timing and binding cleanup.
    // Serialize settings publication with dispatch. Java checks the cancellation
    // generation again immediately before writing the game binding.
    std::lock_guard lock(settings_mutex);
    services::game::world_bridge::tick_jump(settings, enabled, reset_generation);
}
jump_reset_config::config modules::jump_reset::settings_snapshot()
{
    std::lock_guard lock(settings_mutex); return settings;
}
void modules::jump_reset::apply_settings(jump_reset_config::config candidate, bool force_reset)
{
    if (!jump_reset_config::normalize(candidate)) return;
    std::lock_guard lock(settings_mutex);
    if (force_reset || !jump_reset_config::same_config(candidate, settings)) {
        settings = candidate;
        reset_generation.fetch_add(1, std::memory_order_release);
    }
}

void modules::jump_reset::render_options()
{
    ImGui::PushID("jump_reset_settings");
    auto candidate = settings_snapshot();
    gui::settings::render(candidate, jump_reset_config::schema());
    apply_settings(candidate);
    ImGui::PopID();
}
