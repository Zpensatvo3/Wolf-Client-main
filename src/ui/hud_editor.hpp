#pragma once
#include <imgui/imgui.h>

namespace gui::hud_editor
{
    void draw_stat(int index, ImDrawList* draw, ImVec2 canvas, ImVec2 origin, ImVec2& position, ImVec2& size);
    void render(const ImGuiViewport* viewport);
    void restore_saved_layout();
    void close();
}
