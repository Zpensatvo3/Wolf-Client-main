#ifndef NOMINMAX
#define NOMINMAX
#endif
#include "themes_page.hpp"
#include "workspace_style.hpp"
#include "../gui/gui.hpp"
#include "../gui/ui_state.hpp"
#include "../gui/theme_palette.hpp"
#include "../gui/ui_typography.hpp"
#include "../gui/widgets.hpp"
#include <algorithm>
#include <cmath>

namespace gui::themes_page
{
    namespace
    {
        namespace ws = gui::workspace_style;
        float motion_anim = -1.f;

        ImU32 tone(theme::color color, float opacity = 1.f)
        {
            return ImGui::GetColorU32(ImVec4(color.r, color.g, color.b, opacity));
        }

        void render_motion_toggle(ImDrawList* draw, ImFont* text_font, ImVec2 tpos, float tw)
        {
            auto& prefs = ui_state::get_preferences();
            ImGui::SetCursorScreenPos(tpos);
            if (ImGui::InvisibleButton("##reduce_motion_toggle", {tw, 24.f}))
            {
                prefs.reduce_motion = !prefs.reduce_motion;
                ui_state::mark_preferences_dirty();
            }
            if (ImGui::IsItemHovered()) ImGui::SetMouseCursor(ImGuiMouseCursor_Hand);

            const float target = prefs.reduce_motion ? 1.f : 0.f;
            if (motion_anim < 0.f) motion_anim = target;
            else motion_anim = gui::approach(motion_anim, target, 18.f);
            const float eased = motion_anim * motion_anim * (3.f - 2.f * motion_anim);

            const ImU32 acc = gui::get_dynamic_color();
            draw->AddText(text_font, 12.5f, ImVec2(tpos.x, tpos.y + 4.f), ws::text_secondary, "Reduce motion");
            const ImVec2 pmin(tpos.x + tw - 32.f, tpos.y + 3.f);
            const ImVec2 pmax(tpos.x + tw, tpos.y + 21.f);
            draw->AddRectFilled(pmin, pmax, ws::blend_u32(IM_COL32(34, 35, 44, 255), acc, eased), 9.f);
            draw->AddRect(pmin, pmax, eased > 0.2f ? ws::with_alpha(acc, 0.5f) : ws::hairline_strong, 9.f);
            draw->AddCircleFilled(ImVec2(pmin.x + 9.f + eased * 14.f, pmin.y + 9.f), 6.f,
                eased > 0.25f ? ws::text_primary : ws::text_secondary, 16);
        }

        void render_palettes(float width)
        {
            auto* draw = ImGui::GetWindowDrawList();
            auto* text_font = gui::ui_font ? gui::ui_font : ImGui::GetFont();
            auto* bold = gui::ui_bold_font ? gui::ui_bold_font : text_font;

            constexpr float gap = 10.f;
            const int columns = std::clamp(static_cast<int>((width - 32.f + gap) / 168.f), 1, 4);
            const int rows = (theme::count + columns - 1) / columns;
            constexpr float tile_h = 62.f;
            const bool inline_motion = width >= 420.f;
            const float grid_top_offset = inline_motion ? 62.f : 92.f;
            const float card_h = grid_top_offset + rows * (tile_h + gap) - gap + 18.f;

            const ImVec2 card_pos = ImGui::GetCursorScreenPos();
            const ImVec2 card_max(card_pos.x + width, card_pos.y + card_h);
            ws::surface_card(draw, card_pos, card_max, 9.f, false);

            draw->AddText(bold, 12.f, ImVec2(card_pos.x + 16.f, card_pos.y + 15.f), ws::text_secondary, "ACCENT PALETTE");
            const ImVec4 sub_clip(card_pos.x + 16.f, card_pos.y + 30.f,
                inline_motion ? card_max.x - 178.f : card_max.x - 16.f, card_pos.y + 52.f);
            draw->AddText(text_font, 12.f, ImVec2(card_pos.x + 16.f, card_pos.y + 32.f), ws::text_muted,
                "Dynamic color gradient applied across console accents and overlays.", nullptr, 0.f, &sub_clip);

            if (inline_motion)
                render_motion_toggle(draw, text_font, ImVec2(card_max.x - 16.f - 152.f, card_pos.y + 15.f), 152.f);
            else
                render_motion_toggle(draw, text_font, ImVec2(card_pos.x + 16.f, card_pos.y + 56.f), std::min(180.f, std::max(120.f, width - 32.f)));

            const float inner_w = width - 32.f;
            const ImVec2 size(std::max(1.f, (inner_w - gap * (columns - 1)) / columns), tile_h);
            const ImVec2 start(card_pos.x + 16.f, card_pos.y + grid_top_offset);

            for (int i = 0; i < theme::count; ++i)
            {
                ImGui::PushID(i);
                const ImVec2 p(std::floor(start.x + (i % columns) * (size.x + gap)),
                    std::floor(start.y + (i / columns) * (size.y + gap)));
                const ImVec2 maximum(p.x + size.x, p.y + size.y);
                ImGui::SetCursorScreenPos(p);
                if (ImGui::InvisibleButton("##palette", size) && gui::active_theme != i)
                {
                    gui::active_theme = i;
                    ui_state::mark_preferences_dirty();
                }
                const bool selected = gui::active_theme == i;
                const bool hovered = ImGui::IsItemHovered();
                if (hovered) ImGui::SetMouseCursor(ImGuiMouseCursor_Hand);

                const auto& palette = theme::palettes[i];
                const ImU32 c0 = tone(palette.stops[0]);
                const ImU32 c1 = tone(palette.stops[1]);
                const ImU32 c2 = tone(palette.stops[2]);

                draw->AddRectFilled(p, maximum,
                    selected ? tone(palette.stops[0], 0.12f) : (hovered ? ws::card_hover_bg : ws::card_bg), 8.f);
                draw->AddRect(p, maximum,
                    selected ? tone(palette.stops[0], 0.68f) : (hovered ? ws::hairline_strong : ws::hairline), 8.f);

                // Precision 3-stop horizontal spectrum bar at top of card
                const ImVec2 bar_min(p.x + 10.f, p.y + 11.f);
                const ImVec2 bar_mid(p.x + size.x * 0.5f, p.y + 18.f);
                const ImVec2 bar_max(maximum.x - 10.f, p.y + 18.f);
                draw->AddRectFilledMultiColor(bar_min, bar_mid, c0, c1, c1, c0);
                draw->AddRectFilledMultiColor(ImVec2(bar_mid.x, bar_min.y), bar_max, c1, c2, c2, c1);
                draw->AddRect(bar_min, bar_max, IM_COL32(255, 255, 255, 28), 2.f);

                const ImVec4 clip(p.x + 10.f, p.y + 26.f, maximum.x - 28.f, maximum.y - 8.f);
                draw->AddText(bold, 13.5f, ImVec2(p.x + 10.f, p.y + 31.f),
                    selected ? ws::text_primary : ws::text_secondary,
                    i == 0 ? "OneStep" : palette.name, nullptr, 0.f, &clip);

                if (selected)
                {
                    const ImVec2 c(maximum.x - 16.f, p.y + 39.f);
                    draw->AddCircleFilled(c, 6.5f, c0, 16);
                    const ImVec2 check[] = { {c.x - 2.8f, c.y}, {c.x - 0.8f, c.y + 2.f}, {c.x + 2.8f, c.y - 2.5f} };
                    draw->AddPolyline(check, 3, IM_COL32_WHITE, 0, 1.5f);
                }
                ImGui::PopID();
            }

            ImGui::SetCursorScreenPos(ImVec2(card_pos.x, card_max.y + 10.f));
            ImGui::Dummy({0.f, 0.f});
        }
    }

    void render()
    {
        typography::scoped_font workspace_font(gui::ui_font, 14.f);
        ImGui::PushID("theme_selection");
        ImGui::PushStyleVar(ImGuiStyleVar_FramePadding, ImVec2(8.f, 5.f));
        ImGui::PushStyleVar(ImGuiStyleVar_FrameRounding, 6.f);
        ImGui::PushStyleVar(ImGuiStyleVar_GrabRounding, 6.f);
        ImGui::PushStyleVar(ImGuiStyleVar_WindowPadding, ImVec2(0.f, 0.f));
        ImGui::PushStyleVar(ImGuiStyleVar_ItemSpacing, ImVec2(8.f, 6.f));
        ImGui::PushStyleColor(ImGuiCol_ChildBg, IM_COL32(0, 0, 0, 0));
        ImGui::PushStyleColor(ImGuiCol_Border, ImVec4(1.f, 1.f, 1.f, .08f));
        ImGui::PushStyleColor(ImGuiCol_FrameBg, ImVec4(.06f, .06f, .08f, 1.f));
        ImGui::PushStyleColor(ImGuiCol_FrameBgHovered, ImVec4(.09f, .09f, .12f, 1.f));
        ImGui::PushStyleColor(ImGuiCol_FrameBgActive, ImVec4(.11f, .11f, .15f, 1.f));
        const auto accent = gui::get_dynamic_color();
        ImGui::PushStyleColor(ImGuiCol_SliderGrab, accent.Value);
        ImGui::PushStyleColor(ImGuiCol_SliderGrabActive, accent.Value);

        if (ImGui::BeginChild("##appearance_surface", ImVec2(0.f, 0.f), ImGuiChildFlags_None,
            ImGuiWindowFlags_NoScrollbar | ImGuiWindowFlags_NoScrollWithMouse))
        {
            ws::smooth_scroll(ui_state::get_preferences().reduce_motion, false);
            const float width = ImGui::GetContentRegionAvail().x;
            render_palettes(width);
        }
        ImGui::EndChild();
        ImGui::PopStyleColor(7);
        ImGui::PopStyleVar(5);
        ImGui::PopID();
    }
}
