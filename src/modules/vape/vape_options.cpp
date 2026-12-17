#include "vape_module.hpp"
#include "../../ui/settings_renderer.hpp"

#include <imgui/imgui.h>

float modules::vape_module::get_options_height()
{
    std::lock_guard lock(settings_mutex);
    return advanced_open ? (settings.aim_vertical ? 620.f : 580.f) : 310.f;
}

void modules::vape_module::render_options()
{
    std::lock_guard lock(settings_mutex);
    auto candidate = settings;

    gui::settings::render(candidate, vape_settings::basic_schema());
    advanced_open = ImGui::CollapsingHeader("Advanced##aim_assist");
    if (advanced_open)
        gui::settings::render(candidate, vape_settings::advanced_schema());


    if (!(candidate == settings) && vape_settings::normalize(candidate)) {
        settings = candidate;
        reset_requested.store(true);
    }
    if (enabled) if (const auto* reason = conflict()) gui::conflict_banner("Aim Conflict", reason);
    if (enabled && !runtime_issue.empty()) gui::conflict_banner("Runtime Notice", runtime_issue.c_str());
}

void modules::vape_module::visit_config(config_visitor& visitor)
{
    std::lock_guard lock(settings_mutex);
    if (vape_settings::visit(visitor, settings)) reset_requested.store(true);
}
