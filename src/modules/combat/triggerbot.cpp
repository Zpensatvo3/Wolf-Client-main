#include "triggerbot.hpp"
#include "../../services/game/attack_coordinator.hpp"
#include "../../services/game/world_bridge.hpp"
#include "../../ui/settings_renderer.hpp"
#include "../ui_redirect.hpp"
#include <imgui/imgui.h>

void modules::triggerbot::request_reset()
{
    std::lock_guard lock(state.submission_mutex);
    state.reset_generation.fetch_add(1, std::memory_order_release);
    services::combat::release_trigger();
}

void modules::triggerbot::run(::cache&)
{
    // Trigger execution stays on Minecraft's render/client thread.
}

void modules::triggerbot::render_overlay()
{
    std::lock_guard lock(state.submission_mutex);
    services::game::world_bridge::tick_trigger(settings, enabled, state.reset_generation);
}

void modules::triggerbot::render_options()
{
    ImGui::PushID("triggerbot_settings");
    trigger_engine::config candidate = settings;
    gui::settings::render(candidate, trigger_engine::schema());
    if (trigger_engine::normalize(candidate) && !trigger_engine::same_config(candidate, settings)) {
        settings = candidate;
        request_reset();
    }
    ImGui::PopID();
}

void modules::triggerbot::on_disable(::cache&)
{
    request_reset();
}

void modules::triggerbot::on_enable(::cache&)
{
    request_reset();
}

void modules::triggerbot::cancel_on_client_thread()
{
    services::game::world_bridge::cancel_trigger();
}
