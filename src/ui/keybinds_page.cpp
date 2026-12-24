#ifndef NOMINMAX
#define NOMINMAX
#endif
#include "keybinds_page.hpp"
#include "panel_motion.hpp"
#include "../gui/control_draw.hpp"
#include "keybinds_model.hpp"
#include <imgui/imgui_internal.h>
#include "../gui/gui.hpp"
#include "../gui/ui_state.hpp"
#include "../gui/widgets.hpp"
#include <cmath>
#include <cstdio>

namespace gui::keybinds_page
{
namespace
{
    using modules::hotkey;
    using modules::hotkey_mode;
    constexpr ImU32 white = IM_COL32(247,247,250,255), text = IM_COL32(206,206,212,255);
    constexpr ImU32 red = IM_COL32(255,76,79,255), dim = IM_COL32(159,159,168,255);
    constexpr const char* modes[] = {"Toggle","Hold","Set"};
    struct editor_state {
        modules::module* target = nullptr;
        int slot = 0, frame = -1;
        bool editing = false;
        hotkey draft{};
        double start = 0;
        char search[80]{};
        std::string hint;
    } state;
    ImU32 accent = IM_COL32(156,82,255,255);

    std::string title(const char* value) {
        std::string s(value);
        bool next = true;
        for (char& c : s) {
            if (next) c = char(std::toupper(static_cast<unsigned char>(c)));
            next = c == ' ';
        }
        return s;
    }
    std::string label(int code) { return code ? platform::keys::label(code) : "Unbound"; }
    void print(ImVec2 pos, float width, const std::string& s, ImU32 color=text, bool bold=false, float align=0, float size=16) {
        auto* font = bold ? ui_bold_font : ui_font;
        if (!font) font = ImGui::GetFont();
        const auto extent = font->CalcTextSizeA(size,FLT_MAX,0,s.c_str());
        auto* d = ImGui::GetWindowDrawList();
        d->PushClipRect({pos.x,pos.y-14},{pos.x+width,pos.y+14},true);
        d->AddText(font,size,{std::floor(pos.x+std::max(0.f,width-extent.x)*align),std::floor(pos.y-extent.y*.5f)},color,s.c_str());
        d->PopClipRect();
    }
    void glyph(ImVec2 center, ImWchar code, ImU32 color) {
        auto* d=ImGui::GetWindowDrawList();
        if (code == 0xf2ed) control_draw::trash_icon(d, center, color);
        else if (icon_font && icon_font->FindGlyphNoFallback(code)) {
            char buf[5]{}; ImTextCharToUtf8(buf,code);
            auto sz=icon_font->CalcTextSizeA(14,FLT_MAX,0,buf);
            d->AddText(icon_font,14,{center.x-sz.x*.5f,center.y-sz.y*.5f},color,buf);
        } else d->AddCircle(center,4,color);
    }
    bool button(const char* id, ImVec2 p, float w, float h, bool selected=false) {
        ImGui::SetCursorScreenPos(p);
        bool click=ImGui::InvisibleButton(id,{std::max(1.f,w),h});
        bool over=ImGui::IsItemHovered();
        if(over) ImGui::SetMouseCursor(ImGuiMouseCursor_Hand);
        auto* storage=ImGui::GetStateStorage();
        auto key=ImGui::GetID(id);
        float t=approach(storage->GetFloat(key),over || selected ? 1.f : 0.f,24.f);
        if(t!=storage->GetFloat(key)) storage->SetFloat(key,t);
        if(t>.01f) ImGui::GetWindowDrawList()->AddRectFilled(p,{p.x+w,p.y+h},IM_COL32(255,255,255,int(23*t)),9);
        return click;
    }
    void stop() {
        if (capturing_hotkey) reset_last_pressed_key();
        capturing_hotkey=false;
        state.hint.clear();
    }
    void begin(modules::module* m,int index) {
        state.target=m;state.slot=index;state.hint.clear();
        reset_last_pressed_key();
        state.frame=ImGui::GetFrameCount();capturing_hotkey=true;
    }
    void erase(modules::module* m,int index) {
        auto keys=m->bindings();
        for(int j=index;j+1<int(keys.size());++j) keys[j]=keys[j+1];
        keys.back()={};
        m->set_bindings(keys);
        state.draft={};
        stop();
    }
    bool capture(modules::module* m,int index) {
        if(!capturing_hotkey || state.target!=m || state.slot!=index) return false;
        state.frame=ImGui::GetFrameCount();
        const int key=get_last_pressed_key();
        if(!key) return true;
        reset_last_pressed_key();
        if(key==VK_ESCAPE) { stop();return false; }
        if(!platform::keys::binding_allowed(key) || key==menu_key) {
            state.hint="Reserved";return true;
        }
        auto keys=m->bindings();
        for(int i=0;i<int(keys.size());++i)
            if(i!=index && keys[i].code==key) {state.hint="Already used";return true;}
        if(!keys[index].code) keys[index]=state.draft;
        keys[index].code=key;
        m->set_bindings(keys);
        stop();
        return false;
    }
    void save(modules::module* m,int index,hotkey k) {
        if(!k.code) {state.target=m;state.slot=index;state.draft=k;return;}
        auto keys=m->bindings();
        keys[index]=k;
        m->set_bindings(keys);
    }
    int choice_panel(const char* id, ImVec2 lo, ImVec2 hi, const char* const* names,
                     int count, int current, bool open)
    {
        auto* storage = ImGui::GetStateStorage();
        ImGui::PushID(id);
        const auto key = ImGui::GetID("##opened");
        ImGui::PopID();
        if (open) {
            storage->SetFloat(key, float(ImGui::GetTime()));
            ImGui::OpenPopup(id);
        }
        if (!ImGui::IsPopupOpen(id)) return -1;
        const float progress = panel_motion::opening_progress(storage->GetFloat(key));
        const auto pos = panel_motion::beside(lo, hi, 152, 16.f + 34.f * count, progress);
        ImGui::PushStyleVar(ImGuiStyleVar_WindowPadding, {8,8});
        ImGui::PushStyleVar(ImGuiStyleVar_PopupRounding, 14.f);
        ImGui::PushStyleVar(ImGuiStyleVar_PopupBorderSize, 1.f);
        ImGui::PushStyleColor(ImGuiCol_PopupBg, IM_COL32(11,11,14,255));
        ImGui::PushStyleColor(ImGuiCol_Border, IM_COL32(255,255,255,25));
        int result = -1;
        if (ImGui::BeginPopup(id, ImGuiWindowFlags_NoMove | ImGuiWindowFlags_NoScrollbar)) {
            const auto p = ImGui::GetCursorScreenPos();
            auto* draw = ImGui::GetWindowDrawList();
            for (int i = 0; i < count; ++i) {
                const float y = p.y + 34.f * i;
                if (button(names[i], {p.x,y}, 136,34, i == current)) {
                    result = i;
                    ImGui::CloseCurrentPopup();
                }
                if (i == current) {
                    const ImVec2 tick[]{{p.x+10,y+17},{p.x+14,y+21},{p.x+21,y+13}};
                    draw->AddPolyline(tick,3,white,0,1.6f);
                }
                print({p.x+32,y+17},100,names[i],i == current ? white : text,false,0,15);
            }
            panel_motion::animate_popup(progress,pos);
            ImGui::EndPopup();
        }
        ImGui::PopStyleColor(2);
        ImGui::PopStyleVar(3);
        return result;
    }
    bool choice(const char* id,ImVec2 p,float w,float h,const char* const* names,int count,int& current) {
        const bool open = button(id,p,w,h);
        print({p.x+5,p.y+h*.5f},w-22,names[current]);
        const float x=p.x+w-12,y=p.y+h*.5f;
        auto* d=ImGui::GetWindowDrawList();
        d->AddLine({x-4,y-2},{x,y+2},dim,1.4f);
        d->AddLine({x,y+2},{x+4,y-2},dim,1.4f);
        const int picked = choice_panel(id,p,{p.x+w,p.y+h},names,count,current,open);
        if (picked < 0 || picked == current) return false;
        current = picked;
        return true;
    }
    std::string capture_text() {
        if(!state.hint.empty()) return state.hint;
        return "Press a key";
    }
    void table(modules::module* only, ImVec2 pos, float width,float height) {
        const float space=std::max(100.f,width-44);
        const float col[]={0,.28f,.47f,.65f,.84f,1};
        const char* headers[]={"Feature","Key","Mode","Visibility","New Value"};
        auto* d=ImGui::GetWindowDrawList();
        d->AddRectFilled(pos,{pos.x+width,pos.y+height},IM_COL32(6,6,9,148),16);
        for(int i=0;i<5;++i) print({pos.x+space*col[i],pos.y+30},space*(col[i+1]-col[i]),headers[i],white,true,.5f,width<640?13.f:16.f);
        ImGui::SetCursorScreenPos({pos.x,pos.y+51});
        ImGui::PushStyleVar(ImGuiStyleVar_WindowPadding,{0,0});
        ImGui::PushStyleVar(ImGuiStyleVar_ItemSpacing,{0,0});
        if(ImGui::BeginChild("##hotkey_rows",{width,height-54},false,ImGuiWindowFlags_NoScrollbar)) {
            int rows=0;
            auto row=[&](modules::module* m,int index) {
                ImGui::PushID(m);ImGui::PushID(index);
                auto p=ImGui::GetCursorScreenPos();
                ImGui::Dummy({width,42});
                const bool active=capture(m,index);
                auto k=m->bindings()[index];
                const float y=p.y+19;
                const auto x=[&](int i){return p.x+space*col[i];};
                const auto w=[&](int i){return space*(col[i+1]-col[i]);};
                print({x(0)+4,y},w(0)-8,title(m->get_name()),text,false,.5f,15);
                if(button("key",{x(1),p.y+2},w(1),34,active)) {state.draft=k;begin(m,index);}
                print({x(1),y},w(1),active?capture_text():label(k.code),active?accent:text,false,.5f,15);
                int mode=int(k.mode),visible=k.visible?0:1,value=k.value?0:1;
                const char* vis[]={"Visible","Hidden"};
                const char* values[]={"On","Off"};
                ImGui::BeginDisabled(!k.code);
                if(choice("mode",{x(2),p.y+2},w(2)-4,34,modes,3,mode)) {k.mode=hotkey_mode(mode);save(m,index,k);}
                if(choice("vis",{x(3),p.y+2},w(3)-4,34,vis,2,visible)) {k.visible=!visible;save(m,index,k);}
                if(k.mode==hotkey_mode::set && choice("value",{x(4),p.y+2},w(4),34,values,2,value)) {k.value=!value;save(m,index,k);}
                ImGui::EndDisabled();
                if(k.code) {
                    if(button("trash",{x(5)+4,p.y+2},34,34)) erase(m,index);
                    glyph({x(5)+21,y},0xf2ed,ImGui::IsItemHovered()?red:dim);
                }
                ImGui::SetCursorScreenPos(p);ImGui::Dummy({width,42});
                ImGui::PopID();ImGui::PopID();++rows;
            };
            auto draw_module=[&](modules::module* m) {
                const auto keys=m->bindings();
                for(int i=0;i<int(keys.size());++i) if(keys[i].code) row(m,i);
            };
            if(only) draw_module(only);
            else for(auto* m:keybinds_model::filtered(state.search,"")) draw_module(m);
            if(!rows) ImGui::TextDisabled("%s", !only && state.search[0] ? "No matches" : "No hotkeys assigned");
        }
        ImGui::EndChild();
        ImGui::PopStyleVar(2);
    }

    void modal(modules::module* m,const ImGuiViewport& view) {
        if(!ImGui::IsPopupOpen("All Hotkeys"))return;
        int n=0;
        for(auto k:m->bindings())if(k.code)++n;
        float width=std::min(1080.f,view.WorkSize.x-24);
        float height=std::min(view.WorkSize.y-12,258.f+42*std::max(0,n-1));
        ImGui::SetNextWindowPos(view.GetWorkCenter(),ImGuiCond_Always,{.5f,.5f});
        ImGui::SetNextWindowSize({width,height});
        ImGui::PushStyleVar(ImGuiStyleVar_WindowRounding,22);
        ImGui::PushStyleColor(ImGuiCol_PopupBg,IM_COL32(16,16,20,245));
        ImGui::PushStyleColor(ImGuiCol_ModalWindowDimBg,IM_COL32(0,0,0,30));
        if(ImGui::BeginPopupModal("All Hotkeys",nullptr,ImGuiWindowFlags_NoDecoration|ImGuiWindowFlags_NoMove)) {
            auto p=ImGui::GetWindowPos();
            print({p.x,p.y+27},width,"All Hotkeys",white,true,.5f,18);
            if(button("close",{p.x+width-46,p.y+9},34,34) ||
               (!capturing_hotkey && ImGui::IsKeyPressed(ImGuiKey_Escape,false))) {stop();ImGui::CloseCurrentPopup();}
            control_draw::close_button_icon({p.x+width-29,p.y+26});
            print({p.x+38,p.y+69},width-76,std::string(keybinds_model::category(*m))+"   >   "+title(m->get_name()),dim,false,0,15);
            if(height>145) table(m,{p.x+23,p.y+84},width-46,std::max(56.f,height-132));
            ImGui::EndPopup();
        }
        ImGui::PopStyleColor(2);
        ImGui::PopStyleVar();
    }
}

void menu(modules::module* m, ImVec2 anchor, bool open, ImU32 color) {
    if(open) {
        stop();state.editing=false;state.slot=0;state.draft={};state.start=ImGui::GetTime();
        ImGui::OpenPopup("##bindings");
    }
    if(!ImGui::IsPopupOpen("##bindings"))return;
    accent=color;
    const auto& v=*ImGui::GetMainViewport();
    const float width=std::min(264.f,v.WorkSize.x-16);
    const float height=std::min(192.f,v.WorkSize.y-16);
    const float pitch=(height-16.f)/4.f;
    const float row=pitch-4.f;
    const float x=std::clamp(anchor.x-34,v.WorkPos.x+8,v.WorkPos.x+v.WorkSize.x-width-8);
    const float bottom=v.WorkPos.y+v.WorkSize.y-height-8;
    const float offset=ui_state::get_preferences().reduce_motion?0.f:8.f*std::pow(std::max(0.f,1.f-float(ImGui::GetTime()-state.start)/.16f),3.f);
    const float y=std::clamp((anchor.y>bottom?anchor.y-height-38:anchor.y)-offset,v.WorkPos.y+8,bottom);
    ImGui::SetNextWindowPos({x,y});
    ImGui::SetNextWindowSize({width,height});
    ImGui::PushStyleVar(ImGuiStyleVar_PopupRounding,16);
    ImGui::PushStyleVar(ImGuiStyleVar_PopupBorderSize,0);
    ImGui::PushStyleVar(ImGuiStyleVar_WindowPadding,{8,8});
    ImGui::PushStyleColor(ImGuiCol_PopupBg,IM_COL32(16,16,20,250));
    if(ImGui::BeginPopup("##bindings",ImGuiWindowFlags_NoScrollbar|ImGuiWindowFlags_NoScrollWithMouse)) {
        auto* d=ImGui::GetWindowDrawList();
        auto pos=ImGui::GetWindowPos();
        const float left=pos.x+8,right=pos.x+width-8;
        auto cy=[&](int i){return pos.y+8+pitch*(i+.5f);};
        auto action=[&](int i,const std::string& name,ImWchar code,bool active=false,bool disabled=false) {
            ImGui::PushID(i);
            const bool hit=!disabled && button("##action",{left,cy(i)-row*.5f},width-16,row,active);
            auto tint=disabled?dim:i==3?red:text;
            glyph({left+20,cy(i)},code,tint);
            print({left+42,cy(i)},width-78,name,tint);
            ImGui::PopID();
            return hit;
        };
        auto keys=m->bindings();
        if(!state.editing) {
            const auto& first=keys.front();
            int next=0;
            while(next<int(keys.size()) && keys[next].code)++next;
            const bool edit=action(0,std::string(modes[int(first.mode)])+" \""+label(first.code)+"\"",0xf11c);
            print({right-25,cy(0)},24,">",dim,false,.5f);
            if(action(1,"All Hotkeys",0xf03a)) ImGui::OpenPopup("All Hotkeys");
            const bool add=action(2,"New Hotkey",0xf055,false,next==int(keys.size()));
            if(next==int(keys.size()))print({right-46,cy(2)},36,"4/4",dim,false,1,13);
            if(action(3,"Reset",0xf0e2)) {m->set_bindings({});ImGui::CloseCurrentPopup();}
            if(edit || add) {
                state.slot=add?next:0;
                state.editing=true;state.draft={};
                state.target=m;
            }
            modal(m,v);
        } else {
            const int i=state.slot;
            const bool listening=capture(m,i);
            auto k=m->bindings()[i];
            if(!k.code)k=state.draft;
            if(action(0,"Key",0xf11c,listening)) begin(m,i);
            auto key=listening?capture_text():label(k.code);
            const float pill=std::min(width-88.f,(ui_font?ui_font:ImGui::GetFont())->CalcTextSizeA(15,FLT_MAX,0,key.c_str()).x+18);
            d->AddRectFilled({right-10-pill,cy(0)-12},{right-10,cy(0)+12},listening?accent:IM_COL32(255,255,255,21),7);
            print({right-10-pill,cy(0)},pill,key,white,false,.5f,15);
            // Keep the value beside Mode so Delete always owns its full row.
            const char* options[]={"Toggle","Hold","Set On","Set Off"};
            const int mode=k.mode==hotkey_mode::set ? (k.value?2:3) : int(k.mode);
            const bool open_mode = action(1,"Mode",0xf1de);
            const bool expanded = open_mode || ImGui::IsPopupOpen("##mode");
            d->AddRectFilled({right-99,cy(1)-13},{right-10,cy(1)+13},IM_COL32(255,255,255,21),7);
            print({right-97,cy(1)},64,options[mode],white,false,.5f,15);
            const float dy = expanded ? -2.f : 2.f;
            d->AddLine({right-28,cy(1)-dy},{right-24,cy(1)+dy},dim,1.5f);
            d->AddLine({right-24,cy(1)+dy},{right-20,cy(1)-dy},dim,1.5f);
            const int picked = choice_panel("##mode",{pos.x,cy(1)-25},{pos.x+width,cy(1)+25},options,4,mode,open_mode);
            if (picked >= 0) {
                k.mode = picked < 2 ? hotkey_mode(picked) : hotkey_mode::set;
                k.value = picked != 3;
                save(m,i,k);
            }
            if(action(2,"Visible",0xf06e)) {k.visible=!k.visible;save(m,i,k);}
            auto* storage=ImGui::GetStateStorage();
            auto id=ImGui::GetID("##visibility");
            float t=approach(storage->GetFloat(id,float(k.visible)),float(k.visible),22);
            storage->SetFloat(id,t);
            d->AddRectFilled({right-41,cy(2)-8},{right-10,cy(2)+8},t>.5f?accent:IM_COL32(60,60,66,255),8);
            d->AddCircleFilled({right-33+15*t,cy(2)},6.5f,white,24);
            if(action(3,"Delete",0xf2ed)) {erase(m,i);ImGui::CloseCurrentPopup();}
        }
        ImGui::EndPopup();
    }
    ImGui::PopStyleColor();
    ImGui::PopStyleVar(3);
}

void render() {
    const auto pos=ImGui::GetCursorScreenPos(), size=ImGui::GetContentRegionAvail();
    if(size.x<120 || size.y<120)return;
    const float sw=std::min(240.f,size.x*.45f);
    print({pos.x+16,pos.y+22},size.x-sw-22,"All Hotkeys",white,true,0,18);
    ImGui::SetCursorScreenPos({pos.x+size.x-sw,pos.y+6});
    ImGui::SetNextItemWidth(sw);
    ImGui::InputTextWithHint("##module_search","Search features",state.search,sizeof(state.search));
    table(nullptr,{pos.x,pos.y+50},size.x,size.y-50);
}
void finish_frame() {
    if(capturing_hotkey && state.frame < ImGui::GetFrameCount())stop();
}
void reset() { stop();state={}; }
}
