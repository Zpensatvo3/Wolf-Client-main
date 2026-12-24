#pragma once
#include <imgui/imgui.h>
namespace modules { class module; }
namespace gui::keybinds_page
{
    void render();
    void reset();
    void menu(modules::module* module, ImVec2 anchor, bool open, ImU32 accent);
    void finish_frame();
}
