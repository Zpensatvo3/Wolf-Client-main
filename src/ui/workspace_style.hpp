#pragma once

#include "../gui/control_draw.hpp"
#include "../gui/ui_typography.hpp"
#include <imgui/imgui.h>
#include <algorithm>
#include <cmath>

namespace gui::workspace_style
{
    // Cohesive Obsidian Desktop Console palette tokens.
    inline constexpr ImU32 shell_bg        = IM_COL32(8, 8, 10, 252);
    inline constexpr ImU32 rail_bg         = IM_COL32(11, 11, 14, 255);
    inline constexpr ImU32 surface_bg      = IM_COL32(14, 14, 18, 255);
    inline constexpr ImU32 card_bg         = IM_COL32(18, 18, 23, 255);
    inline constexpr ImU32 card_hover_bg   = IM_COL32(25, 25, 32, 255);
    inline constexpr ImU32 field_bg        = IM_COL32(13, 13, 17, 255);
    inline constexpr ImU32 field_hover_bg  = IM_COL32(20, 20, 26, 255);

    inline constexpr ImU32 hairline        = IM_COL32(255, 255, 255, 16);
    inline constexpr ImU32 hairline_strong = IM_COL32(255, 255, 255, 28);
    inline constexpr ImU32 hairline_soft   = IM_COL32(255, 255, 255, 10);

    inline constexpr ImU32 text_primary    = IM_COL32(244, 244, 248, 255);
    inline constexpr ImU32 text_secondary  = IM_COL32(188, 190, 204, 255);
    inline constexpr ImU32 text_muted      = IM_COL32(153, 156, 174, 255);
    inline constexpr ImU32 danger_col      = IM_COL32(238, 96, 114, 255);

    inline ImU32 with_alpha(ImU32 color, float multiplier)
    {
        const float clamped = std::clamp(multiplier, 0.0f, 1.0f);
        const ImU32 a = static_cast<ImU32>(((color >> IM_COL32_A_SHIFT) & 0xFFu) * clamped);
        return (color & ~IM_COL32_A_MASK) | (a << IM_COL32_A_SHIFT);
    }

    inline ImU32 blend_u32(ImU32 a, ImU32 b, float t)
    {
        t = std::clamp(t, 0.0f, 1.0f);
        auto mix = [t](unsigned c0, unsigned c1) -> ImU32 {
            return static_cast<ImU32>(c0 + (static_cast<int>(c1) - static_cast<int>(c0)) * t);
        };
        return IM_COL32(
            mix((a >> IM_COL32_R_SHIFT) & 0xFFu, (b >> IM_COL32_R_SHIFT) & 0xFFu),
            mix((a >> IM_COL32_G_SHIFT) & 0xFFu, (b >> IM_COL32_G_SHIFT) & 0xFFu),
            mix((a >> IM_COL32_B_SHIFT) & 0xFFu, (b >> IM_COL32_B_SHIFT) & 0xFFu),
            mix((a >> IM_COL32_A_SHIFT) & 0xFFu, (b >> IM_COL32_A_SHIFT) & 0xFFu));
    }

    // Keep both edges relative to the tab strip so page motion never drags the
    // highlight behind its labels. A new selection starts at the current edges.
    struct tab_highlight
    {
        ImVec2 edges{}, from{}, target{};
        float elapsed = 0.f;
        int frame = -2;

        void draw(ImVec2 origin, float left, float right, bool instant)
        {
            const int now = ImGui::GetFrameCount();
            constexpr float duration = .20f;
            if (instant || frame != now - 1) {
                edges = from = target = {left, right};
                elapsed = duration;
            } else if (target.x != left || target.y != right) {
                from = edges;
                target = {left, right};
                elapsed = 0.f;
            }
            frame = now;
            elapsed = std::min(duration, elapsed + ImGui::GetIO().DeltaTime);
            const float t = elapsed / duration;
            const float ease = 1.f - (1.f-t)*(1.f-t)*(1.f-t)*(1.f+3.f*t);
            edges.x = std::lerp(from.x, target.x, ease);
            edges.y = std::lerp(from.y, target.y, ease);
            ImGui::GetWindowDrawList()->AddRectFilled({origin.x+edges.x,origin.y},
                {origin.x+edges.y,origin.y+28},IM_COL32(255,255,255,22),7);
        }
    };

    inline bool tab(const char* name, ImFont* font, float width, bool active, ImU32 accent)
    {
        const auto p = ImGui::GetCursorScreenPos();
        constexpr float height = 32.f;
        const ImVec2 end{p.x + width, p.y + height};
        const bool pressed = ImGui::InvisibleButton(name, {width, height});
        const bool hover = ImGui::IsItemHovered();
        if (hover) ImGui::SetMouseCursor(ImGuiMouseCursor_Hand);

        auto* draw = ImGui::GetWindowDrawList();
        const ImVec2 pill_min{p.x + 2.f, p.y + 2.f};
        const ImVec2 pill_max{end.x - 2.f, end.y - 2.f};
        if (active)
        {
            draw->AddRectFilled(pill_min, pill_max, with_alpha(accent, 0.14f), 6.f);
            draw->AddRect(pill_min, pill_max, with_alpha(accent, 0.36f), 6.f);
        }
        else if (hover)
        {
            draw->AddRectFilled(pill_min, pill_max, IM_COL32(255, 255, 255, 11), 6.f);
        }
        control_draw::centered_label(draw, font ? font : ImGui::GetFont(), 14.f, pill_min, pill_max,
            active ? text_primary : (hover ? text_primary : text_secondary), name, {6.f, 3.f});
        return pressed;
    }

    inline void row(ImVec2 p, float width, bool selected = false, float height = 44.f, ImU32 accent = 0)
    {
        auto* draw = ImGui::GetWindowDrawList();
        const ImVec2 end{p.x + width, p.y + height};
        const bool hover = ImGui::IsWindowHovered(ImGuiHoveredFlags_ChildWindows) && ImGui::IsMouseHoveringRect(p, end);
        const ImU32 bg = selected
            ? (accent ? blend_u32(card_hover_bg, accent, 0.10f) : card_hover_bg)
            : (hover ? card_hover_bg : card_bg);
        draw->AddRectFilled(p, end, bg, 7.f);
        draw->AddRect(p, end,
            selected && accent ? with_alpha(accent, 0.42f) : (hover ? hairline_strong : hairline), 7.f);
        if (selected && accent)
        {
            draw->AddRectFilled({p.x + 1.f, p.y + 8.f}, {p.x + 3.5f, end.y - 8.f}, accent, 1.5f);
        }
    }

    inline void surface_card(ImDrawList* draw, ImVec2 minimum, ImVec2 maximum, float rounding = 8.f, bool recessed = false)
    {
        draw->AddRectFilled(minimum, maximum, recessed ? rail_bg : surface_bg, rounding);
        draw->AddRect(minimum, maximum, hairline, rounding);
    }

    inline void badge(ImDrawList* draw, ImFont* font, float size, ImVec2 center_left,
        const char* text, ImU32 fg, ImU32 bg, ImU32 border = 0)
    {
        if (!text || !*text) return;
        ImFont* resolved = font ? font : ImGui::GetFont();
        const ImVec2 extent = resolved->CalcTextSizeA(size, FLT_MAX, 0.f, text);
        const float h = extent.y + 6.f;
        const float w = extent.x + 12.f;
        const ImVec2 bmin(std::floor(center_left.x), std::floor(center_left.y - h * 0.5f));
        const ImVec2 bmax(bmin.x + w, bmin.y + h);
        draw->AddRectFilled(bmin, bmax, bg, 4.f);
        if (border) draw->AddRect(bmin, bmax, border, 4.f);
        control_draw::centered_label(draw, resolved, size, bmin, bmax, fg, text, {4.f, 1.f});
    }

    // Responsive, frame-rate independent smooth scroll for child containers using
    // ImGuiWindowFlags_NoScrollWithMouse (preventing double native scrolling).
    // Preserves fractional scroll precision, uses a short settle tail, cancels stale
    // opposing momentum on direction reversals, supports explicit resets, and honors
    // the Reduce Motion preference.
    inline void smooth_scroll(bool reduce_motion, bool horizontal = false, bool reset = false)
    {
        const auto& io = ImGui::GetIO();
        const float limit = (std::max)(0.f, horizontal ? ImGui::GetScrollMaxX() : ImGui::GetScrollMaxY());
        const float current = std::clamp(horizontal ? ImGui::GetScrollX() : ImGui::GetScrollY(), 0.f, limit);
        auto* storage = ImGui::GetStateStorage();
        const ImGuiID init_id = ImGui::GetID(horizontal ? "##scroll_init_x" : "##scroll_init_y");
        const ImGuiID goal_id = ImGui::GetID(horizontal ? "##scroll_goal_x" : "##scroll_goal_y");
        const ImGuiID pos_id  = ImGui::GetID(horizontal ? "##scroll_pos_x"  : "##scroll_pos_y");

        const bool initialized = storage->GetBool(init_id, false);
        float goal = initialized ? storage->GetFloat(goal_id, current) : current;
        float position = initialized ? storage->GetFloat(pos_id, current) : current;

        if (reset)
        {
            storage->SetBool(init_id, true);
            storage->SetFloat(goal_id, 0.f);
            storage->SetFloat(pos_id, 0.f);
            if (current != 0.f)
            {
                if (horizontal) ImGui::SetScrollX(0.f);
                else ImGui::SetScrollY(0.f);
            }
            return;
        }

        // Adopt external scroll changes (e.g. SetScrollHereY during keyboard navigation)
        // without fighting or jumping back to a stale target.
        const float expected = std::clamp(position, 0.f, limit);
        if (!initialized || std::fabs(current - expected) > 0.75f)
        {
            position = current;
            goal = current;
        }

        if (ImGui::IsWindowHovered(ImGuiHoveredFlags_ChildWindows) && !io.KeyCtrl)
        {
            const float wheel = horizontal
                ? (io.KeyShift ? io.MouseWheel : -io.MouseWheelH)
                : (io.KeyShift ? 0.f : io.MouseWheel);
            if (wheel != 0.f)
            {
                const float delta = -wheel * (horizontal ? 115.f : 84.f);
                if ((delta > 0.f && goal < position) || (delta < 0.f && goal > position))
                    goal = position;
                goal += delta;
            }
        }

        goal = std::clamp(goal, 0.f, limit);
        position = std::clamp(position, 0.f, limit);

        if (reduce_motion)
        {
            position = goal;
        }
        else
        {
            const float diff = goal - position;
            if (std::fabs(diff) <= 0.35f)
            {
                position = goal;
            }
            else
            {
                const float dt = std::isfinite(io.DeltaTime)
                    ? std::clamp(io.DeltaTime, 1.0f / 500.0f, 0.05f)
                    : (1.0f / 60.0f);
                const float factor = 1.0f - std::exp(-30.0f * dt);
                position += diff * factor;
                if (std::fabs(goal - position) <= 0.35f)
                    position = goal;
            }
        }

        position = std::clamp(position, 0.f, limit);
        storage->SetBool(init_id, true);
        storage->SetFloat(goal_id, goal);
        storage->SetFloat(pos_id, position);

        if (position != current)
        {
            if (horizontal) ImGui::SetScrollX(position);
            else ImGui::SetScrollY(position);
        }
    }
}
