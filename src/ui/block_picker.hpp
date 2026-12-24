#pragma once
#include "../gui/ui_typography.hpp"
#include "../gui/control_draw.hpp"
#include "panel_motion.hpp"
#include "workspace_style.hpp"
#include <unordered_set>
#include <string_view>
#include <algorithm>
#include <cctype>
#include <cstdio>
#include <span>
#include <string>
#include <vector>

namespace gui::block_picker
{
    struct entry { std::string key, name, searchable; };
    inline std::string lowercase(std::string text)
    {
        for (char& character : text) character = static_cast<char>(std::tolower(static_cast<unsigned char>(character)));
        return text;
    }
    struct state { bool selected_only = false; double opened = 0; char search[64]{}; };

    template<class DrawIcon> bool render(std::span<const entry> catalog, std::vector<std::string>& selected,
        state& view, ImFont* font, ImVec4 accent, DrawIcon draw_icon)
    {
        typography::scoped_font readable(font);
        bool changed = false;
        const float width = ImGui::GetContentRegionAvail().x;
        char count_text[32]{};
        std::snprintf(count_text, sizeof(count_text), "%zu selected", selected.size());
        const auto anchor = ImGui::GetCursorScreenPos();
        auto* parent = ImGui::GetWindowDrawList();
        const bool open = ImGui::InvisibleButton("##choose_blocks", {width,44});
        const bool hovered = ImGui::IsItemHovered();
        if (hovered) ImGui::SetMouseCursor(ImGuiMouseCursor_Hand);
        const float right = anchor.x + width;
        parent->AddRectFilled(anchor,{right,anchor.y+44},IM_COL32(255,255,255,hovered ? 19 : 10),10);
        parent->AddText(font,15,{anchor.x+10,anchor.y+14},IM_COL32_WHITE,"Blocks");
        const auto count_width = font->CalcTextSizeA(14,FLT_MAX,0,count_text).x;
        parent->AddText(font,14,{right-count_width-32,anchor.y+15},workspace_style::text_secondary,count_text);
        const ImVec2 arrow[]{{right-19,anchor.y+18},{right-15,anchor.y+22},{right-19,anchor.y+26}};
        parent->AddPolyline(arrow,3,workspace_style::text_secondary,0,1.6f);

        constexpr const char* id = "##block_picker";
        if (open) {
            view.opened = ImGui::GetTime();
            ImGui::OpenPopup(id);
        }
        if (!ImGui::IsPopupOpen(id)) return false;
        const float progress = panel_motion::opening_progress(view.opened);
        const auto pos = panel_motion::beside(anchor,{right,anchor.y+44},344,444,progress);
        ImGui::PushStyleVar(ImGuiStyleVar_WindowPadding,{14,14});
        ImGui::PushStyleVar(ImGuiStyleVar_PopupRounding,16.f);
        ImGui::PushStyleVar(ImGuiStyleVar_PopupBorderSize,0.f);
        ImGui::PushStyleVar(ImGuiStyleVar_FrameRounding,9.f);
        ImGui::PushStyleColor(ImGuiCol_PopupBg,IM_COL32(11,11,14,252));
        if (!ImGui::BeginPopup(id,ImGuiWindowFlags_NoScrollbar | ImGuiWindowFlags_NoMove)) {
            ImGui::PopStyleColor();
            ImGui::PopStyleVar(4);
            return false;
        }
        auto* draw = ImGui::GetWindowDrawList();
        const auto start = ImGui::GetCursorScreenPos();
        const float w = ImGui::GetContentRegionAvail().x;
        const auto at = [&](float x, float y) { return ImVec2(start.x+x,start.y+y); };
        const auto hit = [&](const char* name, ImVec2 p, ImVec2 size) {
            ImGui::SetCursorScreenPos(p);
            const bool clicked = ImGui::InvisibleButton(name,size);
            if (ImGui::IsItemHovered()) ImGui::SetMouseCursor(ImGuiMouseCursor_Hand);
            return clicked;
        };
        draw->AddText(font,18,start,IM_COL32_WHITE,"Blocks");
        draw->AddText(font,14,at(68,3),workspace_style::text_secondary,count_text);
        if (hit("##close",at(w-25,-4),{28,28})) ImGui::CloseCurrentPopup();
        control_draw::close_button_icon(at(w-11,10));

        bool reset = open;
        ImGui::SetCursorScreenPos(at(0,34));
        ImGui::PushStyleColor(ImGuiCol_FrameBg,IM_COL32(25,25,31,255));
        ImGui::PushStyleColor(ImGuiCol_TextDisabled,workspace_style::text_muted);
        ImGui::PushStyleVar(ImGuiStyleVar_FramePadding,{12,10});
        ImGui::SetNextItemWidth(w);
        if (ImGui::InputTextWithHint("##block_filter","Search blocks",view.search,IM_ARRAYSIZE(view.search)))
            reset = true;
        ImGui::PopStyleVar();
        ImGui::PopStyleColor(2);

        const float tabs = w-44;
        draw->AddRectFilled(at(0,79),at(tabs,113),IM_COL32(21,21,26,255),10);
        for (int i=0;i<2;++i) {
            const float x = i*tabs*.5f;
            const auto lo = at(x+2,81), hi = at(x+tabs*.5f-2,111);
            const char* name = i ? "Selected" : "All";
            if (hit(name,lo,{tabs*.5f-4,30}) && view.selected_only != bool(i)) {
                view.selected_only = bool(i);
                reset = true;
            }
            const bool active = view.selected_only == bool(i);
            if (active || ImGui::IsItemHovered())
                draw->AddRectFilled(lo,hi,active ? ImGui::GetColorU32(ImVec4(accent.x,accent.y,accent.z,.24f))
                    : IM_COL32(255,255,255,12),8);
            control_draw::centered_label(draw,font,15,lo,hi,active ? IM_COL32_WHITE : workspace_style::text_secondary,name);
        }
        if (hit("##clear_blocks",at(w-34,79),{34,34}) && !selected.empty()) {
            selected.clear();
            changed = reset = true;
        }
        const bool clear_hover = ImGui::IsItemHovered();
        draw->AddRectFilled(at(w-34,79),at(w,113),IM_COL32(238,96,114,clear_hover ? 36 : 16),9);
        control_draw::trash_icon(draw,at(w-17,96),selected.empty() ? workspace_style::text_muted : workspace_style::danger_col);
        if (clear_hover) typography::tooltip("Clear selection",font);

        const auto query = lowercase(view.search);
        const std::unordered_set<std::string_view> keys(selected.begin(),selected.end());
        std::vector<const entry*> filtered;
        filtered.reserve(catalog.size());
        for (const auto& item : catalog)
            if ((!view.selected_only || keys.contains(item.key))
                && (query.empty() || item.searchable.find(query) != std::string::npos)) filtered.push_back(&item);
        constexpr float gap = 6.f;
        ImGui::SetCursorScreenPos(at(0,125));
        ImGui::PushStyleVar(ImGuiStyleVar_WindowPadding,{1,1});
        ImGui::PushStyleVar(ImGuiStyleVar_ItemSpacing,{gap,gap});
        const float grid_height = std::max(62.f,ImGui::GetContentRegionAvail().y);
        const entry* toggle = nullptr;
        if (ImGui::BeginChild("##block_catalog", {w,grid_height}, ImGuiChildFlags_AlwaysUseWindowPadding,
            ImGuiWindowFlags_NoScrollbar | ImGuiWindowFlags_NoScrollWithMouse))
        {
            workspace_style::smooth_scroll(ui_state::get_preferences().reduce_motion,false,reset);
            const float available = ImGui::GetContentRegionAvail().x;
            const int columns = std::max(1, static_cast<int>((available+gap)/52.f));
            const float tile = std::max(1.f,(available-gap*(columns-1))/columns);
            const float pitch = tile+gap;
            const int rows = static_cast<int>((filtered.size()+columns-1)/columns);
            const ImVec2 origin = ImGui::GetCursorScreenPos();
            ImGuiListClipper clipper;
            clipper.Begin(rows,pitch);
            while (clipper.Step()) for (int row=clipper.DisplayStart; row<clipper.DisplayEnd; ++row)
            {
                for (int column=0; column<columns; ++column)
                {
                    const auto index = static_cast<std::size_t>(row*columns+column);
                    if (index >= filtered.size()) break;
                    const auto& item = *filtered[index];
                    const ImVec2 minimum(origin.x+column*pitch,origin.y+row*pitch), maximum(minimum.x+tile,minimum.y+tile);
                    ImGui::SetCursorScreenPos(minimum); ImGui::PushID(item.key.c_str());
                    const bool clicked = ImGui::InvisibleButton("##block",{tile,tile});
                    const bool hovered = ImGui::IsItemHovered();
                    if (clicked) toggle = &item;
                    const bool active = keys.contains(item.key) != clicked;
                    auto* list = ImGui::GetWindowDrawList();
                    list->AddRectFilled(minimum,maximum,ImGui::GetColorU32(active ? ImVec4(accent.x,accent.y,accent.z,.2f)
                        : ImVec4(1,1,1,hovered?.11f:.055f)),10.f);
                    if (active || hovered) list->AddRect(minimum,maximum,ImGui::GetColorU32(active ? accent : ImVec4(1,1,1,.2f)),10.f);
                    const float inset = std::max(5.f,(tile-34.f)*.5f);
                    draw_icon(item.key,list,{minimum.x+inset,minimum.y+inset},{maximum.x-inset,maximum.y-inset});
                    if (active)
                    {
                        const ImVec2 badge(maximum.x-9.f,minimum.y+9.f);
                        list->AddCircleFilled(badge,6.f,ImGui::GetColorU32(accent));
                        list->AddLine({badge.x-2.f,badge.y},{badge.x-.5f,badge.y+1.5f},IM_COL32_WHITE,1.f);
                        list->AddLine({badge.x-.5f,badge.y+1.5f},{badge.x+2.f,badge.y-1.5f},IM_COL32_WHITE,1.f);
                    }
                    if (hovered)
                    {
                        typography::tooltip(item.name.c_str(), font);
                    }
                    ImGui::PopID();
                }
                ImGui::SetCursorScreenPos({origin.x,origin.y+row*pitch});
                ImGui::Dummy({available,tile});
            }
            if (filtered.empty()) ImGui::TextDisabled("%s",catalog.empty() ? "Blocks unavailable" :
                view.selected_only && selected.empty() ? "No blocks selected" : "No matching blocks");
            panel_motion::animate_popup(progress,ImGui::GetWindowPos());
        }
        ImGui::EndChild();
        ImGui::PopStyleVar(2);
        if (toggle) {
            if (keys.contains(toggle->key)) std::erase(selected,toggle->key);
            else selected.push_back(toggle->key);
            changed = true;
        }
        panel_motion::animate_popup(progress,pos);
        ImGui::EndPopup();
        ImGui::PopStyleColor();
        ImGui::PopStyleVar(4);
        return changed;
    }
}
