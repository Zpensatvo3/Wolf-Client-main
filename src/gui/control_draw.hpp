#pragma once
#include <imgui/imgui.h>
#include <imgui/imgui_internal.h>
#include <algorithm>
#include <cfloat>
#include <cmath>

namespace gui::control_draw
{
    // Line height includes ascent/descent padding. Small badges need the visible
    // glyph bounds instead, especially lowercase labels such as "none".
    inline ImVec4 text_ink_bounds(ImFont* font, float size, const char* text)
    {
        const float scale = size / font->FontSize;
        float cursor = 0;
        ImVec4 bounds(FLT_MAX, FLT_MAX, -FLT_MAX, -FLT_MAX);
        while (text && *text && *text != '\n') {
            unsigned int codepoint = 0;
            const int consumed = ImTextCharFromUtf8(&codepoint, text, nullptr);
            if (consumed <= 0) break;
            text += consumed;
            const auto* glyph = font->FindGlyph(static_cast<ImWchar>(codepoint));
            if (!glyph) continue;
            if (glyph->Visible) {
                bounds.x = std::min(bounds.x, cursor + glyph->X0 * scale);
                bounds.y = std::min(bounds.y, glyph->Y0 * scale);
                bounds.z = std::max(bounds.z, cursor + glyph->X1 * scale);
                bounds.w = std::max(bounds.w, glyph->Y1 * scale);
            }
            cursor += glyph->AdvanceX * scale;
        }
        return bounds.x == FLT_MAX ? ImVec4(0, 0, cursor, size) : bounds;
    }

    inline void centered_label(ImDrawList* draw, ImFont* font, float size, ImVec2 minimum,
        ImVec2 maximum, ImU32 color, const char* text, ImVec2 padding = ImVec2(8, 3))
    {
        ImVec4 bounds = text_ink_bounds(font, size, text);
        const float width = std::max(1.f, maximum.x - minimum.x - 2 * padding.x);
        const float height = std::max(1.f, maximum.y - minimum.y - 2 * padding.y);
        const float fit = std::min({1.f, width / std::max(1.f, bounds.z - bounds.x), height / std::max(1.f, bounds.w - bounds.y)});
        size *= fit;
        bounds = text_ink_bounds(font, size, text);
        const ImVec2 position(std::round((minimum.x + maximum.x - bounds.x - bounds.z) * .5f),
            std::round((minimum.y + maximum.y - bounds.y - bounds.w) * .5f));
        const ImVec4 clip(minimum.x + padding.x, minimum.y + padding.y,
            maximum.x - padding.x, maximum.y - padding.y);
        draw->AddText(font, size, position, color, text, nullptr, 0, &clip);
    }

    inline void close_icon(ImDrawList* draw, ImVec2 center, ImU32 color)
    {
        center.x = std::floor(center.x) + .5f;
        center.y = std::floor(center.y) + .5f;
        constexpr float arm = 7.4f, half_stroke = .95f, rotation = .70710678f;
        const ImVec2 outline[] = {
            {-half_stroke, -arm}, {half_stroke, -arm}, {half_stroke, -half_stroke},
            {arm, -half_stroke}, {arm, half_stroke}, {half_stroke, half_stroke},
            {half_stroke, arm}, {-half_stroke, arm}, {-half_stroke, half_stroke},
            {-arm, half_stroke}, {-arm, -half_stroke}, {-half_stroke, -half_stroke}
        };
        ImVec2 points[12];
        for (int i = 0; i < 12; ++i)
            points[i] = ImVec2(center.x + (outline[i].x - outline[i].y) * rotation,
                center.y + (outline[i].x + outline[i].y) * rotation);
        // One AA silhouette avoids double blending where two diagonal lines meet.
        draw->AddConcavePolyFilled(points, 12, color);
    }

    inline void close_button_icon(ImVec2 center)
    {
        auto* draw = ImGui::GetWindowDrawList();
        const bool hover = ImGui::IsItemHovered();
        if (hover) draw->AddCircleFilled(center, 12.f, IM_COL32(255,255,255,22), 24);
        close_icon(draw, center, hover ? IM_COL32_WHITE : IM_COL32(197,197,207,255));
    }

    inline void trash_icon(ImDrawList* draw, ImVec2 center, ImU32 color)
    {
        const float x = std::round(center.x), y = std::round(center.y);
        constexpr float stroke = 1.55f;
        draw->AddLine({x-7,y-5}, {x+7,y-5}, color, stroke);
        draw->AddLine({x-2,y-7.5f}, {x+2,y-7.5f}, color, stroke);
        draw->PathLineTo({x-5.5f,y-3.5f});
        draw->PathLineTo({x-5,y+5});
        draw->PathBezierCubicCurveTo({x-5,y+7},{x-4,y+7},{x-3,y+7});
        draw->PathLineTo({x+3,y+7});
        draw->PathBezierCubicCurveTo({x+4,y+7},{x+5,y+7},{x+5,y+5});
        draw->PathLineTo({x+5.5f,y-3.5f});
        draw->PathStroke(color, 0, stroke);
        for (float dx : {-1.7f, 1.7f})
            draw->AddLine({x+dx,y-2}, {x+dx,y+4}, color, 1.3f);
    }
}
