#pragma once
#include "../gui/ui_state.hpp"
#include <algorithm>
#include <imgui/imgui_internal.h>

namespace gui::panel_motion
{
    inline float opening_progress(double start)
    {
        if (ui_state::get_preferences().reduce_motion) return 1.f;
        const float t = std::clamp(float(ImGui::GetTime() - start) / .24f, 0.f, 1.f);
        return 1.f - (1.f - t) * (1.f - t) * (1.f - t);
    }

    // Custom gradients and text bypass ImGuiStyle::Alpha. Fade the whole popup together.
    inline void animate_popup(float progress, ImVec2 position)
    {
        if (progress >= 1.f) return;
        // ImGui truncates window positions. Retain the fractional motion while sliding.
        const auto actual = ImGui::GetWindowPos();
        const ImVec2 offset{position.x - actual.x, position.y - actual.y};
        for (auto& vertex : ImGui::GetWindowDrawList()->VtxBuffer) {
            vertex.pos.x += offset.x;
            vertex.pos.y += offset.y;
            const auto alpha = (vertex.col & IM_COL32_A_MASK) >> IM_COL32_A_SHIFT;
            vertex.col = (vertex.col & ~IM_COL32_A_MASK) | (ImU32(alpha * progress) << IM_COL32_A_SHIFT);
        }
    }

    inline ImVec2 place(ImVec2 p, float width, float height, float direction, float progress)
    {
        const auto& v = *ImGui::GetMainViewport();
        width = std::clamp(width, 1.f, std::max(1.f, v.WorkSize.x - 12));
        height = std::clamp(height, 1.f, std::max(1.f, v.WorkSize.y - 12));
        const float left = v.WorkPos.x + 6;
        const float right = left + std::max(0.f, v.WorkSize.x - width - 12);
        const float top = v.WorkPos.y + 6;
        const float bottom = top + std::max(0.f, v.WorkSize.y - height - 12);
        p.x = std::clamp(p.x, left, right);
        p.y = std::clamp(p.y, top, bottom);
        const float remaining = 1.f - progress;
        p.x = std::clamp(p.x + direction * 26.f * remaining, left, right);
        p.y = std::clamp(p.y + 10.f * remaining, top, bottom);
        ImGui::SetNextWindowPos(p);
        ImGui::SetNextWindowSize({width, height});
        return p;
    }

    inline ImVec2 beside(ImVec2 minimum, ImVec2 maximum, float width, float height, float progress)
    {
        const auto& v = *ImGui::GetMainViewport();
        const float left = minimum.x - v.WorkPos.x;
        const float right = v.WorkPos.x + v.WorkSize.x - maximum.x;
        const bool flip = right < width + 16 && left > right;
        const float x = flip ? minimum.x - 10 - width : maximum.x + 10;
        return place({x, minimum.y}, width, height, flip ? 1.f : -1.f, progress);
    }

    // ImGui retains an inactive window's geometry until it is opened again.
    // Replay only its drawing, never its controls or input handlers.
    inline void closing_panels(int previous_frame)
    {
        auto& context = *ImGui::GetCurrentContext();
        if (previous_frame != context.FrameCount - 1 || ui_state::get_preferences().reduce_motion) return;
        constexpr float duration = .16f;
        for (auto* window : context.Windows) {
            auto* root = window->RootWindow;
            if (!root || root->Active || !(root->Flags & ImGuiWindowFlags_Popup)
                || (root->Flags & (ImGuiWindowFlags_Modal | ImGuiWindowFlags_Tooltip))
                || window->LastFrameActive != root->LastFrameActive || window->Hidden) continue;
            const float elapsed = float(context.Time - root->LastTimeActive);
            if (elapsed >= duration || elapsed < 0.f) continue;
            const float t = elapsed / duration;
            const float fade = 1.f - t*t*(3.f-2.f*t);
            const float direction = root->Pos.x + root->Size.x*.5f < ImGui::GetMainViewport()->GetCenter().x ? 1.f : -1.f;
            const ImVec2 offset{direction * 14.f * (1.f-fade), 8.f * (1.f-fade)};
            auto* out = ImGui::GetForegroundDrawList();
            const auto* src = window->DrawList;
            for (const auto& cmd : src->CmdBuffer) {
                if (!cmd.ElemCount || cmd.UserCallback) continue;
                const auto* indices = src->IdxBuffer.Data + cmd.IdxOffset;
                const auto bounds = std::minmax_element(indices,indices+cmd.ElemCount);
                const unsigned first = *bounds.first, count = *bounds.second - first + 1;
                if (sizeof(ImDrawIdx) == 2 && !(out->Flags & ImDrawListFlags_AllowVtxOffset)
                    && out->_VtxCurrentIdx + count >= 65536) break;
                const auto clip = cmd.ClipRect;
                out->PushClipRect({clip.x+offset.x,clip.y+offset.y},{clip.z+offset.x,clip.w+offset.y},true);
                out->PushTextureID(cmd.TextureId);
                out->PrimReserve(int(cmd.ElemCount),int(count));
                const unsigned base = out->_VtxCurrentIdx;
                for (unsigned i=0; i<cmd.ElemCount; ++i)
                    out->PrimWriteIdx(ImDrawIdx(base + indices[i] - first));
                for (unsigned i=0; i<count; ++i) {
                    const auto& v = src->VtxBuffer[cmd.VtxOffset+first+i];
                    const unsigned alpha = (v.col & IM_COL32_A_MASK) >> IM_COL32_A_SHIFT;
                    out->PrimWriteVtx({v.pos.x+offset.x,v.pos.y+offset.y},v.uv,
                        (v.col & ~IM_COL32_A_MASK) | (ImU32(alpha*fade) << IM_COL32_A_SHIFT));
                }
                out->PopTextureID();
                out->PopClipRect();
            }
        }
    }
}
