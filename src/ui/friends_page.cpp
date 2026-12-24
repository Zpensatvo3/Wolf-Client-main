#include "themes_page.hpp"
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
            ws::tab_highlight highlight;
            char name[64]{};
            char search[64]{};
            int scroll_mode = 0;
            std::string scroll_search;
        };

        page_state state;

        ImFont* font(bool bold = false)
        {
            auto* result = bold ? gui::ui_bold_font : gui::ui_font;
            return result ? result : ImGui::GetFont();
        }

        ImU32 accent() { return gui::themes_page::ui_accent(); }
        ImU32 tint(ImU32 color, float opacity = 1.f) { return ws::with_alpha(color, opacity); }

        void label(ImVec2 at, const char* text, float size = 14.f, ImU32 color = ws::text_secondary,
            bool bold = false, float width = FLT_MAX)
        {
            const ImVec4 clip(at.x, at.y, at.x + width, at.y + size + 4.f);
            ImGui::GetWindowDrawList()->AddText(font(bold), size, at, color, text ? text : "", nullptr, 0.f, &clip);
        }

        void hint(const char* text)
        {
            if (text && *text && ImGui::IsItemHovered(ImGuiHoveredFlags_AllowWhenDisabled))
                typography::tooltip(text, ui_font);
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

        constexpr ImU32 surface=IM_COL32(6,6,9,218);
        constexpr ImU32 quiet=IM_COL32(171,172,184,255);

        bool button(const char* text,ImVec2 size,bool danger=false,bool primary=false)
        {
            const auto p=ImGui::GetCursorScreenPos();
            const bool clicked=ImGui::InvisibleButton(text,size);
            const bool hover=ImGui::IsItemHovered();
            if(hover) ImGui::SetMouseCursor(ImGuiMouseCursor_Hand);
            auto* storage=ImGui::GetStateStorage();
            const auto id=ImGui::GetID(text);
            const float over=gui::approach(storage->GetFloat(id),hover?1.f:0.f,22);
            storage->SetFloat(id,over);
            auto* draw=ImGui::GetWindowDrawList();
            const auto tone=danger?ws::danger_col:accent();
            const ImVec2 end{p.x+size.x,p.y+size.y};
            const float opacity=ImGui::GetStyle().Alpha;
            const auto bg=primary?tint(tone,.24f):IM_COL32(255,255,255,9);
            draw->AddRectFilled(p,end,tint(ws::blend_u32(bg,tone,over*(primary ? .14f : .24f)),opacity),7);
            control_draw::centered_label(draw,font(true),14,p,end,
                tint(danger?ws::danger_col:ws::text_primary,opacity),text,{4,2});
            return clicked;
        }

        constexpr float row_height = 38.f;

        void player(const std::string& name, bool added, bool local, float width)
        {
            ImGui::PushID(name.c_str());
            const auto p = ImGui::GetCursorScreenPos();
            const ImVec2 end{p.x+width,p.y+row_height};
            auto* draw = ImGui::GetWindowDrawList();
            const bool hover = ImGui::IsWindowHovered() && ImGui::IsMouseHoveringRect(p,end);
            if (hover) draw->AddRectFilled({p.x+5,p.y},{end.x-5,end.y},IM_COL32(255,255,255,10),7);
            const float status_x = p.x+width*.55f;
            const bool status_column = width >= 400;
            const float name_width = (status_column ? status_x : end.x-92) - p.x-26;
            label({p.x+14,p.y+11},name.c_str(),15,ws::text_primary,false,name_width);
            if (hover && font()->CalcTextSizeA(15,FLT_MAX,0,name.c_str()).x > name_width)
                typography::tooltip(name.c_str(),font());
            if (status_column || local)
                label({status_column ? status_x : end.x-66,p.y+12},local?"You":added?"Friend":"Player",14,quiet);
            if (!local) {
                ImGui::SetCursorScreenPos({end.x-84,p.y+6});
                if (button(added?"Remove":"Add",{72,26},added)) {
                    if (added) friends::remove(name);
                    else friends::add(name);
                }
            }
            ImGui::SetCursorScreenPos(p);
            ImGui::Dummy({width,row_height});
            ImGui::PopID();
        }

        void directory(const std::vector<std::string>& saved,const std::vector<friends::server_player>& players)
        {
            const auto p=ImGui::GetCursorScreenPos();
            const auto space=ImGui::GetContentRegionAvail();
            const float w=space.x;
            const bool compact = w < 440;
            const float bar = compact ? 82.f : 44.f;
            auto* d = ImGui::GetWindowDrawList();
            const float tab_w = std::min(100.f, w*.5f);
            d->AddRectFilled(p,{p.x+2*tab_w,p.y+32},surface,9);
            int hovered = -1;
            for (int i=0; i<2; ++i) {
                ImGui::SetCursorScreenPos({p.x+i*tab_w+2,p.y+2});
                if (ImGui::InvisibleButton(i?"##server":"##saved",{tab_w-4,28})) state.mode=i;
                if (ImGui::IsItemHovered()) {
                    hovered = i;
                    ImGui::SetMouseCursor(ImGuiMouseCursor_Hand);
                }
            }
            state.highlight.draw({p.x,p.y+2},state.mode*tab_w+2,(state.mode+1)*tab_w-2,
                ui_state::get_preferences().reduce_motion);
            for (int i=0; i<2; ++i) {
                const ImVec2 lo{p.x+i*tab_w+2,p.y+2}, hi{lo.x+tab_w-4,lo.y+28};
                const auto title = std::string(i?"Server  ":"Saved  ")+std::to_string(i?players.size():saved.size());
                control_draw::centered_label(d,font(true),14,lo,hi,state.mode==i || hovered==i?ws::text_primary:quiet,title.c_str(),{3,1});
            }
            const float filter = compact ? w : std::min(240.f,w-212);
            ImGui::SetCursorScreenPos({p.x+w-filter,p.y+(compact?39:0)});
            if (focus_search) ImGui::SetKeyboardFocusHere();
            focus_search=false;
            ImGui::SetNextItemWidth(filter);
            ImGui::InputTextWithHint("##filter",state.mode?"Search server players":"Search friends",
                state.search,IM_ARRAYSIZE(state.search));

            const float y=p.y+bar;
            const float add_h=compact?78.f:44.f;
            const float field=std::max(40.f,std::min(236.f,w-(compact?70:272)));
            ImGui::SetCursorScreenPos({p.x,y});
            ImGui::SetNextItemWidth(field);
            const bool enter=ImGui::InputTextWithHint("##name","Player name",state.name,
                IM_ARRAYSIZE(state.name),ImGuiInputTextFlags_EnterReturnsTrue);
            const auto name=trimmed(state.name);
            ImGui::SetCursorScreenPos({p.x+field+8,y});
            ImGui::BeginDisabled(name.empty());
            const bool add=button("Add",{62,31},false,true);
            ImGui::EndDisabled();
            if((enter || add) && !name.empty()){
                friends::add(name);
                state.name[0]=0;
            }
            auto* manager=modules::find_module_by_id("friends_manager");
            bool enabled=manager && manager->enabled.load();
            ImGui::SetCursorScreenPos({p.x+(compact?0:w-195),y+(compact?36:-2)});
            if(ImGui::BeginChild("##middle",{compact?w:195.f,36},ImGuiChildFlags_None,
                ImGuiWindowFlags_NoScrollbar|ImGuiWindowFlags_NoScrollWithMouse)){
                ImGui::BeginDisabled(!manager);
                if(gui::option_toggle("Middle-click add",&enabled,false) && manager) manager->toggle_enabled();
                hint("Press the mouse wheel while aiming at a player to add or remove them.");
                ImGui::EndDisabled();
            }
            ImGui::EndChild();
            const auto status=friends::status_message();
            const float table_y=y+add_h;
            const float list_y=table_y+37;
            const float list_h=std::max(42.f,space.y-(list_y-p.y)-(status.empty()?6:30));
            d->AddRectFilled({p.x,table_y},{p.x+w,list_y+list_h+5},surface,13);
            label({p.x+14,table_y+11},"Player",14,quiet,true);
            if (w>=400) label({p.x+w*.55f,table_y+11},"Status",14,quiet,true);
            label({p.x+w-69,table_y+11},"Action",14,quiet,true);
            d->AddLine({p.x+12,list_y-1},{p.x+w-12,list_y-1},ws::hairline);
            ImGui::SetCursorScreenPos({p.x,list_y});
            if(ImGui::BeginChild("##directory",{w,list_h},ImGuiChildFlags_None,
                ImGuiWindowFlags_NoScrollbar|ImGuiWindowFlags_NoScrollWithMouse)){
                const bool reset=state.scroll_mode!=state.mode || state.scroll_search!=state.search;
                state.scroll_mode=state.mode;
                state.scroll_search=state.search;
                ws::smooth_scroll(ui_state::get_preferences().reduce_motion,false,reset);
                const auto origin=ImGui::GetCursorScreenPos();
                int count=0;
                auto show=[&](const std::string& value,bool added,bool local){
                    if(state.search[0] && !matches(value,state.search)) return;
                    if (ImGui::IsRectVisible({w,row_height})) player(value,added,local,w);
                    else ImGui::Dummy({w,row_height});
                    ++count;
                };
                if(state.mode) for(const auto& entry:players) show(entry.name,entry.friend_added,entry.local);
                else for(const auto& value:saved) show(value,true,false);
                if(!count){
                    const char* message=state.search[0]?"No matching players":
                        state.mode?"Join a server to see players":"No saved friends yet";
                    const ImVec2 end{origin.x+w,origin.y+std::min(list_h,72.f)};
                    control_draw::centered_label(ImGui::GetWindowDrawList(),font(),15,origin,end,quiet,message,{12,4});
                    ImGui::Dummy({w,end.y-origin.y});
                }
            }
            ImGui::EndChild();
            if(!status.empty()){
                ImGui::SetCursorScreenPos({p.x,list_y+list_h+10});
                label(ImGui::GetCursorScreenPos(),status.c_str(),13,quiet,false,w);
                ImGui::Dummy({w,16});
            }
        }
    }

    void render(bool embedded)
    {
        typography::scoped_font workspace_font(font(),15);
        if(!embedded) gui::page_header("Friends","Saved friends and server players");
        ImGui::PushID("friends_workspace");
        ImGui::PushStyleVar(ImGuiStyleVar_FramePadding,{10,8});
        ImGui::PushStyleVar(ImGuiStyleVar_FrameRounding,8);
        ImGui::PushStyleVar(ImGuiStyleVar_FrameBorderSize,0);
        ImGui::PushStyleVar(ImGuiStyleVar_WindowPadding,{0,0});
        ImGui::PushStyleVar(ImGuiStyleVar_ItemSpacing,{0,0});
        ImGui::PushStyleColor(ImGuiCol_FrameBg,IM_COL32(6,6,9,225));
        ImGui::PushStyleColor(ImGuiCol_ChildBg,IM_COL32(0,0,0,0));
        ImGui::PushStyleColor(ImGuiCol_CheckMark,accent());
        if(!configs::cloud::snapshot().signed_in){
            state={};
            focus_search=false;
            const auto space=ImGui::GetContentRegionAvail();
            const auto origin=ImGui::GetCursorScreenPos();
            const float width=std::min(space.x,326.f);
            const ImVec2 p{origin.x+(space.x-width)*.5f,origin.y+std::max(0.f,(space.y-126)*.5f)};
            auto* d=ImGui::GetWindowDrawList();
            d->AddRectFilled(p,{p.x+width,p.y+126},surface,14);
            label({p.x+16,p.y+14},"Friends",17,ws::text_primary,true,width-32);
            d->AddText(font(),14,{p.x+16,p.y+41},quiet,"Sign in to OneStep Cloud to manage friends.",nullptr,width-32);
            ImGui::SetCursorScreenPos({p.x+16,p.y+80});
            if(embedded){
                if(button("Open Configs",{124,30},false,true)) open_configs=true;
            }else ImGui::TextDisabled("Sign in under Configs");
        }else directory(friends::friend_names_snapshot(),friends::server_players_snapshot());
        ImGui::PopStyleColor(3);
        ImGui::PopStyleVar(5);
        ImGui::PopID();
    }
}
