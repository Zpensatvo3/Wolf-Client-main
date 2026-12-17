#pragma once
#include <imgui/imgui.h>
#include <algorithm>
#include <cmath>

namespace gui::surface_style
{
    inline void configure(ImGuiStyle& style)
    {
        style.AntiAliasedLines = true;
        style.AntiAliasedLinesUseTex = true;
        style.AntiAliasedFill = true;
        style.ScrollbarSize = 0.f;
        style.CurveTessellationTol = .15f;
        style.CircleTessellationMaxError = .08f;
        style.PopupRounding = 12.f;
        style.PopupBorderSize = 1.f;
    }

    namespace hud
    {
        inline constexpr ImU32 text_primary = IM_COL32(244, 245, 251, 255);
        inline constexpr ImU32 text_secondary = IM_COL32(182, 187, 204, 255);
        inline constexpr ImU32 text_muted = IM_COL32(138, 143, 162, 230);

        inline void draw_glass_panel(ImDrawList* draw, const ImVec2& min_p, const ImVec2& max_p,
            float rounding, float opacity, const ImVec4& accent, float scale = 1.0f,
            bool top_accent_bar = true, bool soft_glow = false)
        {
            if (!draw) return;
            const float alpha = std::clamp(opacity, 0.20f, 1.0f);
            if (soft_glow)
            {
                for (int layer = 6; layer >= 1; --layer)
                {
                    const float spread = static_cast<float>(layer) * scale;
                    draw->AddRectFilled(
                        ImVec2(min_p.x - spread, min_p.y - spread),
                        ImVec2(max_p.x + spread, max_p.y + spread),
                        ImGui::ColorConvertFloat4ToU32(ImVec4(accent.x, accent.y, accent.z, 0.018f * alpha)),
                        rounding + spread);
                }
            }
            // Subtle ambient drop shadow
            draw->AddRectFilled(
                ImVec2(min_p.x + 1.5f * scale, min_p.y + 2.5f * scale),
                ImVec2(max_p.x + 1.5f * scale, max_p.y + 3.0f * scale),
                IM_COL32(0, 0, 0, static_cast<int>(82.0f * alpha)), rounding);

            // Unified dark obsidian-indigo vertical glass fill
            const int fill_a = static_cast<int>(224.0f * alpha);
            const int first_vtx = draw->VtxBuffer.Size;
            draw->AddRectFilled(min_p, max_p, IM_COL32(13, 14, 21, fill_a), rounding);
            const float h = (std::max)(1.0f, max_p.y - min_p.y);
            for (int i = first_vtx; i < draw->VtxBuffer.Size; ++i)
            {
                auto& v = draw->VtxBuffer[i];
                const float t = std::clamp((v.pos.y - min_p.y) / h, 0.0f, 1.0f);
                const ImU32 rgb = IM_COL32(
                    static_cast<int>(17.0f - 7.0f * t),
                    static_cast<int>(18.0f - 7.0f * t),
                    static_cast<int>(26.0f - 9.0f * t), 255);
                v.col = (v.col & IM_COL32_A_MASK) | (rgb & ~IM_COL32_A_MASK);
            }

            // Crisp 1px outer glass border + subtle theme rim blend
            draw->AddRect(min_p, max_p, IM_COL32(255, 255, 255, static_cast<int>(22.0f * alpha)), rounding, 0, 1.0f);
            draw->AddRect(min_p, max_p,
                ImGui::ColorConvertFloat4ToU32(ImVec4(accent.x, accent.y, accent.z, 0.24f * alpha)), rounding, 0, 1.0f);

            // Top specular hairline or subtle theme accent strip
            const float inset = (std::min)(rounding, (max_p.x - min_p.x) * 0.25f);
            if (top_accent_bar && max_p.x - min_p.x > inset * 2.0f + 4.0f)
            {
                const ImU32 left_col = ImGui::ColorConvertFloat4ToU32(ImVec4(accent.x, accent.y, accent.z, 0.85f * alpha));
                const ImU32 right_col = ImGui::ColorConvertFloat4ToU32(ImVec4(
                    std::min(1.0f, accent.x + 0.16f),
                    std::min(1.0f, accent.y + 0.16f),
                    std::min(1.0f, accent.z + 0.16f), 0.70f * alpha));
                draw->AddRectFilledMultiColor(
                    ImVec2(min_p.x + inset, min_p.y),
                    ImVec2(max_p.x - inset, min_p.y + (std::max)(1.5f, 2.0f * scale)),
                    left_col, right_col, right_col, left_col);
            }
            else if (max_p.x - min_p.x > inset * 2.0f + 4.0f)
            {
                draw->AddLine(
                    ImVec2(min_p.x + inset, min_p.y + 1.0f),
                    ImVec2(max_p.x - inset, min_p.y + 1.0f),
                    IM_COL32(255, 255, 255, static_cast<int>(26.0f * alpha)), 1.0f);
            }
        }
    }
}
