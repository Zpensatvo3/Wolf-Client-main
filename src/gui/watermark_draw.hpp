#pragma once
#include "gui.hpp"
#include "hud_settings.hpp"
#include "../friends/friends.hpp"
#include <cstdio>
#include <algorithm>
#include <cfloat>
#include <cmath>

namespace gui::watermark_draw
{
    struct layout
    {
        float scale, font_size, number_x, uid_x, player_x;
        ImFont* font;
        ImVec2 size;
        std::string player;
    };

    inline const layout& current_layout()
    {
        static layout item{};
        static int frame = -1;
        const float scale = std::clamp(hud_scale, .5f, 2.f);
        if (frame == ImGui::GetFrameCount() && item.scale == scale) return item;
        frame = ImGui::GetFrameCount();
        item.scale = scale;
        item.font = ui_bold_font ? ui_bold_font : ImGui::GetFont();
        item.font_size = 16.f * scale;
        item.player = friends::local_player_name();
        if (item.player.empty()) item.player = "Player";
        auto width = [](const char* text) {
            return item.font->CalcTextSizeA(item.font_size, FLT_MAX, 0.f, text).x;
        };
        item.number_x = 14 * scale + width("OneStep") + 32 * scale;
        item.uid_x = item.number_x + width("1") + 2 * scale;
        item.player_x = item.uid_x + width("UID") + 32 * scale;
        item.size = {std::ceil(item.player_x + width(item.player.c_str()) + 14 * scale), 36 * scale};
        return item;
    }

    inline ImVec2 size() { return current_layout().size; }

    inline int sampled_fps()
    {
        const double now = ImGui::GetTime();
        const int frame = ImGui::GetFrameCount();
        static double start = now;
        static int first = frame;
        static int value = static_cast<int>(std::round(ImGui::GetIO().Framerate));
        if (now < start || frame < first || now - start >= 1.0)
        {
            if (now > start && frame > first)
                value = static_cast<int>(std::round((frame - first) / (now - start)));
            start = now;
            first = frame;
        }
        return std::clamp(value, 0, 9999);
    }

    inline void draw(ImDrawList* list, float x, float y)
    {
        if (!list) return;
        const auto& item = current_layout();
        const float scale = item.scale;
        x = std::round(x);
        y = std::round(y);
        const float mid = y + item.size.y * .5f;
        constexpr ImU32 muted = IM_COL32(255,255,255,130);
        list->AddRectFilled({x,y}, {x+item.size.x,y+item.size.y}, IM_COL32(10,10,12,202), 15*scale);
        auto text = [&](float offset, const char* value, ImU32 color) {
            list->AddText(item.font, item.font_size, {x+offset,mid-item.font_size*.5f}, color, value);
        };
        text(14*scale, "OneStep", IM_COL32_WHITE);
        list->AddCircleFilled({x+item.number_x-16*scale,mid}, 2*scale, muted);
        text(item.number_x, "1", IM_COL32_WHITE);
        text(item.uid_x, "UID", muted);
        list->AddCircleFilled({x+item.player_x-16*scale,mid}, 2*scale, muted);
        text(item.player_x, item.player.c_str(), IM_COL32_WHITE);
    }
}
