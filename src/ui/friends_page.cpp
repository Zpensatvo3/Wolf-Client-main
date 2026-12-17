#ifndef NOMINMAX
#define NOMINMAX
#endif
#include "friends_page.hpp"
#include "../configs/cloud.hpp"
#include "workspace_style.hpp"
#include "../friends/friends.hpp"
#include "../gui/gui.hpp"
#include "../gui/control_draw.hpp"
#include "../gui/ui_state.hpp"
#include "../gui/widgets.hpp"
#include "../modules/core/module_registry.hpp"
#include <algorithm>
#include <cctype>
#include <cmath>
#include <cstdio>
#include <string_view>

namespace gui::friends_page
{
    namespace
    {
        namespace ws = gui::workspace_style;

        struct page_state
        {
            int mode = 0;
            char name[64]{};
            char search[64]{};
            float middle_click_animation = -1.f;
            int scroll_mode = 0;
            std::string scroll_search;
        };

        page_state state;

        ImFont* font(bool bold = false)
        {
            auto* result = bold ? gui::ui_bold_font : gui::ui_font;
            return result ? result : ImGui::GetFont();
        }

        ImU32 accent() { return gui::get_dynamic_color(); }
        ImU32 tint(ImU32 color, float opacity = 1.f) { return ws::with_alpha(color, opacity); }

        void label(ImVec2 at, const char* text, float size = 13.f, ImU32 color = ws::text_secondary,
            bool bold = false, float width = FLT_MAX)
        {
            const ImVec4 clip(at.x, at.y, at.x + width, at.y + size + 4.f);
            ImGui::GetWindowDrawList()->AddText(font(bold), size, at, color, text ? text : "", nullptr, 0.f, &clip);
        }

        void hint(const char* text)
        {
            if (text && *text && ImGui::IsItemHovered(ImGuiHoveredFlags_AllowWhenDisabled))
                ImGui::SetTooltip("%s", text);
        }

        std::string trimmed(std::string_view text)
        {
            const auto space = [](unsigned char c) { return std::isspace(c) != 0; };
            while (!text.empty() && space(static_cast<unsigned char>(text.front()))) text.remove_prefix(1);
            while (!text.empty() && space(static_cast<unsigned char>(text.back()))) text.remove_suffix(1);
            return std::string(text);
        }

        bool matches(std::string_view name, std::string_view query)
        {
            return std::search(name.begin(), name.end(), query.begin(), query.end(), [](unsigned char a, unsigned char b) {
                return std::tolower(a) == std::tolower(b);
            }) != name.end();
        }

        bool action_icon(const char* id, bool remove)
        {
            const auto p = ImGui::GetCursorScreenPos();
            const bool pressed = ImGui::InvisibleButton(id, ImVec2(30.f, 30.f));
            const bool hovered = ImGui::IsItemHovered();
            const bool held = ImGui::IsItemActive();
            if (hovered) ImGui::SetMouseCursor(ImGuiMouseCursor_Hand);

            const auto tone = remove ? ws::danger_col : accent();
            const ImVec2 maximum(p.x + 30.f, p.y + 30.f);
            auto* draw = ImGui::GetWindowDrawList();
            draw->AddRectFilled(p, maximum,
                hovered ? tint(tone, held ? 0.24f : 0.14f) : IM_COL32(255, 255, 255, 7), 6.f);
            draw->AddRect(p, maximum,
                hovered ? tint(tone, 0.44f) : ws::hairline, 6.f);
            const ImU32 glyph_col = hovered ? tone : ws::text_secondary;
            if (remove && gui::icon_font && gui::icon_font->FindGlyphNoFallback(0xF1F8))
            {
                gui::control_draw::centered_label(draw, gui::icon_font, 13.5f, p, maximum, glyph_col, "\xEF\x87\xB8", ImVec2(7, 7));
            }
            else
            {
                const ImVec2 center(p.x + 15.f, p.y + 15.f);
                if (remove) gui::control_draw::close_icon(draw, center, glyph_col);
                else
                {
                    draw->AddLine(ImVec2(center.x - 4.5f, center.y), ImVec2(center.x + 4.5f, center.y), glyph_col, 1.5f);
                    draw->AddLine(ImVec2(center.x, center.y - 4.5f), ImVec2(center.x, center.y + 4.5f), glyph_col, 1.5f);
                }
            }
            hint(remove ? "Remove friend" : "Add friend");
            return pressed;
        }

        void render_sidebar(float width, float height, std::size_t saved_count, std::size_t server_count)
        {
            const ImVec2 pos = ImGui::GetCursorScreenPos();
            const ImVec2 max_p(pos.x + width, pos.y + height);
            auto* draw = ImGui::GetWindowDrawList();
            ws::surface_card(draw, pos, max_p, 9.f, true);

            ImGui::SetCursorScreenPos(ImVec2(pos.x + 16.f, pos.y + 16.f));
            const float inner_w = std::max(1.f, width - 32.f);
            const float inner_h = std::max(1.f, height - 32.f);

            ImGui::PushStyleColor(ImGuiCol_ChildBg, IM_COL32(0, 0, 0, 0));
            if (ImGui::BeginChild("##friends_sidebar", {inner_w, inner_h}, ImGuiChildFlags_None,
                ImGuiWindowFlags_NoScrollbar | ImGuiWindowFlags_NoScrollWithMouse))
            {
                ws::smooth_scroll(gui::ui_state::get_preferences().reduce_motion, false);
                auto* sdraw = ImGui::GetWindowDrawList();
                const ImVec2 top = ImGui::GetCursorScreenPos();

                label(top, "FRIENDS", 11.5f, accent(), true, inner_w);
                label(ImVec2(top.x, top.y + 18.f), "Session Trust List", 16.f, ws::text_primary, true, inner_w);
                label(ImVec2(top.x, top.y + 39.f), "Supported combat modules skip friends.", 12.f, ws::text_muted, false, inner_w);

                // Two compact stat tiles
                const float tile_w = (inner_w - 8.f) * 0.5f;
                const ImVec2 st_y(top.x, top.y + 64.f);
                struct stat_box { const char* title; std::size_t count; bool lit; };
                const stat_box boxes[]{
                    { "SAVED", saved_count, saved_count > 0 },
                    { "SERVER", server_count, false }
                };
                for (int i = 0; i < 2; ++i)
                {
                    const ImVec2 bmin(st_y.x + i * (tile_w + 8.f), st_y.y);
                    const ImVec2 bmax(bmin.x + tile_w, bmin.y + 44.f);
                    sdraw->AddRectFilled(bmin, bmax, ws::card_bg, 7.f);
                    sdraw->AddRect(bmin, bmax, boxes[i].lit ? tint(accent(), 0.34f) : ws::hairline, 7.f);
                    char num[20]{};
                    std::snprintf(num, sizeof(num), "%zu", boxes[i].count);
                    label(ImVec2(bmin.x + 10.f, bmin.y + 6.f), num, 14.5f, boxes[i].lit ? accent() : ws::text_primary, true, tile_w - 16.f);
                    label(ImVec2(bmin.x + 10.f, bmin.y + 25.f), boxes[i].title, 10.5f, ws::text_muted, false, tile_w - 16.f);
                }

                // Middle-click toggle card
                ImGui::SetCursorScreenPos(ImVec2(top.x, st_y.y + 56.f));
                auto* manager = modules::find_module_by_id("friends_manager");
                const ImVec2 mc_min = ImGui::GetCursorScreenPos();
                const ImVec2 mc_max(mc_min.x + inner_w, mc_min.y + 64.f);
                sdraw->AddRectFilled(mc_min, mc_max, ws::card_bg, 8.f);
                sdraw->AddRect(mc_min, mc_max, ws::hairline, 8.f);

                ImGui::BeginDisabled(!manager);
                if (ImGui::InvisibleButton("##middle_click_friends", {inner_w, 64.f}) && manager)
                    manager->toggle_enabled();
                const bool mc_hov = ImGui::IsItemHovered();
                if (mc_hov && manager) ImGui::SetMouseCursor(ImGuiMouseCursor_Hand);
                hint("Aim at a player and press the mouse wheel to add or remove them.");

                const bool enabled = manager && manager->enabled;
                const float target = enabled ? 1.f : 0.f;
                auto& anim = state.middle_click_animation;
                if (anim < 0.f || gui::ui_state::get_preferences().reduce_motion) anim = target;
                else anim = gui::approach(anim, target, 18.f);
                const float eased = anim * anim * (3.f - 2.f * anim);

                label(ImVec2(mc_min.x + 12.f, mc_min.y + 11.f), "Middle-click add", 13.5f, ws::text_primary, true, inner_w - 64.f);
                label(ImVec2(mc_min.x + 12.f, mc_min.y + 32.f), "Toggle friend via crosshair", 11.5f, ws::text_muted, false, inner_w - 64.f);

                const ImVec2 tmin(mc_max.x - 44.f, mc_min.y + 23.f);
                const ImVec2 tmax(mc_max.x - 12.f, tmin.y + 18.f);
                sdraw->AddRectFilled(tmin, tmax, ws::blend_u32(IM_COL32(34, 35, 44, 255), accent(), eased), 9.f);
                sdraw->AddRect(tmin, tmax, eased > 0.2f ? tint(accent(), 0.5f) : ws::hairline_strong, 9.f);
                sdraw->AddCircleFilled(ImVec2(tmin.x + 9.f + eased * 14.f, tmin.y + 9.f), 6.f,
                    eased > 0.25f ? ws::text_primary : ws::text_secondary, 16);
                ImGui::EndDisabled();

                // Quick add by name
                ImGui::SetCursorScreenPos(ImVec2(top.x, mc_max.y + 16.f));
                label(ImGui::GetCursorScreenPos(), "Add player by name", 12.f, ws::text_secondary, true, inner_w);
                ImGui::Dummy({0.f, 18.f});
                ImGui::SetNextItemWidth(std::max(40.f, inner_w - 38.f));
                const bool submitted = ImGui::InputTextWithHint("##friend_name", "Player username...", state.name,
                    IM_ARRAYSIZE(state.name), ImGuiInputTextFlags_EnterReturnsTrue);
                ImGui::SameLine(0.f, 8.f);
                const auto name = trimmed(state.name);
                ImGui::BeginDisabled(name.empty());
                const bool clicked = action_icon("add_friend", false);
                ImGui::EndDisabled();
                if (!name.empty() && (submitted || clicked))
                {
                    friends::add(name);
                    state.name[0] = '\0';
                    gui::push_workspace_toast(name + " added");
                }
            }
            ImGui::EndChild();
            ImGui::PopStyleColor();
        }

        void render_directory(float width, float height,
            const std::vector<std::string>& saved,
            const std::vector<friends::server_player>& players)
        {
            const ImVec2 pos = ImGui::GetCursorScreenPos();
            const ImVec2 max_p(pos.x + width, pos.y + height);
            auto* draw = ImGui::GetWindowDrawList();
            ws::surface_card(draw, pos, max_p, 9.f, false);

            ImGui::SetCursorScreenPos(ImVec2(pos.x + 14.f, pos.y + 14.f));
            const float inner_w = std::max(1.f, width - 28.f);
            const float inner_h = std::max(1.f, height - 28.f);

            ImGui::PushStyleColor(ImGuiCol_ChildBg, IM_COL32(0, 0, 0, 0));
            if (ImGui::BeginChild("##friends_directory", {inner_w, inner_h}, ImGuiChildFlags_None,
                ImGuiWindowFlags_NoScrollbar | ImGuiWindowFlags_NoScrollWithMouse))
            {
                const ImVec2 top = ImGui::GetCursorScreenPos();
                const char* modes[] = { "Saved Friends", "Server Players" };
                const float tab_w = std::min(150.f, inner_w * 0.5f);
                auto* ddraw = ImGui::GetWindowDrawList();
                ddraw->AddRectFilled(top, ImVec2(top.x + tab_w * 2.f, top.y + 32.f), ws::rail_bg, 7.f);
                ddraw->AddRect(top, ImVec2(top.x + tab_w * 2.f, top.y + 32.f), ws::hairline, 7.f);
                for (int i = 0; i < 2; ++i)
                {
                    if (i) ImGui::SameLine(0.f, 0.f);
                    if (ws::tab(modes[i], font(true), tab_w, state.mode == i, accent()))
                        state.mode = i;
                }

                ImGui::SetCursorScreenPos(ImVec2(top.x, top.y + 42.f));
                ImGui::SetNextItemWidth(inner_w);
                ImGui::InputTextWithHint("##friend_search",
                    state.mode == 0 ? "Filter saved friends..." : "Search server players...",
                    state.search, IM_ARRAYSIZE(state.search));

                ImGui::Dummy({0.f, 6.f});
                const auto status = friends::status_message();
                const float list_h = std::max(60.f, ImGui::GetContentRegionAvail().y - (status.empty() ? 0.f : 22.f));

                if (ImGui::BeginChild("##friends_rows", {inner_w, list_h}, ImGuiChildFlags_None,
                    ImGuiWindowFlags_NoScrollbar | ImGuiWindowFlags_NoScrollWithMouse))
                {
                    const bool reset_scroll = state.scroll_mode != state.mode || state.scroll_search != state.search;
                    if (reset_scroll)
                    {
                        state.scroll_mode = state.mode;
                        state.scroll_search = state.search;
                    }
                    ws::smooth_scroll(gui::ui_state::get_preferences().reduce_motion, false, reset_scroll);
                    int visible = 0;
                    auto render_row = [&](const std::string& name, bool added, bool local) {
                        const ImVec2 p = ImGui::GetCursorScreenPos();
                        const float rw = ImGui::GetContentRegionAvail().x;
                        constexpr float rh = 46.f;
                        ws::row(p, rw, added && state.mode == 1, rh, accent());

                        // Monogram avatar circle
                        auto* rdraw = ImGui::GetWindowDrawList();
                        const ImVec2 av_c(p.x + 22.f, p.y + rh * 0.5f);
                        rdraw->AddCircleFilled(av_c, 13.f, added ? tint(accent(), 0.16f) : IM_COL32(255, 255, 255, 10), 20);
                        rdraw->AddCircle(av_c, 13.f, added ? tint(accent(), 0.42f) : ws::hairline, 20);
                        char initial[2]{ name.empty() ? '?' : static_cast<char>(std::toupper(static_cast<unsigned char>(name[0]))), '\0' };
                        gui::control_draw::centered_label(rdraw, font(true), 12.5f,
                            ImVec2(av_c.x - 10.f, av_c.y - 10.f), ImVec2(av_c.x + 10.f, av_c.y + 10.f),
                            added ? accent() : ws::text_secondary, initial, {0.f, 0.f});

                        const float right_pad = state.mode == 1 ? 114.f : 56.f;
                        label(ImVec2(p.x + 44.f, p.y + 15.f), name.c_str(), 14.f,
                            added ? ws::text_primary : ws::text_secondary, true, std::max(24.f, rw - right_pad - 44.f));

                        if (state.mode == 1 && (local || added))
                        {
                            ws::badge(rdraw, font(true), 11.f, ImVec2(p.x + rw - 98.f, p.y + rh * 0.5f),
                                local ? "YOU" : "FRIEND",
                                local ? ws::text_secondary : accent(),
                                local ? IM_COL32(255, 255, 255, 10) : tint(accent(), 0.14f),
                                local ? ws::hairline : tint(accent(), 0.36f));
                        }

                        ImGui::SetCursorScreenPos(ImVec2(p.x + rw - 38.f, p.y + (rh - 30.f) * 0.5f));
                        ImGui::BeginDisabled(local);
                        if (action_icon("toggle_friend", added))
                        {
                            if (added) friends::remove(name);
                            else friends::add(name);
                        }
                        ImGui::EndDisabled();
                        ImGui::SetCursorScreenPos(ImVec2(p.x, p.y + rh + 6.f));
                        ++visible;
                    };

                    if (state.mode == 0)
                    {
                        for (const auto& name : saved)
                        {
                            if (state.search[0] && !matches(name, state.search)) continue;
                            ImGui::PushID(name.c_str());
                            render_row(name, true, false);
                            ImGui::PopID();
                        }
                    }
                    else
                    {
                        for (const auto& player : players)
                        {
                            if (state.search[0] && !matches(player.name, state.search)) continue;
                            ImGui::PushID(player.name.c_str());
                            render_row(player.name, player.friend_added, player.local);
                            ImGui::PopID();
                        }
                    }

                    if (visible > 0) ImGui::Dummy(ImVec2(0.f, 0.f));
                    if (!visible)
                    {
                        const ImVec2 p = ImGui::GetCursorScreenPos();
                        const ImVec2 avail = ImGui::GetContentRegionAvail();
                        const char* text = state.search[0] ? "No matching players"
                            : (state.mode == 0 ? "No friends added yet" : "Join a server to browse online players");
                        const ImVec2 ext = font()->CalcTextSizeA(13.5f, FLT_MAX, 0.f, text);
                        label(ImVec2(p.x + (avail.x - ext.x) * 0.5f, p.y + std::min(90.f, std::max(24.f, avail.y * 0.35f))),
                            text, 13.5f, ws::text_muted);
                    }
                }
                ImGui::EndChild();

                if (!status.empty())
                {
                    ImGui::Dummy({0.f, 4.f});
                    label(ImGui::GetCursorScreenPos(), status.c_str(), 11.5f, ws::text_muted, false, inner_w);
                }
            }
            ImGui::EndChild();
            ImGui::PopStyleColor();
        }
    }

    void render(bool embedded)
    {
        typography::scoped_font workspace_font(font(), 14.f);
        if (!embedded) gui::page_header("Friends", "Manage your session friends");

        if (!configs::cloud::snapshot().signed_in) {
            state = {};
            ImGui::TextDisabled("Sign in under Configs to manage your friends.");
            return;
        }
        ImGui::PushID("friends_workspace");
        ImGui::PushStyleVar(ImGuiStyleVar_FramePadding, ImVec2(10.f, 8.f));
        ImGui::PushStyleVar(ImGuiStyleVar_FrameRounding, 7.f);
        ImGui::PushStyleVar(ImGuiStyleVar_FrameBorderSize, 1.f);
        ImGui::PushStyleVar(ImGuiStyleVar_ItemSpacing, ImVec2(8.f, 6.f));
        ImGui::PushStyleVar(ImGuiStyleVar_WindowPadding, ImVec2(0.f, 0.f));
        ImGui::PushStyleColor(ImGuiCol_FrameBg, ImVec4(.052f, .052f, .068f, 1.f));
        ImGui::PushStyleColor(ImGuiCol_FrameBgHovered, ImVec4(.078f, .078f, .102f, 1.f));
        ImGui::PushStyleColor(ImGuiCol_FrameBgActive, ImVec4(.095f, .095f, .125f, 1.f));
        ImGui::PushStyleColor(ImGuiCol_Border, ImVec4(1.f, 1.f, 1.f, .08f));
        ImGui::PushStyleColor(ImGuiCol_ChildBg, ImVec4(0.f, 0.f, 0.f, 0.f));

        const auto saved = friends::friend_names_snapshot();
        const auto players = friends::server_players_snapshot();
        const ImVec2 avail = ImGui::GetContentRegionAvail();
        const ImVec2 origin = ImGui::GetCursorScreenPos();

        if (avail.x >= 620.f)
        {
            constexpr float gap = 14.f;
            const float side_w = std::clamp(std::floor(avail.x * 0.34f), 250.f, 320.f);
            const float dir_w = std::max(240.f, avail.x - side_w - gap);
            render_sidebar(side_w, avail.y, saved.size(), players.size());
            ImGui::SetCursorScreenPos(ImVec2(origin.x + side_w + gap, origin.y));
            render_directory(dir_w, avail.y, saved, players);
        }
        else
        {
            const float side_h = std::min(265.f, avail.y * 0.48f);
            const float dir_h = std::max(120.f, avail.y - side_h - 12.f);
            render_sidebar(avail.x, side_h, saved.size(), players.size());
            ImGui::SetCursorScreenPos(ImVec2(origin.x, origin.y + side_h + 12.f));
            render_directory(avail.x, dir_h, saved, players);
        }

        ImGui::PopStyleColor(5);
        ImGui::PopStyleVar(5);
        ImGui::PopID();
    }
}
