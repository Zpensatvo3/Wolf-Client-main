#include "themes_page.hpp"
#ifndef NOMINMAX
#define NOMINMAX
#endif
#include "config_page.hpp"
#include "../configs/cloud.hpp"
#include "config_page_model.hpp"
#include "workspace_style.hpp"
#include "../gui/gui.hpp"
#include "../gui/brand_mark.hpp"
#include <cstring>
#include <initializer_list>
#include "../gui/control_draw.hpp"
#include "../gui/popup_controls.hpp"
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
            bool editor_requested=false, cloud_requested=false;
            model::order sorting=model::order::name;
            bool descending=false;
            int page=0, share_profile=0;
            char code[66]{};
            std::string status;
            double until=0, menu_opened=0;
            configs::visibility access=configs::visibility::private_only;
            bool fetch_pool = false;
            int selected = 0, editing = 0, deleting = 0, saving = 0, pending_id = 0;
            model::collection tab = model::collection::local;
            ws::tab_highlight highlight;
            std::unordered_set<int> favourites;
            char name[49]{};
            char description[181]{};
            operation pending = operation::none;
            std::uint64_t started_revision = 0;
            std::string confirm_name;
            model::collection scroll_tab = model::collection::local;
        };

        page_state state;

        ImFont* font(bool bold = false)
        {
            auto* result = bold ? gui::ui_bold_font : gui::ui_font;
            return result ? result : ImGui::GetFont();
        }

        ImU32 accent() { return gui::themes_page::ui_accent(); }
        ImU32 tint(ImU32 color, float opacity) { return ws::with_alpha(color, opacity); }

        void label(ImVec2 at, std::string_view value, float size = 14.f,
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
                typography::tooltip(text, font());
        }

        void wrapped(const char* text, ImU32 color = ws::text_secondary)
        {
            ImGui::PushStyleColor(ImGuiCol_Text, color);
            ImGui::PushTextWrapPos(0.f);
            ImGui::TextUnformatted(text);
            ImGui::PopTextWrapPos();
            ImGui::PopStyleColor();
        }

        enum class icon { load, remove, star, more, share };

        void draw_icon(ImVec2 c, icon glyph, ImU32 color)
        {
            auto* draw = ImGui::GetWindowDrawList();
            const char* symbol = nullptr;
            ImWchar codepoint = 0;
            switch (glyph)
            {
            case icon::load:    symbol = "\xEF\x80\x99"; codepoint = 0xF019; break;
            case icon::remove:  control_draw::trash_icon(draw, c, color); return;
            case icon::star:    symbol = "\xEF\x80\x85"; codepoint = 0xF005; break;
            }
            if (gui::icon_font && gui::icon_font->FindGlyphNoFallback(codepoint))
            {
                gui::control_draw::centered_label(draw, gui::icon_font, 15.f,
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

        float motion(ImGuiID id, bool on)
        {
            auto* storage=ImGui::GetStateStorage();
            const float value=gui::approach(storage->GetFloat(id),on?1.f:0.f,20.f);
            storage->SetFloat(id,value);
            return value;
        }

        bool cloud_button(const char* id,const char* text,ImVec2 size,bool primary=false,bool danger=false,bool enabled=true)
        {
            ImGui::PushID(id);
            ImGui::BeginDisabled(!enabled);
            const auto pos=ImGui::GetCursorScreenPos();
            const bool clicked=ImGui::InvisibleButton("##action",size);
            const bool hovered=ImGui::IsItemHovered();
            if(hovered) ImGui::SetMouseCursor(ImGuiMouseCursor_Hand);
            const float hover=motion(ImGui::GetID("hover"),hovered);
            const float press=motion(ImGui::GetID("press"),ImGui::IsItemActive());
            const float inset=std::round(2*press);
            const ImVec2 lo{pos.x+inset,pos.y+inset}, hi{pos.x+size.x-inset,pos.y+size.y-inset};
            auto* d=ImGui::GetWindowDrawList();
            const ImU32 base = danger ? tint(ws::danger_col,.13f) :
                primary ? tint(accent(),.24f) : IM_COL32(255,255,255,14);
            const float opacity=ImGui::GetStyle().Alpha;
            d->AddRectFilled(lo,hi,tint(base,opacity),11);
            d->AddRectFilled(lo,hi,tint(IM_COL32_WHITE,.08f*hover),11);
            if (primary) d->AddRect(lo,hi,tint(accent(),opacity*(.48f+.25f*hover)),11);
            control_draw::centered_label(d,font(true),15,lo,hi,tint(danger?ws::danger_col:ws::text_primary,opacity),text,{8,4});
            ImGui::EndDisabled();
            ImGui::PopID();
            return clicked;
        }

        bool account_row(const char* id, ImWchar glyph, const char* title, const char* detail,
                         const char* action, bool danger = false)
        {
            const auto pos = ImGui::GetCursorScreenPos();
            const float width = ImGui::GetContentRegionAvail().x;
            const bool compact = width < 380;
            const float inset = compact ? 14.f : 52.f;
            const float button_width = std::max(78.f, font(true)->CalcTextSizeA(14, FLT_MAX, 0, action).x + 24);
            const float wrap = std::max(1.f, width - inset - button_width - 26);
            const float height = std::max(72.f, 47.f + font()->CalcTextSizeA(14, FLT_MAX, wrap, detail).y);
            const bool clicked = ImGui::InvisibleButton(id, {width, height});
            const bool hover = ImGui::IsItemHovered();
            if (hover) ImGui::SetMouseCursor(ImGuiMouseCursor_Hand);
            const float over = motion(ImGui::GetID(id), hover);
            const float opacity = ImGui::GetStyle().Alpha;
            const ImU32 tone = danger ? ws::danger_col : accent();
            const ImU32 primary = tint(ws::text_primary, opacity);
            const ImU32 secondary = tint(ws::text_secondary, opacity);
            auto* draw = ImGui::GetWindowDrawList();
            const ImVec2 end{pos.x+width,pos.y+height};
            draw->AddRectFilled(pos,end,ws::blend_u32(IM_COL32(32,32,38,255),IM_COL32(39,39,46,255),over),13);
            draw->AddRect(pos,end,ws::blend_u32(ws::hairline,tint(tone,.48f),over),13);
            if (!compact && icon_font && icon_font->FindGlyphNoFallback(glyph)) {
                char symbol[5]{};
                ImTextCharToUtf8(symbol, glyph);
                control_draw::centered_label(draw,icon_font,17,{pos.x+12,pos.y},{pos.x+42,end.y},
                    danger ? tint(tone,opacity) : secondary,symbol,{0,0});
            }
            draw->AddText(font(true),16,{pos.x+inset,pos.y+13},primary,title);
            draw->AddText(font(),14,{pos.x+inset,pos.y+35},secondary,detail,nullptr,wrap);
            const float center = pos.y + height*.5f;
            const ImVec2 lo{end.x-button_width-12,center-16}, hi{end.x-12,center+16};
            draw->AddRectFilled(lo,hi,tint(tone,(danger?.12f:.20f)+over*.12f),9);
            control_draw::centered_label(draw,font(true),14,lo,hi,danger?tint(tone,opacity):primary,action,{6,2});
            return clicked;
        }

        int normalize_code(ImGuiInputTextCallbackData* data)
        {
            auto& c=data->EventChar;
            if(c==' ' || c=='\t' || c=='\n' || c=='\r') return 1;
            if(c>='A' && c<='F') c+='a'-'A';
            return 0;
        }

        template<size_t N>
        bool cloud_code(const char* id, const char* label, const char* hint, char (&code)[N])
        {
            constexpr int length = static_cast<int>(N) - 2;
            const auto start = ImGui::GetCursorScreenPos();
            const float width = ImGui::GetContentRegionAvail().x;
            ImGui::Dummy({width, 16.f});
            auto* draw = ImGui::GetWindowDrawList();
            draw->AddText(font(true), 14.f, start, ws::text_primary, label);

            // Fit the entire masked value, including the extra byte used to detect oversized codes.
            const float unit = font()->CalcTextSizeA(1.f, FLT_MAX, 0.f, "*").x;
            const float fs = std::clamp((width - 30.f) / ((length + 1) * unit), 9.f, 15.f);
            typography::scoped_font input_font(font(), fs);
            ImGui::PushStyleVar(ImGuiStyleVar_FramePadding, {12.f, (44.f - fs) * .5f});
            ImGui::PushStyleColor(ImGuiCol_FrameBg, IM_COL32(9, 9, 12, 210));
            ImGui::SetNextItemWidth(width);
            const bool enter = ImGui::InputTextWithHint(id, hint, code, N,
                ImGuiInputTextFlags_Password | ImGuiInputTextFlags_NoHorizontalScroll |
                ImGuiInputTextFlags_EnterReturnsTrue | ImGuiInputTextFlags_CallbackCharFilter,normalize_code);
            const float focus=motion(ImGui::GetID(id),ImGui::IsItemActive());
            draw->AddRect(ImGui::GetItemRectMin(),ImGui::GetItemRectMax(),
                ws::blend_u32(IM_COL32(255,255,255,18),accent(),focus),11.f);
            ImGui::PopStyleColor();
            ImGui::PopStyleVar();

            const int count = static_cast<int>(std::strlen(code));
            char counter[24]{};
            std::snprintf(counter, sizeof counter, "%d / %d", count, length);
            const float cw = font()->CalcTextSizeA(13.f, FLT_MAX, 0.f, counter).x;
            draw->AddText(font(), 13.f, {start.x + width - cw, start.y + 1.f},
                count > length ? ws::danger_col : count == length ? ws::text_primary : ws::text_muted, counter);
            return enter;
        }

        void track(operation op, const configs::snapshot& library, int id = 0)
        {
            state.pending = op;
            state.pending_id = id;
            state.started_revision = library.revision;
        }

        void clear_editor()
        {
            state.access=configs::visibility::private_only;
            state.editing = 0;
            state.name[0] = state.description[0] = '\0';
        }

        void open_editor(const configs::public_config& entry)
        {
            state.editor_requested=true;
            state.editing = entry.id;
            state.access=configs::visibility::private_only;
            model::copy_utf8(state.name, entry.name);
            model::copy_utf8(state.description, entry.description);
        }

        void publish(const configs::snapshot& library, int id, const std::string& name, const std::string& description,
            configs::visibility access=configs::visibility::private_only)
        {
            const auto author = friends::local_player_name();
            if (author.empty() || model::trim(name).empty()) return;
            track(operation::publish, library, id);
            configs::publish(id, model::trim(name), model::trim(description), author,
                modules::export_public_config(), modules::enabled_module_count(),access);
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


        void check(ImVec2 p)
        {
            auto* d=ImGui::GetWindowDrawList();
            d->AddLine({p.x-5,p.y},{p.x-2,p.y+3},ws::text_primary,1.4f);
            d->AddLine({p.x-2,p.y+3},{p.x+5,p.y-4},ws::text_primary,1.4f);
        }

        bool choice(const char* name,bool selected,bool enabled=true)
        {
            const auto p=ImGui::GetCursorScreenPos();
            const float w=ImGui::GetContentRegionAvail().x;
            ImGui::BeginDisabled(!enabled);
            const bool hit=ImGui::InvisibleButton(name,{w,26});
            auto* d=ImGui::GetWindowDrawList();
            if(ImGui::IsItemHovered()) d->AddRectFilled(p,{p.x+w,p.y+26},IM_COL32(255,255,255,15),7);
            if(selected) check({p.x+16,p.y+13});
            label({p.x+32,p.y+5},name,14,!enabled?ws::text_muted:selected?ws::text_primary:ws::text_secondary);
            if(!enabled) tooltip("This collection does not provide this data.");
            ImGui::EndDisabled();
            return hit;
        }

        void caption(const char* text,bool heading=false)
        {
            auto p=ImGui::GetCursorScreenPos();
            label({p.x,p.y+4},text,16,heading?ws::text_primary:ws::text_secondary,heading);
            ImGui::Dummy({1,heading?36.f:28.f});
        }

        void group(int rows)
        {
            auto p=ImGui::GetCursorScreenPos();
            ImGui::GetWindowDrawList()->AddRectFilled(p,{p.x+ImGui::GetContentRegionAvail().x,p.y+rows*26+12},
                IM_COL32(0,0,0,48),11);
            ImGui::Dummy({1,6});
        }

        // Toolbar artwork uses a common 16 px grid and a rounded outline.
        void tool_icon(ImDrawList* d,int index,ImVec2 center,ImU32 color)
        {
            const float x=std::round(center.x), y=std::round(center.y);
            auto at=[&](float a,float b){return ImVec2{x+a,y+b};};
            constexpr float stroke=1.35f;
            auto line=[&](float a,float b,float c,float e){
                d->AddLine(at(a,b),at(c,e),color,stroke);
            };
            auto path=[&](std::initializer_list<ImVec2> points,bool closed=false){
                for(auto point:points) d->PathLineTo(at(point.x,point.y));
                d->PathStroke(color,closed?ImDrawFlags_Closed:0,stroke);
            };
            switch(index){
            case 0: // Brush
                d->PathLineTo(at(-7,1));
                d->PathBezierCubicCurveTo(at(-4,2),at(-4,-1),at(-3,-2),6);
                d->PathLineTo(at(5,3));
                d->PathBezierCubicCurveTo(at(3,10),at(-6,7),at(-7,1),12);
                d->PathStroke(color,0,stroke);
                path({{-3,-2},{-1.5f,-4},{6.5f,1},{5,3}});
                d->PathLineTo(at(1,-2.5f));
                d->PathLineTo(at(3.5f,-7));
                d->PathBezierCubicCurveTo(at(5,-9),at(8,-7),at(6.5f,-5),8);
                d->PathLineTo(at(4,-.5f));
                d->PathStroke(color,0,stroke);
                break;
            case 1: // Filter
                path({{-6,-6},{6,-6},{7,-5},{2,0},{2,7},{-2,5},{-2,0},{-7,-5}},true);
                break;
            case 2:
                line(-3,-5,-3,5);
                path({{-5.5f,2.5f},{-3,5},{-.5f,2.5f}});
                line(3,5,3,-5);
                path({{.5f,-2.5f},{3,-5},{5.5f,-2.5f}});
                break;
            case 3:
                for(auto p:{ImVec2(-7,-7),ImVec2(1,-7),ImVec2(-7,1)})
                    d->AddRect(at(p.x,p.y),at(p.x+5.5f,p.y+5.5f),color,1,0,1.2f);
                line(1,4,7,4);
                line(4,1,4,7);
                break;
            case 4:
                for(float sign:{-1.f,1.f}){
                    auto link=[&](float a,float b){return at(sign*a,sign*b);};
                    d->PathLineTo(link(0,-4));
                    d->PathLineTo(link(2.5f,-6.5f));
                    d->PathBezierCubicCurveTo(link(5.5f,-9.5f),link(9.5f,-5.5f),link(6.5f,-2.5f),10);
                    d->PathLineTo(link(4,0));
                    d->PathStroke(color,0,1.6f);
                }
                line(-3,3,3,-3);
                break;
            case 5:
                for(float sign:{-1.f,1.f}){
                    float start=sign>0?3.32f:.18f;
                    d->PathArcTo({x,y},6,start,start+2.22f,14);
                    d->PathStroke(color,0,1.2f);
                    path({{sign*5,-sign*7},{sign*5,-sign*4},{sign*2,-sign*4}});
                }
                break;
            }
        }

        void popup(int kind,ImVec2 anchor,const configs::snapshot& library)
        {
            const char* names[]={"","Sort Options","Sort Order","Create Config","Import Config"};
            const char* title=kind==3 && state.editing?"Edit Config":names[kind];
            if(!ImGui::IsPopupOpen(names[kind])) return;
            const auto& v=*ImGui::GetMainViewport();
            const float w=kind==3?224.f:208.f;
            anchor.x=std::max(v.WorkPos.x+6,std::min(anchor.x,v.WorkPos.x+v.WorkSize.x-w-6));
            const float h=kind==3?376.f:kind==1?240.f:166.f;
            anchor.y=std::max(v.WorkPos.y+6,std::min(anchor.y,v.WorkPos.y+v.WorkSize.y-h-6));
            const float elapsed=float(ImGui::GetTime()-state.menu_opened);
            const float remaining=ui_state::get_preferences().reduce_motion?0.f:std::clamp(1.f-elapsed/.17f,0.f,1.f);
            const float offset=remaining*remaining*remaining;
            anchor.y=std::max(v.WorkPos.y+6,anchor.y-std::round(11*offset));
            ImGui::SetNextWindowPos(anchor);
            ImGui::SetNextWindowSize({w,std::min(h,v.WorkSize.y-12)});
            ImGui::PushStyleVar(ImGuiStyleVar_WindowPadding,{16,12});
            ImGui::PushStyleVar(ImGuiStyleVar_ItemSpacing,{0,0});
            ImGui::PushStyleVar(ImGuiStyleVar_PopupRounding,16);
            ImGui::PushStyleVar(ImGuiStyleVar_PopupBorderSize,0);
            ImGui::PushStyleVar(ImGuiStyleVar_FrameBorderSize,0);
            ImGui::PushStyleColor(ImGuiCol_PopupBg,IM_COL32(17,17,20,245));
            ImGui::PushStyleColor(ImGuiCol_FrameBg,IM_COL32(0,0,0,55));
            if(ImGui::BeginPopup(names[kind],ImGuiWindowFlags_NoScrollbar)){
                caption(title,true);
                if(kind<=2){
                    caption("Sort");
                    group(kind==1?5:2);
                    if(kind==1){
                        bool pool=state.tab==model::collection::community;
                        auto option=[&](const char* text,model::order sort,bool enabled){
                            if(choice(text,enabled && state.sorting==sort,enabled)){
                                state.sorting=sort;
                                ImGui::CloseCurrentPopup();
                            }
                        };
                        option("Name",model::order::name,true);
                        choice("Reviews",false,false);
                        option("Downloads",model::order::popular,!pool && std::any_of(library.entries.begin(),library.entries.end(),
                            [](const auto& e){return e.downloads>0;}));
                        option("Creation Date",model::order::created,!pool);
                        option("Last Update Date",model::order::newest,!pool);
                    } else {
                        if(choice("Ascending",!state.descending)){state.descending=false;ImGui::CloseCurrentPopup();}
                        if(choice("Descending",state.descending)){state.descending=true;ImGui::CloseCurrentPopup();}
                    }
                } else {
                    bool create=kind==3;
                    caption(create?"Name":"Code");
                    if(ImGui::IsWindowAppearing()) ImGui::SetKeyboardFocusHere();
                    ImGui::SetNextItemWidth(-1);
                    bool enter=false;
                    if(create){
                        ImGui::InputTextWithHint("##name","Enter name",state.name,sizeof state.name);
                        ImGui::Dummy({1,14});
                        caption("Description");
                        ImGui::SetNextItemWidth(-1);
                        ImGui::InputTextWithHint("##desc","Enter description",state.description,sizeof state.description);
                        ImGui::Dummy({1,14});
                        caption("Visibility");
                        group(3);
                        using access=configs::visibility;
                        if(choice("Public",state.access==access::listed)) state.access=access::listed;
                        if(choice("Private",state.access==access::private_only)) state.access=access::private_only;
                        if(choice("Unlisted",state.access==access::unlisted)) state.access=access::unlisted;
                        ImGui::Dummy({1,6});
                    } else {
                        enter=ImGui::InputTextWithHint("##code","Enter code",state.code,sizeof state.code,ImGuiInputTextFlags_EnterReturnsTrue);
                    }
                    ImGui::Dummy({1,10});
                    const auto code=model::trim(state.code);
                    const bool ready=!library.busy && state.pending==operation::none && (create?
                        !model::trim(state.name).empty() && !friends::local_player_name().empty():code.size()==32);
                    ImGui::BeginDisabled(!ready);
                    auto p=ImGui::GetCursorScreenPos();
                    float width=ImGui::GetContentRegionAvail().x;
                    const bool hit=ImGui::InvisibleButton("##confirm",{width,32});
                    label({p.x,p.y+7},create?(state.editing?"Save changes":"Create"):"Confirm",16,
                        !ready?ws::text_muted:ImGui::IsItemHovered()?ws::text_primary:ws::text_secondary);
                    check({p.x+width-9,p.y+16});
                    tooltip(create?"Save current settings. Public configs are listed for everyone.":"Enter a 32-character share code.");
                    if(ready && (hit||enter)){
                        if(create) publish(library,state.editing,state.name,state.description,state.access);
                        else {configs::cloud::request(configs::cloud::action::import_code,code);state.code[0]=0;}
                        ImGui::CloseCurrentPopup();
                    }
                    ImGui::EndDisabled();
                }
                // Fade the popup background, custom artwork and standard controls together.
                if(offset>0){
                    auto& vertices=ImGui::GetWindowDrawList()->VtxBuffer;
                    for(auto& vertex:vertices){
                        const auto a=(vertex.col&IM_COL32_A_MASK)>>IM_COL32_A_SHIFT;
                        vertex.col=(vertex.col&~IM_COL32_A_MASK)|(ImU32(a*(1.f-offset))<<IM_COL32_A_SHIFT);
                    }
                }
                ImGui::EndPopup();
            }
            ImGui::PopStyleColor(2);
            ImGui::PopStyleVar(5);
        }

        std::string short_date(const std::string& stamp)
        {
            if(stamp.size()<10 || stamp[4]!='-' || stamp[7]!='-') return model::date(stamp);
            const int m=(stamp[5]-'0')*10+stamp[6]-'0';
            if(m<1 || m>12) return model::date(stamp);
            const char* months[]={"Jan","Feb","Mar","Apr","May","Jun","Jul","Aug","Sep","Oct","Nov","Dec"};
            return std::string(months[m-1])+" "+stamp.substr(stamp[8]=='0'?9:8,stamp[8]=='0'?1:2)+", "+stamp.substr(0,4);
        }

        void thumbnail(ImVec2 p,unsigned seed)
        {
            auto* d=ImGui::GetWindowDrawList();
            d->AddRectFilled(p,{p.x+52,p.y+52},IM_COL32(137,142,150,255),10);
            const float sun=p.x+12+seed%28;
            d->AddRectFilled({sun-3,p.y+9},{sun+3,p.y+15},IM_COL32(227,228,231,255));
            for(int layer=0;layer<2;++layer){
                for(int i=0;i<13;++i){
                    float x=p.x+i*4.f;
                    float y=p.y+22+layer*9+3*std::round(2*std::sin(i*.55f+layer*3+seed%17));
                    d->AddRectFilled({x,y},{x+4,p.y+41},layer?IM_COL32(52,56,63,255):IM_COL32(90,96,105,255));
                }
            }
            d->AddRectFilled({p.x,p.y+40},{p.x+52,p.y+52},IM_COL32(37,40,46,255),10,ImDrawFlags_RoundCornersBottom);
        }

        bool config_action(const char* title, ImWchar glyph, bool warning = false)
        {
            const auto at = ImGui::GetCursorScreenPos();
            const float width = ImGui::GetContentRegionAvail().x;
            constexpr float height = 38.f;
            ImGui::PushID(title);
            const bool clicked = ImGui::Selectable("##action", false,
                ImGuiSelectableFlags_NoPadWithHalfSpacing, {width, height});
            const bool hover = ImGui::IsItemHovered();
            const bool focused = hover || (ImGui::GetIO().NavVisible && ImGui::IsItemFocused());
            if (hover) ImGui::SetMouseCursor(ImGuiMouseCursor_Hand);
            auto* draw = ImGui::GetWindowDrawList();
            const auto tone = warning ? ws::danger_col : accent();
            if (focused)
                draw->AddRectFilled(at, {at.x+width, at.y+height}, tint(tone, .16f), 9);
            const bool has_icon = icon_font && icon_font->FindGlyphNoFallback(glyph);
            if (has_icon) {
                char symbol[5]{};
                ImTextCharToUtf8(symbol, glyph);
                control_draw::centered_label(draw, icon_font, 15, {at.x+10,at.y},
                    {at.x+30,at.y+height}, focused ? tone : ws::text_secondary, symbol, {0,0});
            }
            const float inset = has_icon ? 41.f : 12.f;
            label({at.x+inset,at.y+10}, title, 16, warning ? ws::danger_col : ws::text_primary,
                false, width-inset-10);
            if (hover && font()->CalcTextSizeA(16, FLT_MAX, 0, title).x > width-inset-10)
                typography::tooltip(title, font());
            ImGui::PopID();
            return clicked;
        }

        void more_options(const configs::public_config& entry)
        {
            using task = configs::cloud::action;
            if (!ImGui::IsPopupOpen("##more")) return;
            popup_controls::style style;
            const auto available = ImGui::GetMainViewport()->WorkSize;
            ImGui::SetNextWindowSize({std::min(306.f, available.x-12), 0});
            ImGui::SetNextWindowSizeConstraints({0,0}, {available.x-12,available.y-12});
            if (ImGui::BeginPopup("##more")) {
                if (config_action("Edit config", 0xf304)) open_editor(entry);
                if (config_action("Update from current settings", 0xf0c7)) {
                    state.saving = entry.id;
                    state.confirm_name = entry.name;
                }
                ImGui::Separator();
                if (config_action("Generate unlisted code", 0xf0c1))
                    configs::cloud::request(task::share, {}, entry.id);
                if (config_action("Stop sharing", 0xf127, true))
                    configs::cloud::request(task::revoke, {}, entry.id);
                ImGui::Separator();
                if (config_action("Cloud account", 0xf0c2)) {
                    state.share_profile = entry.id;
                    state.cloud_requested = true;
                }
                ImGui::EndPopup();
            }
        }

        void card(ImVec2 p,float width,const configs::snapshot& library,const configs::public_config* entry,
                  const configs::cloud::listing* listing)
        {
            using task=configs::cloud::action;
            const auto& name=entry?entry->name:listing->name;
            const auto& description=entry?entry->description:listing->description;
            if(entry) ImGui::PushID(entry->id); else ImGui::PushID(listing->code.c_str());
            auto* d=ImGui::GetWindowDrawList();
            d->AddRectFilled(p,{p.x+width,p.y+72},IM_COL32(24,24,28,221),13);
            thumbnail({p.x+10,p.y+10},ImGui::GetID("image"));
            const float x=p.x+76;
            ImGui::SetCursorScreenPos(p);
            if(ImGui::InvisibleButton("##title",{width,42}) && entry && entry->mine) open_editor(*entry);
            if(!description.empty()) tooltip(description.c_str());
            label({x,p.y+8},name,14,entry && state.selected==entry->id?accent():ws::text_primary,true,width-84);
            label({x,p.y+24},entry?short_date(entry->created_at):"Public",14,ws::text_muted,false,width-84);
            int col=0;
            auto button=[&](const char* hint,icon type,bool active=false){
                ImVec2 at{x-6+col++*std::min(28.f,(width-74)/5),p.y+42};
                ImGui::SetCursorScreenPos(at);
                bool pressed=ImGui::InvisibleButton(hint,{24,24});
                bool hover=ImGui::IsItemHovered();
                ImU32 color=active?accent():hover?(type==icon::remove?ws::danger_col:ws::text_primary):ws::text_secondary;
                if(hover) ImGui::SetMouseCursor(ImGuiMouseCursor_Hand);
                if (hover)
                    d->AddRectFilled(at, {at.x+24,at.y+24}, type==icon::remove ?
                        tint(ws::danger_col,.15f) : IM_COL32(255,255,255,20), 7);
                if(type==icon::more){
                    for(int i=-1;i<=1;i++) d->AddCircleFilled({at.x+12+i*5,at.y+12},1.65f,color);
                } else if(type==icon::share){
                    for(float dy:{-5.f,5.f}){
                        d->AddLine({at.x+7,at.y+12},{at.x+17,at.y+12+dy},color,1.3f);
                        d->AddCircleFilled({at.x+17,at.y+12+dy},2.4f,color);
                    }
                    d->AddCircleFilled({at.x+7,at.y+12},2.4f,color);
                } else draw_icon({at.x+12,at.y+12},type,color);
                tooltip(hint);
                return pressed;
            };
            if(entry){
                int id=entry->id;
                bool fav=state.favourites.contains(id);
                if(button(fav?"Remove favourite":"Add to session favourites",icon::star,fav)){
                    if(fav) state.favourites.erase(id); else state.favourites.insert(id);
                }
                if(entry->mine){
                    if(button("More options",icon::more)) ImGui::OpenPopup("##more");
                    more_options(*entry);
                }
                if(button("Load config",icon::load)){track(operation::load,library,id);configs::load(id);}
                if(entry->mine){
                    if(button("Publish to Public Configs and replace previous link",icon::share))
                        configs::cloud::request(task::publish,{},id);
                    if(button("Delete config",icon::remove)){state.deleting=id;state.confirm_name=name;}
                }
            } else {
                if(button("Import a copy",icon::load)) configs::cloud::request(task::import_code,listing->code);
                if(button("Copy share code",icon::share)) ImGui::SetClipboardText(listing->code.c_str());
            }
            ImGui::PopID();
        }
        void cloud_icon(ImVec2 center, ImU32 color, float size)
        {
            auto* draw = ImGui::GetWindowDrawList();
            if (icon_font && icon_font->FindGlyphNoFallback(0xf0c2))
                control_draw::centered_label(draw, icon_font, size, {center.x-16,center.y-16},
                    {center.x+16,center.y+16}, color, "\xEF\x83\x82", {0,0});
            else
                brand_mark::draw_monogram(draw,center,size,color,ws::text_primary);
        }

        void render_library_panel(const configs::snapshot& library, const configs::cloud::view& sync, float width, float height)
        {
            const ImVec2 pos = ImGui::GetCursorScreenPos();
            const float inner_w=width, inner_h=height;
            ImGui::PushStyleColor(ImGuiCol_ChildBg, IM_COL32(0, 0, 0, 0));
            if (ImGui::BeginChild("##profile_library", {inner_w, inner_h}, ImGuiChildFlags_None,
                ImGuiWindowFlags_NoScrollbar | ImGuiWindowFlags_NoScrollWithMouse))
            {
                const ImVec2 top = ImGui::GetCursorScreenPos();
                const bool stacked=inner_w<720;
                const float bar_h=stacked?98.f:60.f;
                auto* d=ImGui::GetWindowDrawList();
                d->AddRectFilled(top,{top.x+inner_w,top.y+bar_h},IM_COL32(24,24,28,220),14);
                const char* tabs[]={"My Configs","Favourite Configs","Public Configs"};
                const char* short_tabs[]={"Mine","Favourites","Public"};
                const float step=std::min(50.f,(inner_w-16)/7);
                const float available=inner_w-20-(stacked?0:step*7+6);
                auto* face=font(true);
                auto measure=[&](const char* text){return std::ceil(face->CalcTextSizeA(15,FLT_MAX,0,text).x)+16;};
                const auto* labels=measure(tabs[0])+measure(tabs[1])+measure(tabs[2])>available ? short_tabs : tabs;
                const float total_width=measure(labels[0])+measure(labels[1])+measure(labels[2]);
                const float scale=std::min(1.f,available/total_width);
                const ImVec2 strip{top.x+10,top.y+(stacked?8.f:14.f)};
                float edges[4]{};
                int hovered=-1;
                for(int i=0;i<3;++i){
                    const float tab_width=measure(labels[i])*scale;
                    edges[i+1]=edges[i]+tab_width;
                    ImGui::SetCursorScreenPos({strip.x+edges[i],strip.y-2});
                    if(ImGui::InvisibleButton(labels[i],{tab_width,36})){
                        state.tab=static_cast<model::collection>(i);
                        state.fetch_pool=i==2;
                        if(i==2) state.sorting=model::order::name;
                    }
                    if(ImGui::IsItemHovered()){
                        hovered=i;
                        ImGui::SetMouseCursor(ImGuiMouseCursor_Hand);
                    }
                }
                d->AddRectFilled(strip,{strip.x+edges[3],strip.y+32},IM_COL32(6,6,9,218),9);
                const int active=static_cast<int>(state.tab);
                state.highlight.draw({strip.x,strip.y+2},edges[active]+2,edges[active+1]-2,
                    ui_state::get_preferences().reduce_motion);
                for(int i=0;i<3;++i)
                    control_draw::centered_label(d,face,15,{strip.x+edges[i],strip.y},
                        {strip.x+edges[i+1],strip.y+32},active==i || hovered==i?ws::text_primary:ws::text_muted,
                        labels[i],{3,1});
                const ImVec2 cloud_pos{top.x+inner_w-10-step*7,top.y+(stacked?48:10)};
                ImGui::SetCursorScreenPos(cloud_pos);
                if (ImGui::InvisibleButton("##cloud_account", {step,40})) state.cloud_requested=true;
                const bool cloud_hover = ImGui::IsItemHovered();
                if (cloud_hover) ImGui::SetMouseCursor(ImGuiMouseCursor_Hand);
                cloud_icon({cloud_pos.x+step*.5f,cloud_pos.y+20},cloud_hover?accent():ws::text_secondary,17);
                tooltip("OneStep Cloud");
                auto action=[&](int i,const char* hint){
                    ImVec2 pos{top.x+inner_w-10-step*(6-i),top.y+(stacked?48:10)};
                    ImGui::SetCursorScreenPos(pos);
                    bool clicked=ImGui::InvisibleButton(hint,{step,40});
                    const bool hover=ImGui::IsItemHovered();
                    if(hover) ImGui::SetMouseCursor(ImGuiMouseCursor_Hand);
                    tool_icon(d,i,{pos.x+step*.5f,pos.y+20},ImGui::GetColorU32(
                        hover?IM_COL32_WHITE:IM_COL32(255,255,255,173)));
                    tooltip(hint);
                    return clicked;
                };

                if(action(0,"Reset sorting")){
                    state.sorting=model::order::name;state.descending=false;
                }
                const char* menu[]={"","Sort Options","Sort Order","Create Config","Import Config"};
                for(int i=1;i<=4;++i){
                    if(action(i,i==4?"Import Config (right-click for Cloud account)":menu[i])){
                        if(i==3) clear_editor();
                        if(i==4) state.code[0]=0;
                        state.menu_opened=ImGui::GetTime();
                        ImGui::OpenPopup(menu[i]);
                    }
                    if(i==4 && ImGui::IsItemClicked(ImGuiMouseButton_Right)) state.cloud_requested=true;
                    if(i==3 && state.editor_requested){
                        state.editor_requested=false;
                        state.menu_opened=ImGui::GetTime();
                        ImGui::OpenPopup(menu[i]);
                    }
                    popup(i,{top.x+inner_w-16-step*(5.5f-i),top.y+(stacked?65:27)},library);
                }
                bool pool=state.tab==model::collection::community;
                bool busy=library.busy || state.pending!=operation::none;
                ImGui::BeginDisabled(busy);
                if(action(5,"Refresh configs")){
                    if(pool) state.fetch_pool=true;
                    else configs::refresh();
                }
                ImGui::EndDisabled();
                if(pool && state.fetch_pool && !busy){
                    configs::cloud::request(configs::cloud::action::browse);
                    state.fetch_pool=false;
                }
                ImGui::SetCursorScreenPos({top.x,top.y+bar_h+20});
                if(!sync.share_code.empty()){
                    if(console_button("copy","Copy share code",{148,30})) {
                        ImGui::SetClipboardText(sync.share_code.c_str());
                        gui::push_workspace_toast("Share code copied",true);
                    }
                }
                if(busy) ImGui::TextDisabled("Syncing...");
                else if(!sync.status.empty() && sync.status!=state.status){
                    state.status=sync.status;
                    state.until=ImGui::GetTime()+5;
                }
                if(!busy && ImGui::GetTime()<state.until && !state.status.empty())
                    ImGui::TextWrapped("%s",state.status.c_str());
                ImGui::BeginDisabled(busy);
                if(pool && (sync.page || sync.more)){
                    ImGui::BeginDisabled(sync.page==0);
                    if(console_button("prev","Previous",{86,30})) configs::cloud::request(configs::cloud::action::browse,{},sync.page-1);
                    ImGui::EndDisabled();
                    ImGui::SameLine();
                    ImGui::BeginDisabled(!sync.more);
                    if(console_button("next","Next",{72,30})) configs::cloud::request(configs::cloud::action::browse,{},sync.page+1);
                    ImGui::EndDisabled();
                    ImGui::SameLine();
                    ImGui::TextDisabled("Page %d",sync.page+1);
                }
                if(ImGui::BeginChild("##rows",{inner_w,std::max(1.f,ImGui::GetContentRegionAvail().y)},ImGuiChildFlags_None,
                    ImGuiWindowFlags_NoScrollbar|ImGuiWindowFlags_NoScrollWithMouse)){
                    bool reset=state.scroll_tab!=state.tab || state.page!=sync.page;
                    state.scroll_tab=state.tab;state.page=sync.page;
                    ws::smooth_scroll(gui::ui_state::get_preferences().reduce_motion,false,reset);
                    const int columns=std::clamp(int((inner_w+10)/212),1,3);
                    const float cell=(inner_w+10)/columns-10;
                    const auto start=ImGui::GetCursorScreenPos();
                    int count=0;
                    auto next=[&](){
                        const int i=count++;
                        return ImVec2(start.x+(i%columns)*(cell+10),start.y+(i/columns)*82);
                    };
                    if(pool){
                        std::vector<const configs::cloud::listing*> items;
                        for(const auto& item:sync.community)
                            items.push_back(&item);
                        std::stable_sort(items.begin(),items.end(),[](auto* a,auto* b){
                            return model::fold(a->name)<model::fold(b->name);
                        });
                        if(state.descending) std::reverse(items.begin(),items.end());
                        for(auto* item:items) card(next(),cell,library,nullptr,item);
                    } else {
                        auto entries=model::filter(library,state.tab,"",state.favourites,state.sorting,
                            state.sorting==model::order::name?state.descending:!state.descending);
                        for(auto* entry:entries) card(next(),cell,library,entry,nullptr);
                    }
                    total=count;
                    ImGui::SetCursorScreenPos(start);
                    if(count) ImGui::Dummy({inner_w,((count+columns-1)/columns)*82.f-10});
                }
                ImGui::EndChild();
                ImGui::EndDisabled();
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
        if(!sync.signed_in || account_open) total=static_cast<int>(library.entries.size());
        if(state.cloud_requested){
            state.cloud_requested=false;
            account_open=true;
            sharing=confirming=false;
        }
        if (!sync.signed_in || account_open) {
            const auto space = ImGui::GetContentRegionAvail();
            const int view=sync.signed_in?(sharing?3:2):(creating?1:0);
            static int last_view=-1, last_frame=-1;
            static float shown=0, card_height=0;
            const int frame=ImGui::GetFrameCount();
            const bool entering=last_frame!=frame-1;
            if(entering || last_view!=view) shown=0;
            last_view=view;
            last_frame=frame;
            shown=gui::approach(shown,1.f,18.f);
            const float width=std::min(space.x, sync.signed_in?540.f:468.f);
            const bool backup = sync.signed_in && sync.needs_backup && !backed_up;
            const float desired = !sync.signed_in ? (creating ? 248.f : 320.f) :
                backup ? 260.f : sharing ? 540.f : 424.f;
            card_height=entering?desired:gui::approach(card_height,desired,21.f);
            const float height=std::min(space.y,std::round(card_height));
            const auto pos=ImGui::GetCursorScreenPos();
            const float padding=width<340?14.f:24.f;
            const float offset=std::min((1-shown)*16,(space.y-height)*.5f);
            ImGui::SetCursorScreenPos({std::floor(pos.x+(space.x-width)*.5f),std::floor(pos.y+(space.y-height)*.5f+offset)});
            ImGui::PushStyleVar(ImGuiStyleVar_WindowPadding, {padding,padding});
            ImGui::PushStyleVar(ImGuiStyleVar_ChildRounding, 20.f);
            ImGui::PushStyleVar(ImGuiStyleVar_ItemSpacing, {8,10});
            ImGui::PushStyleVar(ImGuiStyleVar_FrameBorderSize,0.f);
            ImGui::PushStyleVar(ImGuiStyleVar_FrameRounding,11.f);
            ImGui::PushStyleColor(ImGuiCol_ChildBg, IM_COL32(20,20,25,247));
            if (ImGui::BeginChild("cloud_panel",{width,height},ImGuiChildFlags_AlwaysUseWindowPadding,
                ImGuiWindowFlags_NoScrollbar|ImGuiWindowFlags_NoScrollWithMouse)) {
                ws::smooth_scroll(gui::ui_state::get_preferences().reduce_motion,false,shown<.5f);
                const float w = std::max(1.f, ImGui::GetContentRegionAvail().x);
                const ImVec2 full(w,40), half(std::max(1.f,(w-8)/2),40);
                typography::scoped_font cloud_font(font(),15.f);
                const auto copy = [&](const std::string& value) {
                    if (value.empty()) return;
                    ImGui::SetClipboardText(value.c_str());
                    copied_until = ImGui::GetTime()+2;
                };
                const auto head = ImGui::GetCursorScreenPos();
                auto* draw = ImGui::GetWindowDrawList();
                const bool can_close = sync.signed_in && !backup;
                const float wrap = std::max(1.f,w-56-(can_close?36.f:0.f));
                draw->AddRectFilled(head,{head.x+44,head.y+44},tint(accent(),.16f),14);
                cloud_icon({head.x+22,head.y+22},ws::blend_u32(accent(),IM_COL32_WHITE,.34f),22);
                const char* subtitle = !sync.signed_in ? (creating ? "Create an account" : "Profiles, friends and keybinds") :
                    backup ? "Save your recovery code" : sync.busy ? "Syncing..." : "Signed in";
                draw->AddText(font(true),20,{head.x+56,head.y},ws::text_primary,"OneStep Cloud");
                draw->AddText(font(),14,{head.x+56,head.y+25},ws::text_secondary,subtitle,nullptr,wrap);
                if (can_close) {
                    ImGui::SetCursorScreenPos({head.x+w-32,head.y+5});
                    if (ImGui::InvisibleButton("##back_to_profiles",{32,32})) {
                        account_open=false;
                        confirming=false;
                    }
                    control_draw::close_button_icon({head.x+w-16,head.y+21});
                    tooltip("Back to profiles");
                    ImGui::SetCursorScreenPos(head);
                }
                ImGui::Dummy({w,std::max(51.f,28+font()->CalcTextSizeA(14,FLT_MAX,wrap,subtitle).y)});
                ImGui::BeginDisabled(sync.busy);
                if (!sync.signed_in) {
                    if (!creating) {
                        const bool enter=cloud_code("##private","Recovery code","Paste your 64-character code",recovery);
                        const auto n=std::strlen(recovery);
                        const bool invalid=std::strspn(recovery,"0123456789abcdef")!=n;
                        const bool valid=n==64 && !invalid;
                        const char* message=invalid?"Use only digits and letters A to F.":
                            n>64?"Code too long. Enter exactly 64 characters.":
                            n>0 && n<64?"Enter all 64 characters.":
                            !n && !sync.busy && !sync.status.empty()?sync.status.c_str():
                            "Your session ends when you close Minecraft.";
                        const ImU32 tone=invalid || n>64?ws::danger_col:ws::text_secondary;
                        draw->AddText(font(),14,ImGui::GetCursorScreenPos(),tone,message,nullptr,w);
                        ImGui::Dummy({w,std::max(22.f,font()->CalcTextSizeA(14,FLT_MAX,w,message).y)});
                        if(cloud_button("login",sync.busy?"Signing in...":"Sign in",full,true,false,valid)
                            || (enter && valid && !sync.busy)){
                            cloud::request(task::restore,recovery);
                            std::fill_n(recovery,sizeof recovery,0);
                        }
                        if(cloud_button("new","Create account",full)){
                            std::fill_n(recovery,sizeof recovery,0);
                            creating=true;
                        }
                    } else {
                        ImGui::TextWrapped("A new account starts empty. Save its recovery code to sign in again. Your existing profiles stay on your original account.");
                        if(!sync.busy && !sync.status.empty()) ImGui::TextWrapped("%s",sync.status.c_str());
                        const bool stack=w<290;
                        if(cloud_button("cancel","Back to sign in",stack?full:half)) creating=false;
                        if(!stack) ImGui::SameLine();
                        if(cloud_button("create",sync.busy?"Creating...":"Create account",stack?full:half,true))
                            cloud::request(task::create);
                    }
                } else {
                    if (!backup) {
                        if (ws::tab("Account",font(true),half.x,!sharing,accent()) && sharing) {
                            sharing=false;
                            copied_until=0;
                        }
                        ImGui::SameLine();
                        if (ws::tab("Sharing",font(true),half.x,sharing,accent()) && !sharing) {
                            sharing=true;
                            confirming=false;
                            copied_until=0;
                        }
                    }
                    if (!sharing || backup) {
                        if (account_row("##recovery",0xf084,"Recovery code",
                            "Keep this private. Anyone with the code can access your account.",
                            ImGui::GetTime()<copied_until ? "Copied" : "Copy"))
                            copy(cloud::recovery_code());
                        if (backup) {
                            ImGui::Checkbox("I saved my recovery code", &backed_up);
                        } else {
                            if (account_row("##sync",0xf021,"Sync data",
                                "Profiles, friends and shortcuts sync automatically every 30 seconds.", "Sync now"))
                                cloud::request(task::sync);
                            if (confirming) {
                                wrapped("You will need your recovery code to sign in again.",ws::text_primary);
                                if (cloud_button("cancel_logout","Cancel",half)) confirming=false;
                                ImGui::SameLine();
                                if (cloud_button("confirm_logout","Sign out",half,false,true)) {
                                    confirming=false;
                                    cloud::request(task::sign_out);
                                }
                            } else if (account_row("##logout",0xf2f5,"This session",
                                "Sign out on this device. Your profiles stay in the cloud.", "Sign out",true))
                                confirming=true;
                        }
                    } else {
                        auto profile=std::find_if(library.entries.begin(),library.entries.end(),
                            [](const auto& entry){return entry.id==state.share_profile;});
                        if (!library.entries.empty()) {
                            wrapped("Share a profile",ws::text_primary);
                            ImGui::SetNextItemWidth(w);
                            {
                                popup_controls::style popup_style;
                                if (ImGui::BeginCombo("##share_profile",profile==library.entries.end() ?
                                    "Select a saved profile" : profile->name.c_str())) {
                                    for (const auto& entry : library.entries) {
                                        ImGui::PushID(entry.id);
                                        if (popup_controls::choice("##profile",entry.name.c_str(),
                                            state.share_profile==entry.id,font(),themes_page::ui_accent().Value))
                                            state.share_profile=entry.id;
                                        ImGui::PopID();
                                    }
                                    ImGui::EndCombo();
                                }
                            }
                            if (profile!=library.entries.end() && profile->id==state.share_profile) {
                                wrapped("A code works for anyone who has it. Publishing lists the profile in Public Configs.");
                                if (cloud_button("share","Code only",half,true)) cloud::request(task::share,{},profile->id);
                                ImGui::SameLine();
                                if (cloud_button("publish_community","Publish",half)) cloud::request(task::publish,{},profile->id);
                                if (cloud_button("revoke","Stop sharing",full,false,true)) cloud::request(task::revoke,{},profile->id);
                            }
                        } else wrapped("Save a config to share it here.");
                        if (!sync.share_code.empty() && cloud_button("public",ImGui::GetTime()<copied_until ?
                            "Copied" : "Copy last share code",full)) copy(sync.share_code);
                        ImGui::Separator();
                        const bool enter=cloud_code("##invite","Import a profile","Paste a 32-character share code",invite);
                        const bool valid=std::strlen(invite)==32 && std::strspn(invite,"0123456789abcdef")==32;
                        if (cloud_button("import","Import a copy",full,true,false,valid) || (enter && valid && !sync.busy)) {
                            cloud::request(task::import_code,invite);
                            std::fill_n(invite,sizeof invite,0);
                        }
                    }
                    if (!sync.status.empty() && !sync.busy) wrapped(sync.status.c_str());
                }
                ImGui::EndDisabled();
            }
            ImGui::EndChild();
            ImGui::PopStyleColor(6);
            ImGui::PopStyleVar(10);
            ImGui::PopID();
            return;
        }
        const ImVec2 avail = ImGui::GetContentRegionAvail();
        render_library_panel(library,sync,avail.x,avail.y);
        render_confirmation(library);
        ImGui::PopStyleColor(5);
        ImGui::PopStyleVar(5);
        ImGui::PopID();
    }
}
