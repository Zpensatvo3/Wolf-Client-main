#include "auto_pre_hit.hpp"
#include "../core/module_registry.hpp"
#include "../../ui/settings_renderer.hpp"

int modules::auto_pre_hit::preferred_slot()
{
    auto* base = find_module_by_id("auto_pre_hit");
    if (!base || !base->enabled) return 0;
    return static_cast<auto_pre_hit*>(base)->settings_.read().preferred_sword_slot;
}

void modules::auto_pre_hit::render_options()
{
    gui::settings::render(settings_, module_settings::auto_pre_hit::schema());
}
