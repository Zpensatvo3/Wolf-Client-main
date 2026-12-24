#include "crystal_aura.hpp"
#include "../../services/game/world_bridge.hpp"
#include "../../services/game/attack_coordinator.hpp"
#include "../../ui/settings_renderer.hpp"
#include "../ui_redirect.hpp"

modules::crystal_aura::crystal_aura() : module("crystal aura","Combat","crystal_aura") {}
modules::crystal_aura::~crystal_aura() { services::combat::release_crystal_aura(); }
void modules::crystal_aura::render_overlay()
{
    if (reset_requested_.exchange(false,std::memory_order_acq_rel)) cancel_on_client_thread();
    const auto expected = generation_.load(std::memory_order_acquire);
    const auto config = settings_.read();
    status_ = services::game::world_bridge::tick_aura(config,enabled,generation_,expected);
}
void modules::crystal_aura::cancel_on_client_thread()
{
    services::game::world_bridge::cancel_aura();
    status_ = {-1,0,0};
}
void modules::crystal_aura::on_render_shutdown() { cancel_on_client_thread(); }

void modules::crystal_aura::render_options()
{
    const bool changed = gui::settings::edit(settings_, module_settings::crystal_aura::schema(), [](module_settings::crystal_aura& c) {
        const bool is_safe = c.place_delay_ms == 120 && c.break_delay_ms == 110 && c.damage_check && c.max_self_damage <= 8.1f;
        const bool is_fast = c.place_delay_ms == 25 && c.break_delay_ms == 25 && c.damage_check && c.max_self_damage >= 11.9f && c.max_self_damage <= 12.1f;
        const bool is_max = c.place_delay_ms == 0 && c.break_delay_ms == 0 && c.switch_delay_ms == 0 && c.place_range >= 4.45f;
        const gui::settings::preset_option presets[]{
            { "Safe", "120/110 ms delays, strict 8.0 max self damage", is_safe },
            { "Fast", "25/25 ms delays, 3.0 survival break reach", is_fast },
            { "Max", "0/0 ms tick-synced delays, 4.5 place / 3.0 break reach", is_max }
        };
        const int chosen = gui::settings::render_presets(presets);
        if (chosen == 0) {
            c.place_enabled = true; c.break_enabled = true; c.auto_switch = true; c.restore_slot = true;
            c.place_range = 4.2f; c.break_range = 3.0f; c.place_delay_ms = 120; c.break_delay_ms = 110;
            c.damage_check = true; c.min_damage = 4.0f; c.max_self_damage = 8.0f; c.switch_delay_ms = 50;
        } else if (chosen == 1) {
            c.place_enabled = true; c.break_enabled = true; c.auto_switch = true; c.restore_slot = true;
            c.place_range = 4.5f; c.break_range = 3.0f; c.place_delay_ms = 25; c.break_delay_ms = 25;
            c.damage_check = true; c.min_damage = 2.5f; c.max_self_damage = 12.0f; c.switch_delay_ms = 0;
        } else if (chosen == 2) {
            c.place_enabled = true; c.break_enabled = true; c.auto_switch = true; c.restore_slot = true;
            c.place_range = 4.5f; c.break_range = 3.0f; c.place_delay_ms = 0; c.break_delay_ms = 0;
            c.damage_check = true; c.min_damage = 1.5f; c.max_self_damage = 16.0f; c.switch_delay_ms = 0;
        }
        gui::settings::render(c, module_settings::crystal_aura::schema());
    });
    if (changed)
        generation_.fetch_add(1,std::memory_order_release);
    const auto state = status_;
    gui::option_section("Live Status");
    const char* messages[]{
        "Waiting for a target or action delay", "No crystals in hotbar or offhand", "No valid base / placement in range",
        "Paused: using item or Triggerbot owns attack", "Java controller unavailable; see game log",
        "Aiming / waiting for slot sync", "Waiting for server confirmation", "Self / friend damage limit blocks action",
        "Select the required item or enable Auto Switch", "Paused after manual slot change",
        "Action not accepted or confirmation timed out", "Crystal retry limit reached", "Weakness: select a sword or axe",
        "Estimated target damage is below the minimum"};
    const int code=state[2];
    ImGui::SetCursorPosX(ImGui::GetCursorPosX() + 10.0f);
    ImGui::TextColored(ImVec4(0.72f, 0.70f, 0.78f, 1.0f), "%s", code>=0 && code<int(std::size(messages))?messages[code]:"Waiting");
    if (state[0]>=0) {
        const char* phases[]{"Planning","Aiming at support","Waiting for obsidian","Aiming at crystal base",
            "Waiting for crystal spawn","Aiming at crystal","Waiting for crystal removal"};
        const int phase=state[1];
        ImGui::SetCursorPosX(ImGui::GetCursorPosX() + 10.0f);
        ImGui::TextColored(ImVec4(0.62f, 0.84f, 1.0f, 1.0f), "Target #%d  |  %s", state[0], phase>=0 && phase<int(std::size(phases))?phases[phase]:"Planning");
    }
}
