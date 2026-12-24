#pragma once
#include <imgui/imgui.h>
#include <imgui/imgui_internal.h>
#include <algorithm>

namespace gui::typography
{
    inline constexpr int glyph_border = 2;
    inline constexpr float raster_density = 2.f;
    inline ImFontConfig font_config(bool icon = false)
    {
        ImFontConfig config{};
        config.RasterizerDensity = raster_density;
        config.OversampleH = 2;
        config.OversampleV = 2;
        config.PixelSnapH = false;
        config.RasterizerMultiply = icon ? 1.f : 1.19f;
        return config;
    }

    // Reserve two transparent texels on each side. Expand both the quad and
    // its UVs together so filtering keeps the edge without stretching the ink.
    inline bool build_font_atlas(ImFontAtlas& atlas, const ImFont* icons)
    {
        atlas.TexGlyphPadding = 2 * glyph_border;
        if (!atlas.Build()) return false;
        const float du = glyph_border * atlas.TexUvScale.x;
        const float dv = glyph_border * atlas.TexUvScale.y;
        constexpr float inset = glyph_border / raster_density;
        for (auto* face : atlas.Fonts) {
            if (face == icons || !face->ConfigData || face->ConfigData->RasterizerDensity != raster_density)
                continue;
            for (auto& glyph : face->Glyphs) {
                if (!glyph.Visible) continue;
                glyph.X0 -= inset; glyph.X1 += inset;
                glyph.Y0 -= inset; glyph.Y1 += inset;
                glyph.U0 -= du; glyph.U1 += du;
                glyph.V0 -= dv; glyph.V1 += dv;
            }
        }
        return true;
    }

    // Workspace controls only; HUD sizes and user-selected HUD scale stay intact.
    inline constexpr float caption = 14.f, control = 15.f, title = 19.f;
    inline constexpr float choice_height = 36.f, popup_padding = 8.f, popup_gap = 4.f;
    inline constexpr float popup_rounding = 12.f, row_rounding = 7.f;
    inline float readable(float size) { return std::max(caption, size); }

    class scoped_font
    {
        ImGuiWindow* window_;
        float previous_scale_;
    public:
        explicit scoped_font(ImFont* font, float size = control)
            : window_(ImGui::GetCurrentWindow()), previous_scale_(window_->FontWindowScale)
        {
            ImGui::PushFont(font ? font : ImGui::GetFont());
            ImGui::SetWindowFontScale(previous_scale_ * size / ImGui::GetFontSize());
        }
        ~scoped_font()
        {
            IM_ASSERT(ImGui::GetCurrentWindow() == window_);
            ImGui::SetWindowFontScale(previous_scale_);
            ImGui::PopFont();
        }
        scoped_font(const scoped_font&) = delete;
        scoped_font& operator=(const scoped_font&) = delete;
    };

    inline void tooltip(const char* text, ImFont* font)
    {
        if (!text || !*text) return;
        ImGui::PushStyleVar(ImGuiStyleVar_WindowPadding, ImVec2(14, 10));
        ImGui::PushStyleVar(ImGuiStyleVar_WindowRounding, 10.f);
        ImGui::PushStyleVar(ImGuiStyleVar_PopupBorderSize, 1.f);
        ImGui::PushStyleColor(ImGuiCol_PopupBg, IM_COL32(22, 22, 27, 252));
        ImGui::PushStyleColor(ImGuiCol_Border, IM_COL32(255, 255, 255, 30));
        ImGui::PushStyleColor(ImGuiCol_Text, IM_COL32(242, 242, 247, 255));
        if (ImGui::BeginTooltip()) {
            {
                scoped_font face(font, 16.f);
                const float width = std::clamp(ImGui::GetMainViewport()->WorkSize.x - 56.f, 80.f, 360.f);
                ImGui::PushTextWrapPos(ImGui::GetCursorPosX() + width);
                ImGui::TextUnformatted(text);
                ImGui::PopTextWrapPos();
            }
            ImGui::EndTooltip();
        }
        ImGui::PopStyleColor(3);
        ImGui::PopStyleVar(3);
    }
}
