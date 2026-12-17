#ifndef NOMINMAX
#define NOMINMAX
#endif
#include "config_page.hpp"
#include "../configs/cloud.hpp"
#include "config_page_model.hpp"
#include "workspace_style.hpp"
#include "../gui/gui.hpp"
#include "../gui/control_draw.hpp"
#include "../gui/ui_state.hpp"
#include "../gui/widgets.hpp"
#include "../modules/core/module_registry.hpp"
#include "../modules/core/public_config.hpp"
#include "../friends/friends.hpp"
#include <algorithm>
#include <cfloat>
#include <cmath>
#include <cstdio>

namespace gui::config_page
{
    namespace
    {
        namespace ws = gui::workspace_style;

        enum class operation { none, publish, load, remove };

        struct page_state
        {
            bool focus_name = false;
            int selected = 0, editing = 0, deleting = 0, saving = 0, pending_id = 0;
            model::collection tab = model::collection::local;
            std::unordered_set<int> favourites;
            char search[64]{};
            char name[49]{};
            char description[181]{};
            operation pending = operation::none;
            std::uint64_t started_revision = 0;
            std::string confirm_name;
            model::collection scroll_tab = model::collection::local;
            std::string scroll_search;
        };

        page_state state;

        ImFont* font(bool bold = false)
        {
            auto* result = bold ? gui::ui_bold_font : gui::ui_font;
            return result ? result : ImGui::GetFont();
        }

        ImU32 accent() { return gui::get_dynamic_color(); }
        ImU32 tint(ImU32 color, float opacity) { return ws::with_alpha(color, opacity); }

        void label(ImVec2 at, std::string_view value, float size = 13.f,
            ImU32 color = ws::text_secondary, bool bold = false, float width = FLT_MAX)
        {
            std::string display(value);
            ImFont* f = font(bold);
            if (f->CalcTextSizeA(size, FLT_MAX, 0, display.c_str()).x > width)
            {
                const auto dots = f->CalcTextSizeA(size, FLT_MAX, 0, "...").x;
                while (!display.empty())
                {
                    auto end = display.size() - 1;
                    while (end && (static_cast<unsigned char>(display[end]) & 0xc0) == 0x80) --end;
                    display.resize(end);
                    if (f->CalcTextSizeA(size, FLT_MAX, 0, display.c_str()).x + dots <= width) break;
                }
                display += "...";
            }
            const ImVec4 clip(at.x, at.y, at.x + width, at.y + size + 4.f);
            ImGui::GetWindowDrawList()->AddText(f, size, at, color, display.c_str(), nullptr, 0.f, &clip);
        }

        void tooltip(const char* text)
        {
            if (text && *text && ImGui::IsItemHovered(ImGuiHoveredFlags_AllowWhenDisabled))
                ImGui::SetTooltip("%s", text);
        }

        void wrapped(const char* text, ImU32 color = ws::text_secondary)
        {
            ImGui::PushStyleColor(ImGuiCol_Text, color);
            ImGui::PushTextWrapPos(0.f);
            ImGui::TextUnformatted(text);
            ImGui::PopTextWrapPos();
            ImGui::PopStyleColor();
        }

        enum class icon { load, save, remove, refresh, star };

        void draw_icon(ImVec2 c, icon glyph, ImU32 color)
        {
            auto* draw = ImGui::GetWindowDrawList();
            const char* symbol = nullptr;
            ImWchar codepoint = 0;
            switch (glyph)
            {
            case icon::load:    symbol = "\xEF\x80\x99"; codepoint = 0xF019; break;
            case icon::save:    symbol = "\xEF\x83\x87"; codepoint = 0xF0C7; break;
            case icon::remove:  symbol = "\xEF\x87\xB8"; codepoint = 0xF1F8; break;
            case icon::refresh: symbol = "\xEF\x80\xA1"; codepoint = 0xF021; break;
            case icon::star:    symbol = "\xEF\x80\x85"; codepoint = 0xF005; break;
            }
            if (gui::icon_font && gui::icon_font->FindGlyphNoFallback(codepoint))
            {
                gui::control_draw::centered_label(draw, gui::icon_font, 13.5f,
                    ImVec2(c.x - 8, c.y - 8), ImVec2(c.x + 8, c.y + 8), color, symbol, ImVec2(0, 0));
                return;
            }
            if (glyph == icon::load)
            {
                draw->AddLine(ImVec2(c.x, c.y - 6), ImVec2(c.x, c.y + 3), color, 1.4f);
                draw->AddLine(ImVec2(c.x - 4, c.y), ImVec2(c.x, c.y + 4), color, 1.4f);
                draw->AddLine(ImVec2(c.x + 4, c.y), ImVec2(c.x, c.y + 4), color, 1.4f);
                draw->AddLine(ImVec2(c.x - 5, c.y + 6), ImVec2(c.x + 5, c.y + 6), color, 1.3f);
            }
            else if (glyph == icon::save)
            {
                draw->AddRect(ImVec2(c.x - 5, c.y - 5), ImVec2(c.x + 5, c.y + 5), color, 1.f, 0, 1.3f);
                draw->AddRect(ImVec2(c.x - 2, c.y - 5), ImVec2(c.x + 2, c.y - 1), color, 0, 0, 1.1f);
            }
            else if (glyph == icon::remove)
            {
                draw->AddLine(ImVec2(c.x - 5, c.y - 4), ImVec2(c.x + 5, c.y - 4), color, 1.3f);
                draw->AddRect(ImVec2(c.x - 4, c.y - 3), ImVec2(c.x + 4, c.y + 5), color, 1.f, 0, 1.3f);
            }
            else if (glyph == icon::refresh)
            {
                draw->PathArcTo(c, 5.f, .65f, 5.8f);
                draw->PathStroke(color, 0, 1.4f);
            }
            else
            {
                for (int i = 0; i < 10; ++i)
                {
                    const auto angle = -1.5707963f + i * .6283185f;
                    const auto radius = i % 2 ? 2.8f : 5.6f;
                    draw->PathLineTo(ImVec2(c.x + std::cos(angle) * radius, c.y + std::sin(angle) * radius));
                }
                draw->PathStroke(color, ImDrawFlags_Closed, 1.3f);
            }
        }

        bool icon_button(const char* id, icon glyph, const char* hint, bool active = false)
        {
            const auto p = ImGui::GetCursorScreenPos();
            const bool pressed = ImGui::InvisibleButton(id, ImVec2(30.f, 30.f));
            const bool hovered = ImGui::IsItemHovered();
            const bool held = ImGui::IsItemActive();
            if (hovered) ImGui::SetMouseCursor(ImGuiMouseCursor_Hand);

            const auto tone = glyph == icon::remove ? ws::danger_col : accent();
            const ImVec2 maximum(p.x + 30.f, p.y + 30.f);
            auto* draw = ImGui::GetWindowDrawList();
            draw->AddRectFilled(p, maximum,
                hovered || active ? tint(tone, held ? 0.24f : 0.14f) : IM_COL32(255, 255, 255, 7), 6.f);
            draw->AddRect(p, maximum,
                hovered || active ? tint(tone, 0.42f) : ws::hairline, 6.f);
            draw_icon(ImVec2(p.x + 15.f, p.y + 15.f), glyph,
                hovered || active ? tone : ws::text_secondary);
            tooltip(hint);
            return pressed;
        }

        bool console_button(const char* id, const char* text, ImVec2 size, bool strong = false, bool destructive = false)
        {
            const auto p = ImGui::GetCursorScreenPos();
            const bool pressed = ImGui::InvisibleButton(id, size);
            const bool hover = ImGui::IsItemHovered();
            const bool held = ImGui::IsItemActive();
            if (hover) ImGui::SetMouseCursor(ImGuiMouseCursor_Hand);

            const auto tone = destructive ? ws::danger_col : accent();
            const ImVec2 maximum(p.x + size.x, p.y + size.y);
            auto* draw = ImGui::GetWindowDrawList();
            const ImU32 fill = strong || destructive
                ? tint(tone, held ? 0.30f : (hover ? 0.22f : 0.15f))
                : IM_COL32(255, 255, 255, held ? 24 : (hover ? 16 : 9));
            const ImU32 border = strong || destructive
                ? tint(tone, hover ? 0.65f : 0.44f)
                : (hover ? ws::hairline_strong : ws::hairline);
            draw->AddRectFilled(p, maximum, fill, 7.f);
            draw->AddRect(p, maximum, border, 7.f);
            control_draw::centered_label(draw, font(true), 13.5f, p, maximum,
                destructive ? ws::danger_col : (strong ? ws::text_primary : ws::text_secondary), text, ImVec2(10, 4));
            return pressed;
        }

        void track(operation op, const configs::snapshot& library, int id = 0)
        {
            state.pending = op;
            state.pending_id = id;
            state.started_revision = library.revision;
        }

        void clear_editor()
        {
            state.editing = 0;
            state.name[0] = state.description[0] = '\0';
        }

        void open_editor(const configs::public_config& entry)
        {
            state.editing = entry.id;
            state.focus_name = true;
            model::copy_utf8(state.name, entry.name);
            model::copy_utf8(state.description, entry.description);
        }

        void publish(const configs::snapshot& library, int id, const std::string& name, const std::string& description)
        {
            const auto author = friends::local_player_name();
            if (author.empty() || model::trim(name).empty()) return;
            track(operation::publish, library, id);
            configs::publish(id, model::trim(name), model::trim(description), author,
                modules::export_public_config(), modules::enabled_module_count());
        }

        void render_confirmation(const configs::snapshot& library)
        {
            if ((state.deleting || state.saving) && !ImGui::IsPopupOpen("##config_confirm"))
                ImGui::OpenPopup("##config_confirm");

            ImGui::SetNextWindowPos(ImGui::GetMainViewport()->GetCenter(), ImGuiCond_Appearing, ImVec2(.5f, .5f));
            ImGui::SetNextWindowSize(ImVec2(std::min(410.f, ImGui::GetMainViewport()->WorkSize.x - 32.f), 0.f), ImGuiCond_Always);
            ImGui::PushStyleVar(ImGuiStyleVar_WindowPadding, ImVec2(22.f, 20.f));
            ImGui::PushStyleVar(ImGuiStyleVar_WindowRounding, 10.f);
            ImGui::PushStyleVar(ImGuiStyleVar_PopupRounding, 10.f);
            ImGui::PushStyleVar(ImGuiStyleVar_WindowBorderSize, 1.f);
            ImGui::PushStyleVar(ImGuiStyleVar_ItemSpacing, ImVec2(8.f, 10.f));
            ImGui::PushStyleColor(ImGuiCol_PopupBg, ImVec4(.047f, .047f, .060f, 1.f));
            ImGui::PushStyleColor(ImGuiCol_Border, ImVec4(1.f, 1.f, 1.f, .12f));

            if (ImGui::BeginPopupModal("##config_confirm", nullptr,
                ImGuiWindowFlags_NoTitleBar | ImGuiWindowFlags_AlwaysAutoResize | ImGuiWindowFlags_NoScrollbar))
            {
                {
                    typography::scoped_font body_font(font(), 14.f);
                    const bool deleting = state.deleting != 0;
                    if (ImGui::IsKeyPressed(ImGuiKey_Escape, false))
                    {
                        state.deleting = state.saving = 0;
                        ImGui::CloseCurrentPopup();
                    }
                    {
                        typography::scoped_font title_font(font(true), 17.5f);
                        wrapped(deleting ? "Delete profile?" : "Update profile?", ws::text_primary);
                    }
                    wrapped(state.confirm_name.c_str(), deleting ? ws::danger_col : accent());
                    wrapped(deleting ? "Deletes the cloud profile and its public link."
                        : "Overwrite this profile with your current active module settings?", ws::text_secondary);
                    ImGui::Dummy(ImVec2(0.f, 6.f));

                    const float half = (ImGui::GetContentRegionAvail().x - 8.f) * 0.5f;
                    if (console_button("cancel_confirm", "Cancel", ImVec2(half, 36.f)))
                    {
                        state.deleting = state.saving = 0;
                        ImGui::CloseCurrentPopup();
                    }
                    ImGui::SameLine(0.f, 8.f);
                    const int id = deleting ? state.deleting : state.saving;
                    const auto owned = std::find_if(library.entries.begin(), library.entries.end(),
                        [id](const auto& entry) { return entry.id == id && entry.mine; });
                    ImGui::BeginDisabled(library.busy || state.pending != operation::none || owned == library.entries.end()
                        || (!deleting && friends::local_player_name().empty()));
                    if (console_button("confirm_action", deleting ? "Delete" : "Overwrite", ImVec2(half, 36.f), !deleting, deleting))
                    {
                        if (deleting)
                        {
                            track(operation::remove, library, id);
                            configs::remove(id);
                        }
                        else if (owned != library.entries.end())
                        {
                            publish(library, id, owned->name, owned->description);
                        }
                        state.deleting = state.saving = 0;
                        ImGui::CloseCurrentPopup();
                    }
                    ImGui::EndDisabled();
                }
                ImGui::EndPopup();
            }
            ImGui::PopStyleColor(2);
            ImGui::PopStyleVar(5);
        }

        void render_editor_panel(const configs::snapshot& library, float width, float height)
        {
            const ImVec2 pos = ImGui::GetCursorScreenPos();
            const ImVec2 max_p(pos.x + width, pos.y + height);
            auto* draw = ImGui::GetWindowDrawList();
            ws::surface_card(draw, pos, max_p, 9.f, true);

            ImGui::SetCursorScreenPos(ImVec2(pos.x + 16.f, pos.y + 16.f));
            const float inner_w = std::max(1.f, width - 32.f);
            const float inner_h = std::max(1.f, height - 32.f);

            ImGui::PushStyleColor(ImGuiCol_ChildBg, IM_COL32(0, 0, 0, 0));
            if (ImGui::BeginChild("##profile_editor", {inner_w, inner_h}, ImGuiChildFlags_None,
                ImGuiWindowFlags_NoScrollbar | ImGuiWindowFlags_NoScrollWithMouse))
            {
                ws::smooth_scroll(gui::ui_state::get_preferences().reduce_motion, false);
                const bool busy = library.busy || state.pending != operation::none;
                const bool named = !model::trim(state.name).empty();
                const bool has_player = !friends::local_player_name().empty();
                auto* edraw = ImGui::GetWindowDrawList();
                const ImVec2 top = ImGui::GetCursorScreenPos();

                label(top, state.editing ? "EDIT PROFILE" : "NEW PROFILE", 11.5f, accent(), true, inner_w);
                label(ImVec2(top.x, top.y + 18.f), state.editing ? "Modify profile metadata" : "Snapshot current setup",
                    16.f, ws::text_primary, true, inner_w);

                char meta[64]{};
                std::snprintf(meta, sizeof(meta), "%d active modules ready to capture", modules::enabled_module_count());
                label(ImVec2(top.x, top.y + 40.f), meta, 12.f, ws::text_muted, false, inner_w);
                edraw->AddLine(ImVec2(top.x, top.y + 62.f), ImVec2(top.x + inner_w, top.y + 62.f), ws::hairline);

                ImGui::SetCursorScreenPos(ImVec2(top.x, top.y + 74.f));
                label(ImGui::GetCursorScreenPos(), "Profile name", 12.f, ws::text_secondary, true, inner_w);
                ImGui::Dummy({0.f, 18.f});
                ImGui::BeginDisabled(busy);
                if (state.focus_name)
                {
                    ImGui::SetKeyboardFocusHere();
                    state.focus_name = false;
                }
                ImGui::SetNextItemWidth(-1.f);
                if (ImGui::InputTextWithHint("##name", "e.g. Legit PvP, Crystal...", state.name, IM_ARRAYSIZE(state.name))
                    && model::trim(state.name).empty() && state.editing)
                {
                    clear_editor();
                }

                ImGui::Dummy({0.f, 10.f});
                label(ImGui::GetCursorScreenPos(), "Description (optional)", 12.f, ws::text_secondary, true, inner_w);
                ImGui::Dummy({0.f, 18.f});
                ImGui::InputTextMultiline("##description", state.description, IM_ARRAYSIZE(state.description), ImVec2(-1.f, 78.f));
                ImGui::EndDisabled();

                ImGui::Dummy({0.f, 6.f});
                label(ImGui::GetCursorScreenPos(), has_player
                    ? "Cloud only. Private by default."
                    : "Join a world to save or update a profile.",
                    11.5f, has_player ? ws::text_muted : ws::danger_col, false, inner_w);
                ImGui::Dummy({0.f, 22.f});

                ImGui::BeginDisabled(busy || !named || !has_player);
                const float primary_w = state.editing || named ? std::max(100.f, inner_w - 86.f) : inner_w;
                if (console_button("publish", state.editing ? "Save changes" : "Create profile", ImVec2(primary_w, 36.f), true))
                    publish(library, state.editing, state.name, state.description);
                tooltip(!has_player ? "Join a world to create a profile." : "Save your current module settings.");
                ImGui::EndDisabled();

                if (state.editing || named)
                {
                    ImGui::SameLine(0.f, 8.f);
                    if (console_button("cancel_edit", "Clear", ImVec2(78.f, 36.f)))
                        clear_editor();
                }
            }
            ImGui::EndChild();
            ImGui::PopStyleColor();
        }

        void render_library_panel(const configs::snapshot& library, float width, float height)
        {
            const ImVec2 pos = ImGui::GetCursorScreenPos();
            const ImVec2 max_p(pos.x + width, pos.y + height);
            auto* draw = ImGui::GetWindowDrawList();
            ws::surface_card(draw, pos, max_p, 9.f, false);

            ImGui::SetCursorScreenPos(ImVec2(pos.x + 14.f, pos.y + 14.f));
            const float inner_w = std::max(1.f, width - 28.f);
            const float inner_h = std::max(1.f, height - 28.f);

            ImGui::PushStyleColor(ImGuiCol_ChildBg, IM_COL32(0, 0, 0, 0));
            if (ImGui::BeginChild("##profile_library", {inner_w, inner_h}, ImGuiChildFlags_None,
                ImGuiWindowFlags_NoScrollbar | ImGuiWindowFlags_NoScrollWithMouse))
            {
                const ImVec2 top = ImGui::GetCursorScreenPos();
                const char* collections[] = { "My Profiles", "Favourites" };
                const float tab_w = std::min(132.f, (inner_w - 40.f) * 0.5f);

                // Segmented tab pill backing
                auto* ldraw = ImGui::GetWindowDrawList();
                ldraw->AddRectFilled(top, ImVec2(top.x + tab_w * 2.f, top.y + 32.f), ws::rail_bg, 7.f);
                ldraw->AddRect(top, ImVec2(top.x + tab_w * 2.f, top.y + 32.f), ws::hairline, 7.f);
                for (int i = 0; i < 2; ++i)
                {
                    if (i) ImGui::SameLine(0.f, 0.f);
                    if (ws::tab(collections[i], font(true), tab_w, static_cast<int>(state.tab) == i, accent()))
                        state.tab = static_cast<model::collection>(i);
                }

                ImGui::SetCursorScreenPos(ImVec2(top.x + inner_w - 30.f, top.y + 1.f));
                ImGui::BeginDisabled(library.busy || state.pending != operation::none);
                if (icon_button("refresh", icon::refresh, "Refresh profiles"))
                {
                    configs::refresh();
                }
                ImGui::EndDisabled();

                // Filter input
                ImGui::SetCursorScreenPos(ImVec2(top.x, top.y + 42.f));
                ImGui::SetNextItemWidth(inner_w);
                ImGui::InputTextWithHint("##config_filter", "Filter profiles by name or description...",
                    state.search, IM_ARRAYSIZE(state.search));

                ImGui::Dummy({0.f, 6.f});
                const auto entries = model::filter(library, state.tab, state.search, state.favourites, model::order::newest);
                const bool show_status = library.busy || state.pending != operation::none || !library.success;
                const float rows_h = std::max(60.f, ImGui::GetContentRegionAvail().y - (show_status ? 24.f : 0.f));

                if (ImGui::BeginChild("##rows", {inner_w, rows_h}, ImGuiChildFlags_None,
                    ImGuiWindowFlags_NoScrollbar | ImGuiWindowFlags_NoScrollWithMouse))
                {
                    const bool reset_scroll = state.scroll_tab != state.tab || state.scroll_search != state.search;
                    if (reset_scroll)
                    {
                        state.scroll_tab = state.tab;
                        state.scroll_search = state.search;
                    }
                    ws::smooth_scroll(gui::ui_state::get_preferences().reduce_motion, false, reset_scroll);
                    const bool busy = library.busy || state.pending != operation::none;
                    for (const auto* entry : entries)
                    {
                        ImGui::PushID(entry->id);
                        const ImVec2 row_pos = ImGui::GetCursorScreenPos();
                        const float row_w = ImGui::GetContentRegionAvail().x;
                        constexpr float row_h = 54.f;
                        const float actions_w = entry->mine ? 106.f : 72.f;
                        const bool active_row = state.selected == entry->id || state.editing == entry->id;

                        ws::row(row_pos, row_w, active_row, row_h, accent());
                        ImGui::BeginDisabled(busy);
                        if (ImGui::InvisibleButton("name", ImVec2(std::max(1.f, row_w - actions_w), row_h)) && entry->mine)
                            open_editor(*entry);
                        if (ImGui::IsItemHovered() && entry->mine)
                            ImGui::SetMouseCursor(ImGuiMouseCursor_Hand);

                        const float text_w = std::max(24.f, row_w - actions_w - 24.f);
                        label(ImVec2(row_pos.x + 14.f, row_pos.y + 9.f), entry->name, 14.f,
                            active_row ? accent() : ws::text_primary, true, text_w);

                        std::string sub = entry->author_name.empty() ? "Cloud" : entry->author_name;
                        if (entry->module_count > 0)
                            sub += "  /  " + std::to_string(entry->module_count) + " modules";
                        if (!entry->description.empty())
                            sub += "  /  " + entry->description;
                        label(ImVec2(row_pos.x + 14.f, row_pos.y + 30.f), sub, 11.8f, ws::text_muted, false, text_w);

                        const auto hint = entry->name + "\nby " + entry->author_name
                            + (entry->description.empty() ? "" : "\n" + entry->description)
                            + (entry->mine ? "\nClick to edit. Right-click for favourites." : "");
                        tooltip(hint.c_str());

                        if (ImGui::BeginPopupContextItem("##config_actions"))
                        {
                            const bool starred = state.favourites.contains(entry->id);
                            if (ImGui::MenuItem(starred ? "Remove favourite" : "Add to session favourites"))
                            {
                                if (starred) state.favourites.erase(entry->id);
                                else state.favourites.insert(entry->id);
                            }
                            ImGui::EndPopup();
                        }

                        ImGui::SetCursorScreenPos(ImVec2(row_pos.x + row_w - actions_w + 4.f, row_pos.y + (row_h - 30.f) * 0.5f));
                        if (icon_button("load", icon::load, "Load this profile (replaces current settings)"))
                        {
                            track(operation::load, library, entry->id);
                            configs::load(entry->id);
                        }
                        ImGui::SameLine(0.f, 4.f);
                        if (entry->mine)
                        {
                            ImGui::BeginDisabled(friends::local_player_name().empty());
                            if (icon_button("save", icon::save, "Update with current settings"))
                            {
                                state.saving = entry->id;
                                state.confirm_name = entry->name;
                            }
                            ImGui::EndDisabled();
                            ImGui::SameLine(0.f, 4.f);
                            if (icon_button("delete", icon::remove, "Delete profile"))
                            {
                                state.deleting = entry->id;
                                state.confirm_name = entry->name;
                            }
                        }
                        else
                        {
                            const bool starred = state.favourites.contains(entry->id);
                            if (icon_button("favourite", icon::star, starred ? "Remove favourite" : "Add to session favourites", starred))
                            {
                                if (starred) state.favourites.erase(entry->id);
                                else state.favourites.insert(entry->id);
                            }
                        }
                        ImGui::EndDisabled();
                        ImGui::SetCursorScreenPos(ImVec2(row_pos.x, row_pos.y + row_h + 6.f));
                        ImGui::PopID();
                    }
                    if (!entries.empty()) ImGui::Dummy(ImVec2(0.f, 0.f));

                    if (entries.empty())
                    {
                        ImGui::Dummy(ImVec2(0.f, 18.f));
                        wrapped(library.busy ? "Reading profiles..."
                            : state.search[0] ? "No profiles match your filter."
                            : state.tab == model::collection::favourites ? "No favourites pinned yet."
                            : "No profiles yet. Create one on the right.", ws::text_muted);
                    }
                }
                ImGui::EndChild();

                if (show_status)
                {
                    ImGui::Dummy({0.f, 4.f});
                    label(ImGui::GetCursorScreenPos(),
                        library.busy || state.pending != operation::none ? "Working..." : library.status,
                        11.5f, library.success ? ws::text_muted : ws::danger_col, false, inner_w);
                }
            }
            ImGui::EndChild();
            ImGui::PopStyleColor();
        }
    }

    void render(bool embedded)
    {
        ImGui::PushID("config_workspace");
        auto library = configs::get_snapshot();
        std::string payload, loaded_name;
        if (!library.busy && configs::consume_pending_payload(payload, loaded_name))
        {
            std::string result;
            const bool applied = modules::apply_public_config(payload, result, false);
            if (applied) state.selected = state.pending_id;
            gui::push_workspace_toast(loaded_name + ": " + result, applied);
        }

        if (state.pending != operation::none && library.revision > state.started_revision && !library.busy)
        {
            if (library.success)
            {
                if (state.pending == operation::publish)
                {
                    clear_editor();
                    state.tab = model::collection::local;
                }
                else if (state.pending == operation::remove)
                {
                    if (state.editing == state.pending_id) clear_editor();
                    if (state.selected == state.pending_id) state.selected = 0;
                    state.favourites.erase(state.pending_id);
                }
            }
            if (state.pending != operation::load || !library.success)
                gui::push_workspace_toast(library.status, library.success);
            state.pending = operation::none;
        }

        if (!embedded) gui::page_header("Configs", "Private cloud profiles");

        typography::scoped_font workspace_font(font(), 14.f);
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

        namespace cloud = configs::cloud;
        using task = cloud::action;
        const auto sync = cloud::snapshot();
        library.busy = library.busy || sync.busy;
        static int generation = 0;
        static bool account_open = false, creating = false, sharing = false;
        static bool backed_up = false, confirming = false;
        static char recovery[66]{}, invite[34]{};
        static double copied_until = 0;
        if (generation != sync.generation) {
            generation = sync.generation;
            state = {};
            account_open = sync.needs_backup && !backed_up;
            if (!sync.signed_in) backed_up = false;
            creating = sharing = confirming = false;
            copied_until = 0;
            std::fill_n(invite, sizeof invite, 0);
            std::fill_n(recovery, sizeof recovery, 0);
        }
        if (sync.signed_in && !account_open) {
            if (console_button("cloud", "Cloud", {88, 30}, true)) {
                account_open = true;
                sharing = confirming = false;
            }
            ImGui::SameLine();
            ImGui::TextDisabled("%s", sync.busy ? "Syncing..." : sync.status.c_str());
        }
        if (!sync.signed_in || account_open) {
            const auto space = ImGui::GetContentRegionAvail();
            const float width = std::clamp(space.x, 1.f, 460.f);
            const float height = std::clamp(space.y, 1.f, sharing ? 382.f : 322.f);
            const auto pos = ImGui::GetCursorScreenPos();
            ImGui::SetCursorScreenPos({pos.x+(space.x-width)*.5f, pos.y+(space.y-height)*.5f});
            ImGui::PushStyleVar(ImGuiStyleVar_WindowPadding, {22,20});
            ImGui::PushStyleVar(ImGuiStyleVar_ChildRounding, 12.f);
            ImGui::PushStyleVar(ImGuiStyleVar_ItemSpacing, {8,10});
            ImGui::PushStyleColor(ImGuiCol_ChildBg, ImVec4(.057f,.057f,.076f,.98f));
            if (ImGui::BeginChild("cloud_panel", {width,height}, true)) {
                const float w = std::max(1.f, ImGui::GetContentRegionAvail().x);
                const ImVec2 full(w,34), half(std::max(1.f,(w-8)/2),32);
                const auto copy = [&](const std::string& value) {
                    if (value.empty()) return;
                    ImGui::SetClipboardText(value.c_str());
                    copied_until = ImGui::GetTime()+2;
                };
                {
                    typography::scoped_font title(font(true), 19.f);
                    ImGui::TextUnformatted("OneStep Cloud");
                }
                ImGui::TextDisabled("%s", sync.busy ? "Connecting..." :
                    sync.status.empty() ? "Profiles, friends and keybinds" : sync.status.c_str());
                ImGui::Separator();
                ImGui::BeginDisabled(sync.busy);
                if (!sync.signed_in) {
                    if (!creating) {
                        ImGui::TextUnformatted("Sign in with your private recovery code");
                        ImGui::SetNextItemWidth(-1);
                        const bool enter = ImGui::InputTextWithHint("##private", "64-character recovery code",
                            recovery, sizeof recovery, ImGuiInputTextFlags_Password | ImGuiInputTextFlags_EnterReturnsTrue);
                        if (console_button("login","Sign in",full,true) || enter) {
                            cloud::request(task::restore,recovery);
                            std::fill_n(recovery,sizeof recovery,0);
                        }
                        ImGui::TextDisabled("Session only. Sign in again after restarting.");
                        if (console_button("new","Create a separate account",full)) {
                            std::fill_n(recovery,sizeof recovery,0);
                            creating=true;
                        }
                    } else {
                        ImGui::TextWrapped("Start with an empty account? This will not recover existing profiles. Save the new code before closing the game.");
                        if (console_button("cancel","Back to sign in",half)) creating=false;
                        ImGui::SameLine();
                        if (console_button("create","Create account",half,true)) cloud::request(task::create);
                    }
                } else {
                    if (console_button("account","Account",half,!sharing)) sharing=false;
                    ImGui::SameLine();
                    if (console_button("sharing","Sharing",half,sharing)) sharing=true;
                    if (!sharing) {
                        ImGui::TextWrapped("Keep your recovery code private. It grants full access and is not saved by OneStep.");
                        if (console_button("copy",ImGui::GetTime()<copied_until ? "Copied" : "Copy recovery code",full,true))
                            copy(cloud::recovery_code());
                        if (sync.needs_backup && !backed_up)
                            ImGui::Checkbox("I saved my recovery code", &backed_up);
                        else {
                            if (console_button("refresh",confirming ? "Cancel" : "Sync now",half)) {
                                if (!confirming) cloud::request(task::sync);
                                confirming=false;
                            }
                            ImGui::SameLine();
                            if (console_button("logout",confirming ? "Confirm sign out" : "Sign out",half,false,true)) {
                                if (confirming) cloud::request(task::sign_out);
                                confirming=!confirming;
                            }
                        }
                    } else {
                        const auto it=std::find_if(library.entries.begin(),library.entries.end(),
                            [](const auto& item){return item.id==state.editing;});
                        if (it!=library.entries.end()) {
                            ImGui::Text("Saved profile: %s",it->name.c_str());
                            ImGui::TextDisabled("Anyone with the code can read this profile.");
                            if (console_button("share","Create public code",half,true)) cloud::request(task::share,{},it->id);
                            ImGui::SameLine();
                            if (console_button("revoke","Revoke code",half,false,true)) cloud::request(task::revoke,{},it->id);
                        } else ImGui::TextDisabled("Open a saved profile for editing to share it.");
                        if (!sync.share_code.empty() && console_button("public",ImGui::GetTime()<copied_until ? "Copied" : "Copy share code",full))
                            copy(sync.share_code);
                        ImGui::Separator();
                        ImGui::SetNextItemWidth(-1);
                        ImGui::InputTextWithHint("##invite","32-character share code",invite,sizeof invite,ImGuiInputTextFlags_Password);
                        if (console_button("import","Import a copy",full,true)) {
                            cloud::request(task::import_code,invite);
                            std::fill_n(invite,sizeof invite,0);
                        }
                    }
                    if ((!sync.needs_backup || backed_up) && console_button("back","Back to profiles",full))
                        account_open=false;
                }
                ImGui::EndDisabled();
            }
            ImGui::EndChild();
            ImGui::PopStyleColor(6);
            ImGui::PopStyleVar(8);
            ImGui::PopID();
            return;
        }
        const ImVec2 avail = ImGui::GetContentRegionAvail();
        const ImVec2 origin = ImGui::GetCursorScreenPos();
        if (avail.x >= 640.f)
        {
            constexpr float gap = 14.f;
            const float editor_w = std::clamp(std::floor(avail.x * 0.36f), 260.f, 350.f);
            const float library_w = std::max(240.f, avail.x - editor_w - gap);
            render_library_panel(library, library_w, avail.y);
            ImGui::SetCursorScreenPos(ImVec2(origin.x + library_w + gap, origin.y));
            render_editor_panel(library, editor_w, avail.y);
        }
        else
        {
            const float editor_h = std::min(300.f, avail.y * 0.48f);
            const float library_h = std::max(120.f, avail.y - editor_h - 12.f);
            render_editor_panel(library, avail.x, editor_h);
            ImGui::SetCursorScreenPos(ImVec2(origin.x, origin.y + editor_h + 12.f));
            render_library_panel(library, avail.x, library_h);
        }

        render_confirmation(library);
        ImGui::PopStyleColor(5);
        ImGui::PopStyleVar(5);
        ImGui::PopID();
    }
}
