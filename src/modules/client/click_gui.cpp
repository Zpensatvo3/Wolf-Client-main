#include "click_gui.hpp"
#include "../../cache/cache.hpp"

#include "../../gui/gui.hpp"

void modules::click_gui::render_options()
{
    gui::render_click_gui_options();
}

void modules::click_gui::key_bind_selector(float width)
{
    gui::render_menu_key_selector(width);
}

bool modules::click_gui::is_keybind_capture_active() const
{
    return gui::menu_key_scanning;
}
