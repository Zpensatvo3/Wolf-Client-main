#pragma once
#include <imgui/imgui.h>
#include <array>

namespace gui::themes_page
{
    enum channel { accent, text, icons, background, surface, count };
    using palette = std::array<ImU32,count>;
    inline constexpr palette defaults{
        IM_COL32(151,70,255,255), IM_COL32_WHITE, IM_COL32_WHITE,
        IM_COL32(10,10,12,194), IM_COL32(24,24,28,220)
    };
    inline palette colors=defaults;
    inline ImColor ui_accent() { return ImColor(colors[accent]); }
    bool color_popup(ImVec2 row_min, ImVec2 row_max, bool open, ImVec4& color, ImVec4 reset_color);
    void render(ImVec2 anchor, bool open);
}
