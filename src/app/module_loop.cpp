#include "module_loop.hpp"
#include "../cache/cache.hpp"
#include "../gui/gui.hpp"
#include "../modules/core/module_registry.hpp"
#include "../platform/jni/jni_context.hpp"
#include "../services/input/input_service.hpp"
#include "../services/notifications/notification_service.hpp"
#include "../platform/input/key_codes.hpp"
#include <Windows.h>

namespace
{
    bool gameplay_input_allowed(const cache& game)
    {
        const HWND window = gui::get_window();
        if (gui::draw || gui::loader_visible || !game.is_valid() || !window ||
            GetForegroundWindow() != window) return false;
        try
        {
            auto screen = game.instance.currentScreen.get();
            return !platform::jni_context::clear_exception() && !screen;
        }
        catch (...)
        {
            platform::jni_context::clear_exception();
            return false;
        }
    }
}

void app::module_loop::tick(::cache& game)
{

    game.update();
    const bool allow_input = gameplay_input_allowed(game);
    for (modules::module* entry : modules::get_modules())
    {
        if (gui::should_unload) break;
        if (entry->supports_keybind())
            keys_[entry].update(entry->bindings(), allow_input, [](int binding) {
                if (binding == gui::menu_key || !platform::keys::binding_allowed(binding)) return false;
                if (binding == VK_SPACE) return services::input::physical_key_down(VK_SPACE);
                if (const auto scan = platform::keys::scan_for(binding)) return services::input::physical_scan_down(scan);
                return binding <= 255 && (GetAsyncKeyState(binding) & 0x8000) != 0;
            }, entry->enabled);
        const bool before = entry->prev_enabled;
        entry->maintenance(game);
        modules::tick_module(*entry, game);
        if (notifications_initialized_ && before != entry->prev_enabled && !gui::should_unload)
            services::notifications::module_changed(entry->get_id(), entry->get_name(), entry->prev_enabled);
    }
    notifications_initialized_ = true; // Startup/defaults are a baseline, not a popup burst.
}
