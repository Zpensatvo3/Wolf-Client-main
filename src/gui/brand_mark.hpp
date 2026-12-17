#pragma once

#include <imgui/imgui.h>
#include <algorithm>
#include <array>
#include <cmath>

namespace gui::brand_mark
{
    // Open-source menu & loading brand mark:
    //   Icon      : Bootstrap Icons — "lightning-charge-fill"
    //   Source    : https://icons.getbootstrap.com/icons/lightning-charge-fill/
    //   Repository: https://github.com/twbs/icons (icons/lightning-charge-fill.svg)
    //   License   : MIT License (Copyright (c) 2019-2024 The Bootstrap Authors)
    //
    // Clean slanted solid lightning bolt with distinct horizontal stepped cuts,
    // derived directly from the 16x16 SVG path geometry and rendered for the
    // menu console rail, inspector overview, and startup loader (never watermark).
    namespace detail
    {
        inline ImU32 with_alpha(ImU32 color, float multiplier)
        {
            const float clamped = std::clamp(multiplier, 0.0f, 1.0f);
            const ImU32 a = static_cast<ImU32>(((color >> IM_COL32_A_SHIFT) & 0xFFu) * clamped);
            return (color & ~IM_COL32_A_MASK) | (a << IM_COL32_A_SHIFT);
        }

        inline ImU32 lerp_rgb(ImU32 a, ImU32 b, float t)
        {
            t = std::clamp(t, 0.0f, 1.0f);
            auto mix = [t](unsigned c0, unsigned c1) -> ImU32 {
                const float v = static_cast<float>(c0) + static_cast<float>(static_cast<int>(c1) - static_cast<int>(c0)) * t;
                return static_cast<ImU32>(std::clamp(static_cast<int>(std::lround(v)), 0, 255));
            };
            return IM_COL32(
                mix((a >> IM_COL32_R_SHIFT) & 0xFFu, (b >> IM_COL32_R_SHIFT) & 0xFFu),
                mix((a >> IM_COL32_G_SHIFT) & 0xFFu, (b >> IM_COL32_G_SHIFT) & 0xFFu),
                mix((a >> IM_COL32_B_SHIFT) & 0xFFu, (b >> IM_COL32_B_SHIFT) & 0xFFu),
                mix((a >> IM_COL32_A_SHIFT) & 0xFFu, (b >> IM_COL32_A_SHIFT) & 0xFFu));
        }

        // Exact Bootstrap Icons lightning-charge-fill (16x16 viewBox normalized to [-1, 1]):
        // M11.251.068a.5.5 0 0 1 .227.58L9.677 6.5H13a.5.5 0 0 1 .364.843l-8 8.5
        // a.5.5 0 0 1-.842-.49L6.323 9.5H3a.5.5 0 0 1-.364-.843l8-8.5a.5.5 0 0 1 .615-.09z
        inline constexpr std::array<ImVec2, 18> bolt_contour{{
            {  0.3295f, -0.9804f },
            {  0.3788f, -0.9994f },
            {  0.4238f, -0.9700f },
            {  0.4348f, -0.9190f },
            {  0.2096f, -0.1875f },
            {  0.6250f, -0.1875f },
            {  0.6725f, -0.1675f },
            {  0.6869f, -0.1231f },
            {  0.6705f, -0.0821f },
            { -0.3295f,  0.9804f },
            { -0.3788f,  0.9994f },
            { -0.4238f,  0.9700f },
            { -0.4348f,  0.9190f },
            { -0.2096f,  0.1875f },
            { -0.6250f,  0.1875f },
            { -0.6725f,  0.1675f },
            { -0.6869f,  0.1231f },
            { -0.6705f,  0.0821f }
        }};

        template <std::size_t N>
        inline void fill_scaled_poly(ImDrawList* draw, const ImVec2& center, float half,
            const std::array<ImVec2, N>& normalized, ImU32 color)
        {
            std::array<ImVec2, N> pts{};
            for (std::size_t i = 0; i < N; ++i)
                pts[i] = ImVec2(center.x + normalized[i].x * half, center.y + normalized[i].y * half);
            draw->AddConcavePolyFilled(pts.data(), static_cast<int>(N), color);
        }

        template <std::size_t N>
        inline void fill_scaled_gradient_poly(ImDrawList* draw, const ImVec2& center, float half,
            const std::array<ImVec2, N>& normalized, ImU32 top_color, ImU32 bottom_color)
        {
            const int first_vtx = draw->VtxBuffer.Size;
            fill_scaled_poly(draw, center, half, normalized, bottom_color);
            const float min_y = center.y - half;
            const float span = (std::max)(1.0f, half * 2.0f);
            for (int i = first_vtx; i < draw->VtxBuffer.Size; ++i)
            {
                auto& v = draw->VtxBuffer[i];
                const float t = std::clamp((v.pos.y - min_y) / span, 0.0f, 1.0f);
                const ImU32 grad = lerp_rgb(top_color, bottom_color, t);
                v.col = (v.col & IM_COL32_A_MASK) | (grad & ~IM_COL32_A_MASK);
            }
        }
    }

    // Draws the solid slanted lightning bolt mark with crisp vertical gradient.
    inline void draw_monogram(ImDrawList* draw, ImVec2 center, float diameter,
        ImU32 accent, ImU32 accent_hi, ImU32 neutral = IM_COL32(248, 250, 255, 255))
    {
        if (!draw || diameter < 4.0f) return;
        const ImVec2 c(std::floor(center.x) + 0.5f, std::floor(center.y) + 0.5f);
        const float half = diameter * 0.5f;

        const ImU32 top_col = detail::lerp_rgb(accent_hi, neutral, 0.28f);
        const ImU32 bottom_col = accent;
        detail::fill_scaled_gradient_poly(draw, c, half, detail::bolt_contour, top_col, bottom_col);
    }

    // Framed Obsidian brand badge used on the console rail, overview card, and loader.
    inline void draw_badge(ImDrawList* draw, ImVec2 center, float radius, ImU32 accent, ImU32 accent_hi)
    {
        if (!draw || radius < 4.0f) return;
        const float r = std::floor(radius);
        const ImVec2 c(std::floor(center.x), std::floor(center.y));
        const ImVec2 bmin(c.x - r, c.y - r);
        const ImVec2 bmax(c.x + r, c.y + r);
        const float rounding = std::clamp(r * 0.44f, 4.0f, 10.0f);

        // Layered obsidian housing with hairline border and soft inner accent aura.
        draw->AddRectFilled(bmin, bmax, IM_COL32(14, 14, 19, 255), rounding);
        draw->AddCircleFilled(c, r * 0.72f, detail::with_alpha(accent, 0.14f), 20);
        draw->AddRect(bmin, bmax, IM_COL32(255, 255, 255, 20), rounding, 0, 1.0f);
        draw->AddRect(bmin, bmax, detail::with_alpha(accent, 0.38f), rounding, 0, 1.0f);
        if (r >= 10.0f)
        {
            const float glint_inset = (std::min)(rounding, r * 0.45f);
            draw->AddLine(
                ImVec2(bmin.x + glint_inset, bmin.y + 1.0f),
                ImVec2(bmax.x - glint_inset, bmin.y + 1.0f),
                detail::with_alpha(accent_hi, 0.54f), 1.0f);
        }

        draw_monogram(draw, c, r * 1.28f, accent, accent_hi);
    }
}
