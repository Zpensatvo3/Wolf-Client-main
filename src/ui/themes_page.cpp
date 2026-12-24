#ifndef NOMINMAX
#define NOMINMAX
#endif
#include "themes_page.hpp"
#include "panel_motion.hpp"
#include "../gui/control_draw.hpp"
#include "../gui/ui_typography.hpp"
#include "../gui/gui.hpp"
#include "../gui/ui_state.hpp"
#include <algorithm>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <cstring>

namespace gui::themes_page
{
using panel_motion::opening_progress;
using panel_motion::animate_popup;
using panel_motion::place;
namespace
{
    constexpr ImU32 light=IM_COL32(244,244,246,255), dim=IM_COL32(197,197,201,255);
    struct picker_state {
        ImVec4 original{};
        float h=0,s=0,v=0,a=1;
        bool rgb=false;
        double opened=0;
        char hex[9]{};
        std::array<ImU32,9> samples{
            IM_COL32_BLACK,IM_COL32(0,74,255,255),IM_COL32(0,255,75,255),
            IM_COL32(255,254,0,255),IM_COL32(255,0,0,255),IM_COL32(123,205,255,255),
            IM_COL32(151,70,255,255),IM_COL32(83,87,212,255),IM_COL32(255,46,91,255)};
        void read(ImVec4 f){
            ImGui::ColorConvertRGBtoHSV(f.x,f.y,f.z,h,s,v);
            a=f.w;
        }
        ImVec4 value() const {return ImColor::HSV(h,s,v,a).Value;}
    } picker;

    void label(ImVec2 p,const char* name,float size=16,bool bold=false,ImU32 color=dim)
    {
        auto* f=bold?ui_bold_font:ui_font;
        ImGui::GetWindowDrawList()->AddText(f?f:ImGui::GetFont(),size,p,color,name);
    }

    bool hit(const char* id,ImVec2 p,float w,float h)
    {
        ImGui::SetCursorScreenPos(p);
        bool pressed=ImGui::InvisibleButton(id,{w,h});
        if(ImGui::IsItemHovered()) ImGui::SetMouseCursor(ImGuiMouseCursor_Hand);
        return pressed;
    }

    void marker(ImDrawList* d,ImVec2 p)
    {
        d->AddCircle(p,6,IM_COL32(0,0,0,120),24,3);
        d->AddCircle(p,6,IM_COL32_WHITE,24,1.8f);
    }

    bool edit_color(ImVec4& color)
    {
        auto* d=ImGui::GetWindowDrawList();
        auto p=ImGui::GetCursorScreenPos();
        auto at=[&](float x,float y){return ImVec2(p.x+x,p.y+y);};
        const float w=ImGui::GetWindowWidth()-22;
        const float side=std::min(w,std::max(85.f,ImGui::GetWindowHeight()-170));
        auto& c=picker;
        const ImU32 selected=ImGui::ColorConvertFloat4ToU32(color);
        bool changed=false;
        d->AddRectFilled(p,at(28,28),IM_COL32(255,255,255,22),8);
        d->AddCircleFilled(at(14,14),7,selected|IM_COL32_A_MASK);
        label(at(38,6),"Reset",14);
        if(hit("reset",at(32,0),52,28)){c.read(c.original);changed=true;}
        if(hit("close",at(w-24,0),24,28)) ImGui::CloseCurrentPopup();
        control_draw::close_button_icon(at(w-12,14));
        auto mouse=ImGui::GetIO().MousePos;
        const float top=38;
        hit("##sv",at(0,top),w,side);
        if(ImGui::IsItemActive()){
            c.s=std::clamp((mouse.x-p.x)/w,0.f,1.f);
            c.v=1-std::clamp((mouse.y-p.y-top)/side,0.f,1.f);
            changed=true;
        }
        const auto hue=ImU32(ImColor::HSV(c.h,1,1));
        d->AddRectFilledMultiColor(at(0,top),at(w,top+side),IM_COL32_WHITE,hue,hue,IM_COL32_WHITE);
        d->AddRectFilledMultiColor(at(0,top),at(w,top+side),0,0,IM_COL32_BLACK,IM_COL32_BLACK);
        marker(d,at(w*c.s,top+(1-c.v)*side));
        float y=top+side+10;
        if(hit("format",at(0,y),42,25)) c.rgb=!c.rgb;
        label(at(1,y+5),c.rgb?"RGB":"HEX",13,true);
        d->AddTriangleFilled(at(31,y+10),at(38,y+10),at(34.5f,y+14),dim);
        d->AddRectFilled(at(44,y+4),at(60,y+20),selected,6);
        ImGui::SetCursorScreenPos(at(64,y));
        ImGui::PushStyleVar(ImGuiStyleVar_FramePadding,{2,4});
        ImGui::PushStyleColor(ImGuiCol_FrameBg,IM_COL32(255,255,255,10));
        ImGui::SetNextItemWidth(w-135);
        auto f=ImGui::ColorConvertU32ToFloat4(selected);
        int rgb[]={int(f.x*255+.5f),int(f.y*255+.5f),int(f.z*255+.5f)};
        if(c.rgb){
            if(ImGui::DragInt3("##rgb",rgb,1,0,255,"%d",ImGuiSliderFlags_AlwaysClamp)){
                c.read({rgb[0]/255.f, rgb[1]/255.f, rgb[2]/255.f, c.a});
                changed=true;
            }
        }else{
            std::snprintf(c.hex,sizeof c.hex,"#%02X%02X%02X",rgb[0],rgb[1],rgb[2]);
            if(ImGui::InputText("##hex",c.hex,sizeof c.hex,ImGuiInputTextFlags_AutoSelectAll|ImGuiInputTextFlags_CharsUppercase)){
                const char* hex=c.hex+(c.hex[0]=='#');
                if(std::strlen(hex)==6 && std::strspn(hex,"0123456789ABCDEF")==6){
                    unsigned n=std::strtoul(hex,nullptr,16);
                    c.read({(n>>16)/255.f, ((n>>8)&255)/255.f, (n&255)/255.f, c.a});
                    changed=true;
                }
            }
        }
        ImGui::SetCursorScreenPos(at(w-68,y));
        ImGui::SetNextItemWidth(46);
        int percent=int(c.a*100+.5f);
        if(ImGui::DragInt("##opacity",&percent,1,0,100,"%d%%",ImGuiSliderFlags_AlwaysClamp)){
            c.a=percent*.01f;
            changed=true;
        }
        ImGui::PopStyleColor();
        ImGui::PopStyleVar();
        label(at(w-17,y+1),"+",19,true);
        if(hit("save swatch",at(w-21,y),21,24)){
            std::rotate(c.samples.begin(),c.samples.begin()+1,c.samples.end());
            c.samples.back()=ImGui::ColorConvertFloat4ToU32(c.value());
        }
        if(ImGui::IsItemHovered()) typography::tooltip("Save swatch", ui_font);
        for(int i=0;i<2;++i){
            y+=i?19:34;
            hit(i?"alpha":"hue",at(0,y-3),w,17);
            float& value=i?c.a:c.h;
            if(ImGui::IsItemActive()){
                value=std::clamp((mouse.x-p.x)/w,0.f,1.f);
                changed=true;
            }
            if(i){
                for(int j=0;j<int(w/5);++j)
                    for(int k=0;k<2;++k)
                        d->AddRectFilled(at(j*5.f,y+k*5),at(j*5.f+5,y+k*5+5),((j+k)&1)?IM_COL32(90,90,90,255):dim);
                ImU32 opaque=ImGui::ColorConvertFloat4ToU32(c.value())|IM_COL32_A_MASK;
                d->AddRectFilledMultiColor(at(0,y),at(w,y+10),0,opaque,opaque,0);
            }else for(int j=0;j<6;++j){
                ImU32 l=ImColor::HSV(j/6.f,1,1),r=ImColor::HSV((j+1)/6.f,1,1);
                d->AddRectFilledMultiColor(at(w*j/6,y),at(w*(j+1)/6,y+10),l,r,r,l);
            }
            marker(d,at(value*w,y+5));
        }
        for(int i=0;i<9;++i){
            ImGui::PushID(i);
            float x=i*(w-19)/8;
            d->AddRectFilled(at(x,y+20),at(x+19,y+39),c.samples[i],7);
            if(hit("##sample",at(x,y+20),19,19)){c.read(ImGui::ColorConvertU32ToFloat4(c.samples[i]));changed=true;}
            ImGui::PopID();
        }
        if (changed) color = c.value();
        return changed;
    }
}

bool color_popup(ImVec2 row_min, ImVec2 row_max, bool open, ImVec4& color, ImVec4 reset_color)
{
    constexpr const char* id = "##color_picker";
    if (open) {
        picker.original = reset_color;
        picker.read(color);
        picker.opened = ImGui::GetTime();
        ImGui::OpenPopup(id);
    }
    if (!ImGui::IsPopupOpen(id)) return false;

    const auto& viewport = *ImGui::GetMainViewport();
    const float space_left = row_min.x - viewport.WorkPos.x;
    const float space_right = viewport.WorkPos.x + viewport.WorkSize.x - row_max.x;
    constexpr float width = 262.f;
    constexpr float gap = 10.f;
    const bool left = space_right < width + gap + 6 && space_left > space_right;
    const float x = left ? row_min.x - gap - width : row_max.x + gap;
    const float progress = opening_progress(picker.opened);
    const auto position = place({x, row_min.y}, width, 410, left ? 1.f : -1.f, progress);
    ImGui::PushStyleVar(ImGuiStyleVar_WindowPadding, {11, 10});
    ImGui::PushStyleVar(ImGuiStyleVar_PopupRounding, 16);
    ImGui::PushStyleVar(ImGuiStyleVar_PopupBorderSize, 0);
    ImGui::PushStyleColor(ImGuiCol_PopupBg, IM_COL32(11, 11, 14, 252));
    bool changed = false;
    if (ImGui::BeginPopup(id, ImGuiWindowFlags_NoScrollbar)) {
        changed = edit_color(color);
        animate_popup(progress, position);
        ImGui::EndPopup();
    }
    ImGui::PopStyleColor();
    ImGui::PopStyleVar(3);
    return changed;
}

void render(ImVec2 anchor,bool open)
{
    static double opened=0;
    if(open){
        opened=ImGui::GetTime();
        ImGui::OpenPopup("##themes");
    }
    if(!ImGui::IsPopupOpen("##themes")) return;
    const float progress = opening_progress(opened);
    const auto position = place(anchor, 254, 340, 1.f, progress);
    ImGui::PushStyleVar(ImGuiStyleVar_WindowPadding,{16,14});
    ImGui::PushStyleVar(ImGuiStyleVar_PopupRounding,16);
    ImGui::PushStyleVar(ImGuiStyleVar_PopupBorderSize,0);
    ImGui::PushStyleColor(ImGuiCol_PopupBg,IM_COL32(11,11,14,252));
    if(ImGui::BeginPopup("##themes",ImGuiWindowFlags_NoScrollbar)){
        auto* d=ImGui::GetWindowDrawList();
        auto p=ImGui::GetCursorScreenPos();
        auto at=[&](float x,float y){return ImVec2(p.x+x,p.y+y);};
        float w=ImGui::GetWindowWidth()-32;
        label(p,"Themes",18,true,light);
        if(hit("close",at(w-25,-4),27,28)) ImGui::CloseCurrentPopup();
        control_draw::close_button_icon(at(w-12,10));
        label(at(0,40),"Colors",16,true);
        const char* names[]={"Accent Color","Text Color","Icon Color","Background Color","Secondary Background"};
        static int selected_channel = 0;
        bool open_picker = false;
        for(int i=0;i<count;++i){
            float y=68+i*37.f;
            if(hit(names[i],at(0,y),w,36)){
                selected_channel = i;
                open_picker = true;
            }
            if(ImGui::IsItemHovered()) d->AddRectFilled(at(-5,y),at(w+5,y+36),IM_COL32(255,255,255,13),9);
            d->PushClipRect(at(0,y),at(w-24,y+36),true);
            label(at(2,y+9),names[i],i==surface?14.f:16.f);
            d->PopClipRect();
            d->AddRectFilled(at(w-18,y+9),at(w-1,y+26),colors[i]|IM_COL32_A_MASK,6);
            d->AddRect(at(w-18,y+9),at(w-1,y+26),IM_COL32(255,255,255,32),6);
        }
        static std::array<palette,7> saved{defaults};
        static int used=1;
        label(at(6,276),"+",21,true,light);
        if(hit("add",at(0,272),28,30) && used<int(saved.size())) saved[used++]=colors;
        if(ImGui::IsItemHovered()) typography::tooltip(used==int(saved.size())?"Palette slots full":"Save current colors for this session", ui_font);
        for(int i=0;i<used;++i){
            ImGui::PushID(i);
            float x=w/2+(i-(used-1)*.5f)*24;
            if(hit("preset",at(x-10,297),20,22)){
                colors=saved[i];
                ui_state::mark_preferences_dirty();
            }
            if(ImGui::IsItemHovered()) typography::tooltip(i?"Apply saved colors":"Restore default colors", ui_font);
            d->AddCircleFilled(at(x,308),colors==saved[i]?4.f:3.f,i?saved[i][accent]|IM_COL32_A_MASK:light);
            ImGui::PopID();
        }
        auto color = ImGui::ColorConvertU32ToFloat4(colors[selected_channel]);
        const auto reset = ImGui::ColorConvertU32ToFloat4(defaults[selected_channel]);
        const auto pos = ImGui::GetWindowPos();
        if (color_popup(pos, {pos.x + ImGui::GetWindowWidth(), pos.y}, open_picker, color, reset)) {
            colors[selected_channel] = ImGui::ColorConvertFloat4ToU32(color);
            ui_state::mark_preferences_dirty();
        }
        animate_popup(progress, position);
        ImGui::EndPopup();
    }
    ImGui::PopStyleColor();
    ImGui::PopStyleVar(3);
}
}
