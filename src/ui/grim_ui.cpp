#ifndef NOMINMAX
#define NOMINMAX
#endif
#include "grim_ui.hpp"
#include "config_page.hpp"
#include "friends_page.hpp"
#include "../platform/adapter/target_version.hpp"
#include "workspace_style.hpp"
#include "hud_editor.hpp"
#include "panel_motion.hpp"
#include "keybinds_page.hpp"
#include "themes_page.hpp"

#include "../gui/gui.hpp"
#include "../gui/brand_mark.hpp"
#include "../gui/module_descriptions.hpp"
#include "../gui/control_draw.hpp"
#include "../gui/ui_state.hpp"
#include "../gui/widgets.hpp"
#include "../gui/ui_typography.hpp"
#include "../modules/core/module.hpp"
#include "../modules/core/module_registry.hpp"
#include "../friends/friends.hpp"
#include "../platform/input/key_codes.hpp"

#include <algorithm>
#include <array>
#include <cctype>
#include <cstdio>
#include <cmath>
#include <cstring>
#include <string>
#include <string_view>
#include <vector>

namespace
{
    namespace ws = gui::workspace_style;

    ImU32 accent = IM_COL32(155, 69, 255, 255);
    ImU32 accent_hover = IM_COL32(178, 108, 255, 255);
    ImU32 primary = ws::text_primary;
    ImU32 secondary = ws::text_secondary;
    ImU32 muted = ws::text_muted;


    constexpr ImGuiWindowFlags shell_flags = ImGuiWindowFlags_NoDecoration | ImGuiWindowFlags_NoSavedSettings |
        ImGuiWindowFlags_NoMove | ImGuiWindowFlags_NoScrollbar | ImGuiWindowFlags_NoScrollWithMouse;

    enum class nav_page { modules, configs, keybinds, hud, friends };
    enum class category_id { all, combat, vape, movement, visuals, player, other };

    struct category_meta
    {
        category_id id;
        const char* label;
        const char* glyph;
        ImWchar codepoint;
    };

    constexpr category_meta categories[]{
        { category_id::combat,   "Combat",   "\xEF\x81\x9B", 0xF05B },
        { category_id::vape,     "Vape",     "\xEF\x83\xA7", 0xF0E7 },
        { category_id::movement, "Movement", "\xEF\x95\x94", 0xF554 },
        { category_id::player,   "Player",   "\xEF\x80\x87", 0xF007 },
        { category_id::visuals,  "Visuals",  "\xEF\x80\xBE", 0xF03E },
        { category_id::other,    "Client",    "\xEF\x80\x93", 0xF013 },
    };

    struct rail_item
    {
        nav_page page;
        const char* label;
        const char* subtitle;
        const char* glyph;
        ImWchar codepoint;
    };

    constexpr rail_item rail_items[]{
        { nav_page::modules,    "Modules",    "Browse, filter and configure client modules", "\xEF\x87\x9E", 0xF1DE },
        { nav_page::configs,    "Configs",    "Private cloud profiles",                     "\xEF\x83\x82", 0xF0C2 },
        { nav_page::keybinds,   "Keybinds",   "Keyboard and mouse shortcuts",    "\xEF\x84\x9C", 0xF11C },
        { nav_page::hud,        "Hud", "Interactive on-screen overlay placement",     "\xEF\x84\x88", 0xF108 },
        { nav_page::friends,    "Friends",    "Saved friends and server players",            "\xEF\x83\x80", 0xF0C0 },
    };

    struct runtime_state
    {
        nav_page current = nav_page::modules;
        category_id filter = category_id::combat;
        double account_time=-10;
        std::string account;
        std::string description, previous_description;
        double last_hover = -1;
        float description_progress = 1.f;
        category_id description_category = category_id::all;
        modules::module* selected = nullptr;
        modules::module* reveal = nullptr;

        bool search_active = false;
        bool focus_search = false;
        struct search_motion {
            float focus = 0, height = 56;
            double edit = -1, hint = -1;
            size_t prefix = 0;
            bool accepted = false;
            int completion_frame = -1;
            std::string suggestion;
        } search_fx;
        int search_revision = 0;
        int first_result = 0;
        int search_selection = 0;
        char search[96]{};


        bool had_popup = false;
        int rendered_frame = -1;
        int shell_frame = -1;
        float entrance = 0.f, panel = 0.f, page = 0.f;
        nav_page last_page = nav_page::modules;
        category_id last_filter = category_id::combat;
        ImVec2 card_origin{};
        float card_width = 0, card_shape = 0;
        double card_start = -1;
        double selection_start = -1;
        ImVec2 last_card{};
        float last_width = 0, last_shape = 0;
        modules::module* returning = nullptr;
        double return_start = -1;
        ImVec2 return_origin{}, return_position{};
        float return_size=0, return_progress=0;
        float return_width = 0, return_shape = 0;
        double profile_start = 0, search_start = 0;

        std::vector<modules::module*> catalogue, visible_modules, search_modules;
        bool search_cached = false;
        std::string cached_search;

        category_id scroll_list_filter = category_id::all;
        modules::module* scroll_inspector_module = nullptr;
    } state;

    category_id category_of(const modules::module& module)
    {
        const std::string_view name = module.get_category();
        if (name == "Combat") return category_id::combat;
        if (name == "Vape") return category_id::vape;
        if (name == "Movement") return category_id::movement;
        if (name == "Visual" || name == "Visuals" || name == "Render" || name == "Hud") return category_id::visuals;
        if (name == "Player") return category_id::player;
        return category_id::other;
    }

    ImU32 alpha(ImU32 color, float multiplier)
    {
        return ws::with_alpha(color, multiplier);
    }

    ImU32 blend(ImU32 a, ImU32 b, float amount)
    {
        return ws::blend_u32(a, b, amount);
    }

    std::string title_case(const char* source)
    {
        std::string result = source ? source : "Unknown";
        bool upper = true;
        for (char& character : result)
        {
            if (upper && character >= 'a' && character <= 'z')
                character = static_cast<char>(character - 'a' + 'A');
            upper = character == ' ';
        }
        return result;
    }

    bool is_panic(const modules::module* module)
    {
        return module && std::strcmp(module->get_id(), "panic") == 0;
    }

    bool is_click_gui(const modules::module* module)
    {
        return module && std::strcmp(module->get_id(), "click_gui") == 0;
    }

    bool is_toggleable(const modules::module* module)
    {
        return module && !is_panic(module) && !is_click_gui(module);
    }

    bool has_settings_panel(modules::module* module)
    {
        return module && !is_panic(module) && module->has_custom_options();
    }

    void select_module(modules::module* module)
    {
        if (state.selected == module) return;
        if (state.selected) {
            state.selected->cancel_keybind_capture();
            if(state.last_width>0 && !gui::ui_state::get_preferences().reduce_motion){
                state.returning=state.selected;
                state.return_start=ImGui::GetTime();
                state.return_position=state.return_origin=state.last_card;
                state.return_size=state.return_width=state.last_width;
                state.return_progress=state.return_shape=state.last_shape;
            }
        }
        if(module==state.returning) state.returning=nullptr;
        state.last_width=0;
        state.selection_start=ImGui::GetTime();
        gui::menu_key_scanning = false;
        state.card_start = -1;
        state.selected = module;
    }

    void activate_module(modules::module* module)
    {
        if (!module) return;
        if (is_panic(module))
        {
            select_module(nullptr);
            gui::request_panic();
            return;
        }
        select_module(module);

    }

    std::string search_key(const char* value)
    {
        std::string key(value ? value : "");
        for (char& c : key)
            if (c >= 'A' && c <= 'Z') c = static_cast<char>(c + ('a'-'A'));
        return key;
    }

    void refresh_catalogue()
    {
        const auto& registry = modules::get_modules();
        if (state.catalogue == registry) return;
        state.catalogue = registry;
        // Friends has its own dedicated navigation view, never a duplicate module row.
        state.visible_modules.clear();
        for (auto* module : registry)
            if (module && module->get_name() && module->get_category() && std::strcmp(module->get_id(), "friends_manager") != 0)
                state.visible_modules.push_back(module);
        if (std::find(registry.begin(), registry.end(), state.selected) == registry.end()) state.selected = nullptr;
        if (std::find(registry.begin(), registry.end(), state.reveal) == registry.end()) state.reveal = nullptr;
        state.search_cached = false;
    }

    const std::vector<modules::module*>& search_results()
    {
        if (state.search_cached && state.cached_search == state.search)
            return state.search_modules;

        // Build the final order directly. Never rearrange an active result list.
        const auto query = search_key(state.search);
        std::vector<modules::module*> matches;
        if (!query.empty()){
            matches.reserve(state.visible_modules.size());
            std::vector<modules::module*> partial;
            for (const auto& cat : categories){
                for (auto* module : state.visible_modules){
                    if (!module || category_of(*module) != cat.id) continue;
                    const auto name = search_key(module->get_name());
                    const auto at = name.find(query);
                    if (at == 0) matches.push_back(module);
                    else if (at != std::string::npos) partial.push_back(module);
                }
            }
            matches.insert(matches.end(),partial.begin(),partial.end());
        }
        state.search_modules.swap(matches);
        state.cached_search = state.search;
        state.search_selection = state.first_result = 0;
        state.search_cached = true;
        return state.search_modules;
    }

    void clear_search()
    {
        // A new widget ID prevents stale edits from being restored on refocus.
        // ImGui owns the current edit buffer, including its undo/deactivation data.
        ++state.search_revision;
        state.search_fx = {};
        state.search[0] = '\0';
        state.search_selection = state.first_result = 0;
        state.search_cached = false;
    }

    void open_search_result(modules::module* module)
    {
        if (!module) return;
        state.current=nav_page::modules;
        activate_module(module);
        state.filter = category_of(*module);
        state.reveal = module;
        clear_search();
        state.search_active = false;
        ImGui::ClearActiveID();
    }

    int search_completion_callback(ImGuiInputTextCallbackData* data)
    {
        const auto* name = static_cast<const char*>(data->UserData);
        if (!name || !data->BufTextLen || data->BufTextLen >= data->BufSize) return 0;
        const auto size = std::strlen(name);
        if (size >= static_cast<size_t>(data->BufSize) ||
            !search_key(name).starts_with(search_key(data->Buf))) return 0;
        state.search_fx.completion_frame = ImGui::GetFrameCount();
        data->DeleteChars(0, data->BufTextLen);
        data->InsertChars(0, name);
        return 0;
    }

    void icon(ImDrawList* draw, const char* glyph, const ImVec2& center, ImU32 color, float size = 16.0f, ImWchar codepoint = 0)
    {
        const bool usable = gui::icon_font && (!codepoint || gui::icon_font->FindGlyphNoFallback(codepoint));
        ImFont* font = usable ? gui::icon_font : ImGui::GetFont();
        const char* value = usable ? glyph : "o";
        const ImVec2 extent = font->CalcTextSizeA(size, FLT_MAX, 0.0f, value);
        draw->AddText(font, size, ImVec2(std::floor(center.x - extent.x * 0.5f), std::floor(center.y - extent.y * 0.5f)), color, value);
    }

    std::string truncate_text(ImFont* font, float size, const char* text, float max_width)
    {
        if (!text || !*text || max_width <= 4.f) return {};
        ImFont* f = font ? font : ImGui::GetFont();
        if (f->CalcTextSizeA(size, FLT_MAX, 0.f, text).x <= max_width) return text;
        const float dots = f->CalcTextSizeA(size, FLT_MAX, 0.f, "...").x;
        if (max_width <= dots) return {};
        const char* end = text;
        f->CalcTextSizeA(size, max_width - dots, 0.f, text, nullptr, &end);
        return std::string(text, end) + "...";
    }

    void smooth_scroll(bool horizontal = false, bool reset = false)
    {
        ws::smooth_scroll(gui::ui_state::get_preferences().reduce_motion, horizontal, reset);
    }

#include "grim_ui_cards.inl"

    void navigate(nav_page next)
    {
        if (state.current == next && next != nav_page::hud) return;
        if (gui::hud_layout_editor_active && next != nav_page::hud) gui::hud_editor::close();
        state.current = next;
        if (next != nav_page::modules)
        {
            select_module(nullptr);
            state.reveal = nullptr;
            clear_search();
            state.search_active = state.focus_search = gui::menu_key_scanning = false;
            ImGui::ClearActiveID();
        }
        if (next == nav_page::hud)
        {
            gui::hud_layout_editor_active = true;
            gui::hud_editor_active = true;
        }
    }

    void draw_toggle_pill(ImDrawList* draw, ImVec2 center_right, float level, bool hovered)
    {
        constexpr float tw = 32.f;
        constexpr float th = 18.f;
        const ImVec2 tmin(std::floor(center_right.x - tw), std::floor(center_right.y - th * 0.5f));
        const ImVec2 tmax(tmin.x + tw, tmin.y + th);
        const float eased = level * level * (3.f - 2.f * level);

        const ImU32 track_col = blend(IM_COL32(34, 35, 44, 255), accent, eased);
        draw->AddRectFilled(tmin, tmax, track_col, th * 0.5f);
        draw->AddRect(tmin, tmax,
            eased > 0.15f ? alpha(accent_hover, 0.55f * eased) : IM_COL32(255, 255, 255, hovered ? 38 : 20),
            th * 0.5f);

        const float travel = tw - th;
        const float kx = tmin.x + th * 0.5f + eased * travel;
        const float ky = std::floor(tmin.y + th * 0.5f);
        draw->AddCircleFilled(ImVec2(kx, ky), 6.f,
            eased > 0.25f ? IM_COL32(252, 252, 255, 255) : IM_COL32(174, 176, 190, 255), 16);
    }

    ImU32 active_title = IM_COL32(183, 137, 255, 255);
    ImU32 quiet = IM_COL32(255,255,255,146);
    ImU32 ink = IM_COL32(255,255,255,204);
    ImU32 tile = IM_COL32(24,24,28,220);

    // Store hover and switch progress under the current item so neighbouring rows
    // and modules with identical labels never share their animation.
    float animate(const char* key, bool active, float speed, bool initial = false)
    {
        auto* storage = ImGui::GetStateStorage();
        const auto id = ImGui::GetID(key);
        const float stored = storage->GetFloat(id, -1.f);
        const float previous = stored < 0 ? (initial ? 1.f : 0.f) : stored;
        const float next = gui::approach(previous, active ? 1.f : 0.f, speed);
        if (next != stored) storage->SetFloat(id, next);
        return next;
    }

    float popup_offset(double start)
    {
        if (gui::ui_state::get_preferences().reduce_motion) return 0;
        const float t = std::clamp(float(ImGui::GetTime()-start)/.16f, 0.f, 1.f);
        return std::round(12*(1-t)*(1-t)*(1-t));
    }

    bool hit(const char* id, ImVec2 p, float w, float h)
    {
        ImGui::SetCursorScreenPos(p);
        bool pressed = ImGui::InvisibleButton(id, {w,h});
        if (ImGui::IsItemHovered()) ImGui::SetMouseCursor(ImGuiMouseCursor_Hand);
        return pressed;
    }

    void sidebar(ImDrawList* d, ImVec2 a, float w, float h)
    {
        bool open_themes=false;
        const float x = a.x + 15;
        d->AddRectFilled({x,a.y+15},{x+52,a.y+67},IM_COL32(13,13,15,244),14);
        gui::brand_mark::draw_monogram(d,{x+26,a.y+41},37,IM_COL32(206,206,210,255),IM_COL32_WHITE);
        if (w > 150) {
            d->AddText(gui::ui_bold_font,16,{x+62,a.y+23},primary,"OneStep");
            static const auto version="Version: "+std::string(mc::target.name);
            d->AddText(gui::ui_font,14,{x+62,a.y+44},quiet,version.c_str());
        }
        const float step = std::min(42.f,(h-148)/float(std::size(categories)+3));
        float y = a.y+std::clamp(step*3,78.f,120.f);
        auto label = [&](const char* s) {
            if(w>110 && h>=415) d->AddText(gui::ui_bold_font,13,{x+10,y-20},quiet,s);
        };
        auto row = [&](const auto& item, bool active) {
            const float rh = std::min(32.f,step-1);
            bool clicked = hit(item.label,{x,y},w-38,rh);
            bool hover = ImGui::IsItemHovered();
            ImGui::PushID(item.label);
            const float selected = animate("selected", active, 19);
            const float over = animate("hover", hover, 22);
            ImGui::PopID();
            const float lift = std::round(3*over);
            d->AddRectFilled({x,y},{a.x+w-23,y+rh},IM_COL32(255,255,255,int(25*selected+14*over)),9);
            icon(d,item.glyph,{x+18+lift,y+rh/2},blend(alpha(gui::themes_page::colors[gui::themes_page::icons],.57f),accent,selected),13,item.codepoint);
            if(w>110) d->AddText(gui::ui_bold_font,16,{x+36+lift,y+rh/2-8},blend(quiet,primary,std::max(selected,over)),item.label);
            else if(hover) gui::typography::tooltip(item.label, gui::ui_font);
            y+=step;
            return clicked;
        };
        label("FEATURES");
        for(auto& c:categories)
            if(row(c,state.current==nav_page::modules && state.filter==c.id)){
                navigate(nav_page::modules);
                state.filter=c.id;
                select_module(nullptr);
            }
        y+=std::min(step,28.f);
        label("OTHER");
        for(int i:{1,3}) if(row(rail_items[i],state.current==rail_items[i].page)) navigate(rail_items[i].page);
        y=a.y+h-55;
        if(hit("##profile",{x,y},w-26,42)){
            state.profile_start=ImGui::GetTime();
            ImGui::OpenPopup("##account");
        }
        d->AddRectFilled({x+5,y},{x+45,y+41},accent,11);
        gui::brand_mark::draw_monogram(d,{x+25,y+20},25,primary,IM_COL32_WHITE);
        if(w>110) {
            if(ImGui::GetTime()-state.account_time>1){
                state.account_time=ImGui::GetTime();
                state.account=friends::local_player_name();
            }
            d->AddText(gui::ui_bold_font,15,{x+55,y+17},ink,truncate_text(gui::ui_bold_font,15,
                state.account.empty()?"OneStep":state.account.c_str(),w-110).c_str());
            d->AddText(gui::ui_font,20,{a.x+w-45,y+7},primary,">");
        }
        ImGui::SetNextWindowPos({x+w-30,y+40+popup_offset(state.profile_start)},ImGuiCond_Always,{0,1});
        ImGui::PushStyleVar(ImGuiStyleVar_WindowPadding,{12,12});
        ImGui::PushStyleVar(ImGuiStyleVar_ItemSpacing,{0,2});
        ImGui::PushStyleColor(ImGuiCol_PopupBg,IM_COL32(18,18,23,255));
        if(ImGui::BeginPopup("##account",ImGuiWindowFlags_AlwaysAutoResize)){
            auto* menu=ImGui::GetWindowDrawList();
            const auto start=ImGui::GetCursorScreenPos();
            constexpr float width=256;
            menu->AddRectFilled({start.x+6,start.y+4},{start.x+42,start.y+40},IM_COL32(48,39,67,255),11);
            gui::brand_mark::draw_monogram(menu,{start.x+24,start.y+22},23,active_title,primary);
            const auto name=truncate_text(gui::ui_bold_font,16,state.account.empty()?"OneStep":state.account.c_str(),190);
            menu->AddText(gui::ui_bold_font,16,{start.x+54,start.y+4},primary,name.c_str());
            menu->AddText(gui::ui_font,14,{start.x+54,start.y+24},quiet,"Client settings");
            ImGui::Dummy({width,52});
            auto row=[&](const char* label,const char* glyph,ImWchar code,bool* toggle=nullptr,bool danger=false){
                const auto pos=ImGui::GetCursorScreenPos();
                ImGui::PushID(label);
                const bool clicked=hit("##action",pos,width,37);
                const bool hover=ImGui::IsItemHovered();
                const float over=animate("hover",hover,24);
                const ImU32 red=IM_COL32(255,115,123,255);
                menu->AddRectFilled(pos,{pos.x+width,pos.y+37},
                    danger?alpha(red,.06f+.08f*over):alpha(IM_COL32_WHITE,.075f*over),10);
                icon(menu,glyph,{pos.x+20,pos.y+18},danger?red:blend(quiet,active_title,over),14,code);
                menu->AddText(gui::ui_font,15,{pos.x+40,pos.y+10},danger?red:blend(ink,primary,over),label);
                if(toggle){
                    const bool previous=*toggle;
                    if(clicked){
                        *toggle=!*toggle;
                        gui::ui_state::mark_preferences_dirty();
                    }
                    draw_toggle_pill(menu,{pos.x+width-10,pos.y+18},animate("switch",*toggle,21,previous),hover);
                }else if(!danger){
                    const float arrow=pos.x+width-20+over*2;
                    menu->AddLine({arrow,pos.y+14},{arrow+4,pos.y+18},quiet,1.5f);
                    menu->AddLine({arrow+4,pos.y+18},{arrow,pos.y+22},quiet,1.5f);
                }
                ImGui::PopID();
                if(clicked && !toggle) ImGui::CloseCurrentPopup();
                return clicked;
            };
            auto& prefs=gui::ui_state::get_preferences();
            const auto group=ImGui::GetCursorScreenPos();
            menu->AddRectFilled(group,{group.x+width,group.y+76},IM_COL32(255,255,255,9),11);
            row("Backdrop blur","\xEF\x80\xBE",0xF03E,&prefs.backdrop_blur);
            row("Reduce motion","\xEF\x95\x94",0xF554,&prefs.reduce_motion);
            ImGui::Dummy({0,6});
            for(int i:{4,2}){
                const auto& item=rail_items[i];
                if(row(item.label,item.glyph,item.codepoint)) navigate(item.page);
            }
            open_themes=row("Themes","\xEF\x94\xBF",0xF53F);
            for(auto* m:state.visible_modules)
                if(is_click_gui(m) && row("Menu Keybind","\xEF\x87\x9E",0xF1DE)){
                    navigate(nav_page::modules);
                    state.filter=category_of(*m);
                    select_module(m);
                }
            ImGui::Dummy({0,6});
            if(row("Self Destruct","\xEF\x80\x8D",0xF00D,nullptr,true)) gui::request_panic();
            ImGui::EndPopup();
        }
        ImGui::PopStyleColor();
        ImGui::PopStyleVar(2);
        gui::themes_page::render({a.x-274,a.y+(h-340)*.5f},open_themes);
    }

    // The same surface changes from a grid card into a compact panel heading.
    void draw_transfer(const modules::module* m, ImVec2 from, float fromWidth, float fromShape,
                       ImVec2 to, float toWidth, float toShape, float t)
    {
        const float u=t*t*t*(10+t*(6*t-15));
        const auto mix=[u](float a,float b){ return a+(b-a)*u; };
        const float arc=std::min(26.f,std::abs(to.x-from.x)*.07f);
        const ImVec2 pos{mix(from.x,to.x),mix(from.y,to.y)-arc*4*u*(1-u)};
        const float w=mix(fromWidth,toWidth);
        const float shape=mix(fromShape,toShape);
        if(toShape==0){
            state.return_position=pos;
            state.return_size=w;
            state.return_progress=shape;
        }else{
            state.last_card=pos;
            state.last_width=w;
            state.last_shape=shape;
        }
        auto* d=ImGui::GetForegroundDrawList();
        const ImVec2 end{pos.x+w,pos.y+56-10*shape};
        const float lift=4*u*(1-u);
        d->AddRectFilled({pos.x-2,pos.y+4},{end.x+2,end.y+8},IM_COL32(0,0,0,int(48*lift)),16);
        d->AddRectFilled(pos,end,alpha(IM_COL32(27,27,32,252),1-shape*shape),14);
        const auto* desc=gui::module_description(m->get_name());
        const float size=16+2*shape;
        d->AddText(gui::ui_bold_font,size,{pos.x+14+3*shape,pos.y+11+5*shape},
            m->enabled.load()?active_title:blend(ink,primary,shape),
            truncate_text(gui::ui_bold_font,size,title_case(m->get_name()).c_str(),w-32-26*shape).c_str());
        if(shape<.72f)
            d->AddText(gui::ui_font,15,{pos.x+14,pos.y+30},alpha(quiet,1-shape/.72f),
                truncate_text(gui::ui_font,15,desc,w-32).c_str());
    }

    const char* grid(float w,float h)
    {
        const char* description=nullptr;
        if(ImGui::BeginChild("##module_list_scroll",{w,h},ImGuiChildFlags_None,
            ImGuiWindowFlags_NoScrollbar|ImGuiWindowFlags_NoScrollWithMouse)){
            smooth_scroll(false,state.scroll_list_filter!=state.filter);
            state.scroll_list_filter=state.filter;
            const ImVec2 p=ImGui::GetCursorScreenPos();
            auto* d=ImGui::GetWindowDrawList();
            const int cols=w>=490?2:1;
            float cw=(w+10)/cols-10;
            int i=0;
            for(auto* m:state.visible_modules){
                if(category_of(*m)!=state.filter) continue;
                ImVec2 pos{p.x+(i%cols)*(cw+10),p.y+(i/cols)*66};
                ++i;
                if(state.reveal==m){ImGui::SetScrollFromPosY(pos.y-p.y-ImGui::GetScrollY()+28,.5f);state.reveal=nullptr;}
                if(state.selected==m) continue;
                ImGui::PushID(m);
                bool click=hit("##module",pos,cw,56);
                bool hover=ImGui::IsItemHovered();
                if(click){
                    if(is_toggleable(m)) m->toggle_enabled();
                    else activate_module(m);
                }
                if(ImGui::IsItemClicked(ImGuiMouseButton_Right) && !is_panic(m)){
                    const bool reverse = state.returning==m;
                    const auto reversePos=state.return_position;
                    const float reverseWidth=state.return_size, reverseShape=state.return_progress;
                    select_module(m);
                    if(!gui::ui_state::get_preferences().reduce_motion){
                        state.card_origin=pos;
                        state.card_width=cw;
                        state.card_shape=0;
                        if(reverse){
                            state.card_origin=reversePos;
                            state.card_width=reverseWidth;
                            state.card_shape=reverseShape;
                        }
                        state.card_start=ImGui::GetTime();
                    }
                }
                const bool on=m->enabled.load(std::memory_order_relaxed);
                const float over=animate("hover",hover,21);
                const float enabled=animate("enabled",on,17,on);
                const float pressed=animate("press",ImGui::IsItemActive(),32);
                ImGui::PopID();
                if(state.selected==m || !ImGui::IsItemVisible()) continue;
                if(state.returning==m){
                    const float t=float(ImGui::GetTime()-state.return_start)/.245f;
                    draw_transfer(m,state.return_origin,state.return_width,state.return_shape,pos,cw,0,t);
                    continue;
                }
                const char* desc=gui::module_description(m->get_name());
                if(hover) {
                    description=desc;
                    if (gui::ui_font->CalcTextSizeA(13, FLT_MAX, 0, desc).x > cw-32 &&
                        ImGui::IsItemHovered(ImGuiHoveredFlags_DelayNormal))
                        gui::typography::tooltip(desc, gui::ui_font);
                }
                // The hit rectangle stays fixed as each card rises into place.
                const float delay = std::min(8,(i-1)/cols)*.045f;
                const float t = std::clamp((state.page-delay)/.64f,0.f,1.f);
                const float appear = 1-(1-t)*(1-t)*(1-t);
                const float inset=pressed*3;
                pos.y+=(1-appear)*14;
                const ImVec2 lo{pos.x+inset,pos.y+inset}, hi{pos.x+cw-inset,pos.y+56-inset};
                d->AddRectFilled(lo,hi,alpha(blend(tile,IM_COL32(48,48,54,232),over),appear),14);
                const float x=pos.x+14+std::round(3*over);
                d->AddText(gui::ui_bold_font,16,{x,pos.y+11},alpha(blend(blend(ink,primary,over),active_title,enabled),appear),
                    truncate_text(gui::ui_bold_font,16,title_case(m->get_name()).c_str(),cw-32).c_str());
                d->AddText(gui::ui_font,15,{x,pos.y+30},alpha(quiet,appear),truncate_text(gui::ui_font,15,desc,cw-32).c_str());
            }
            ImGui::SetCursorScreenPos(p);
            ImGui::Dummy({w,std::max(1.f,((i+cols-1)/cols)*66.f-10)});
        }
        ImGui::EndChild();
        return description;
    }

    // Draw above the scrolling grid while the card travels between windows.
    // Both ends are screen coordinates, independent of the shell's recentering.
    bool move_card(ImVec2 target, float width)
    {
        if(state.card_start<0 || !state.selected) return false;
        const float t=float(ImGui::GetTime()-state.card_start)/.275f;
        if(t>=1 || gui::ui_state::get_preferences().reduce_motion ||
            ImGui::IsPopupOpen(nullptr,ImGuiPopupFlags_AnyPopupId|ImGuiPopupFlags_AnyPopupLevel)){
            state.card_start=-1;
            return false;
        }
        draw_transfer(state.selected,state.card_origin,state.card_width,state.card_shape,target,width,1,t);
        return true;
    }

    float inspector(ImVec2 a,float w,float h,bool moving)
    {
        auto* module=state.selected;
        auto* d=ImGui::GetWindowDrawList();
        const float inner_w=w-34;
        const float x=a.x+17, right=x+inner_w;
        const float elapsed=float(ImGui::GetTime()-state.selection_start);
        const float show=gui::ui_state::get_preferences().reduce_motion?1.f:std::clamp(elapsed/.285f,0.f,1.f);
        float y=a.y+46+13*(1-show)*(1-show);
        if(!moving){
            state.last_card=a;
            state.last_width=w;
            state.last_shape=1;
        }
        if(!moving) d->AddText(gui::ui_bold_font,18,{x,a.y+16},module->enabled.load()?active_title:primary,
            truncate_text(gui::ui_bold_font,18,title_case(module->get_name()).c_str(),inner_w-24).c_str());
        if(hit("##close_module",{right-24,a.y+10},30,32)){select_module(nullptr);return 0.f;}
        gui::control_draw::close_button_icon({right-9,a.y+26});
        if(is_toggleable(module)){
            if(hit("##enabled",{x,y},inner_w,36)) module->toggle_enabled();
            d->AddText(gui::ui_font,16,{x,y+9},ink,"Enabled");
            draw_toggle_pill(d,{right,y+18},animate("switch",module->enabled.load(),20),ImGui::IsItemHovered());
            y+=36;
        }
        if(module->supports_keybind() || is_click_gui(module)){
            d->AddText(gui::ui_font,16,{x,y+9},ink,"Keybind");
            if(is_click_gui(module)){
                ImGui::SetCursorScreenPos({right-112,y+3});
                module->key_bind_selector(112);
            }else{
                const bool openKeys = hit("##keys",{x,y},inner_w,36);
                for(int i=0;i<3;i++) d->AddCircleFilled({right-6-i*5,y+18},1.55f,ink);
                gui::keybinds_page::menu(module,{right,y+36},openKeys,accent);
            }
            y+=36;
        }
        if(state.selected!=module) return 0.f;
        ImGui::SetCursorScreenPos({x-gui::option_inset,y+4});
        const float header=y-a.y+4;
        const float opts_h=std::max(1.f,h-header-12.f);
        float content=0.f;
        ImGui::PushStyleVar(ImGuiStyleVar_ItemSpacing, ImVec2(6.f, 3.f));
        ImGui::PushStyleVar(ImGuiStyleVar_FrameRounding, 6.f);
        ImGui::PushStyleColor(ImGuiCol_Text, IM_COL32(230, 231, 240, 255));
        ImGui::PushStyleColor(ImGuiCol_Button, IM_COL32(24, 24, 31, 255));
        ImGui::PushStyleColor(ImGuiCol_ButtonHovered, IM_COL32(36, 36, 46, 255));
        ImGui::PushStyleColor(ImGuiCol_ButtonActive, IM_COL32(46, 46, 58, 255));
        ImGui::PushStyleColor(ImGuiCol_FrameBg, IM_COL32(20, 20, 26, 255));
        ImGui::PushStyleColor(ImGuiCol_PopupBg, IM_COL32(14, 14, 19, 255));
        ImGui::PushStyleColor(ImGuiCol_CheckMark, accent);
        ImGui::PushStyleColor(ImGuiCol_SliderGrabActive, accent);

        if (ImGui::BeginChild("##inspector_options", {inner_w+2*gui::option_inset, opts_h}, ImGuiChildFlags_None,
            ImGuiWindowFlags_NoScrollbar | ImGuiWindowFlags_NoScrollWithMouse))
        {
            const bool reset_inspector_scroll = state.scroll_inspector_module != module;
            if (reset_inspector_scroll)
                state.scroll_inspector_module = module;
            smooth_scroll(false, reset_inspector_scroll);
            gui::typography::scoped_font opt_font(gui::ui_font, 15.f);

            if (const char* warning = module_conflict_warning(module))
                gui::conflict_banner("Module Notice", warning);

            if (has_settings_panel(module))
            {
                ImGui::PushItemWidth(-1.f);
                module->render_options();
                ImGui::PopItemWidth();
            }
            // Both coordinates include scroll. Measure even clipped settings without rendering them twice.
            const auto& dc=ImGui::GetCurrentWindow()->DC;
            content=std::ceil(dc.CursorMaxPos.y-dc.CursorStartPos.y);
        }
        ImGui::EndChild();
        ImGui::PopStyleColor(8);
        ImGui::PopStyleVar(2);
        return std::min(h,header+content+12.f);
    }

    void finder(ImVec2 center,float width,float height)
    {
        if(state.focus_search){
            state.search_start=ImGui::GetTime();
            state.search_fx = {};
            ImGui::OpenPopup("##finder");
        }
        const float offset=popup_offset(state.search_start);
        center.y-=offset;
        const float w=std::min(width,422.f)-offset*3;
        ImGui::SetNextWindowPos(center,ImGuiCond_Always,{.5f,0});
        constexpr float row = 36.f;
        const int limit = std::clamp(int((height-92)/row),1,8);
        const int previous = std::clamp(int(state.search_modules.size()),1,limit);
        const float popupHeight = state.search[0] ? 92.f+row*previous : 56.f;
        auto& fx=state.search_fx;
        fx.height=std::min(height,gui::approach(fx.height,popupHeight,25.f));
        ImGui::SetNextWindowSize({w,std::round(fx.height)});
        ImGui::PushStyleColor(ImGuiCol_PopupBg,IM_COL32(17,17,20,255));
        if(ImGui::BeginPopup("##finder",ImGuiWindowFlags_NoScrollbar|ImGuiWindowFlags_NoScrollWithMouse)){
            const ImVec2 origin=ImGui::GetCursorScreenPos();
            const bool submit=render_search(origin,w,56);
            modules::module* chosen=nullptr;
            const auto& matches=search_results();
            if(state.search[0]){
                const int count=static_cast<int>(matches.size());
                const int visible=std::min(count,limit);
                auto* d=ImGui::GetWindowDrawList();
                d->AddText(gui::ui_font,14,{origin.x+18,origin.y+61},quiet,
                    count ? "Results" : "No matching modules");
                if(count){
                    auto& selected=state.search_selection;
                    auto& first=state.first_result;
                    const int direction=state.search_active ?
                        int(ImGui::IsKeyPressed(ImGuiKey_DownArrow))-int(ImGui::IsKeyPressed(ImGuiKey_UpArrow)) : 0;
                    selected=(selected+direction+count)%count;
                    if(direction){
                        first=std::clamp(first,selected-visible+1,selected);
                    }else if(ImGui::IsWindowHovered() && ImGui::GetIO().MouseWheel!=0){
                        first=std::clamp(first+(ImGui::GetIO().MouseWheel>0 ? -1 : 1),0,count-visible);
                        selected=std::clamp(selected,first,first+visible-1);
                    }
                    first=std::clamp(first,0,count-visible);
                    selected=std::clamp(selected,0,count-1);
                    if(submit) chosen=matches[selected];
                    for(int i=first;i<first+visible;++i){
                        auto* m=matches[i];
                        const ImVec2 pos{origin.x+8,origin.y+82+(i-first)*row};
                        ImGui::PushID(m);
                        if(hit("##result",pos,w-16,row-2)) chosen=m;
                        const bool hover=ImGui::IsItemHovered();
                        ImGui::PopID();
                        if(hover || i==selected)
                            d->AddRectFilled(pos,{pos.x+w-16,pos.y+row-2},IM_COL32(255,255,255,hover?26:15),9);
                        const auto name=title_case(m->get_name());
                        d->AddText(gui::ui_font,15,{pos.x+10,pos.y+8},quiet,"Modules");
                        d->AddCircleFilled({pos.x+78,pos.y+17},2,quiet);
                        d->AddText(gui::ui_bold_font,15,{pos.x+90,pos.y+8},primary,
                            truncate_text(gui::ui_bold_font,15,name.c_str(),w-125).c_str());
                    }
                }
            }
            if(chosen){
                ImGui::CloseCurrentPopup();
                open_search_result(chosen);
            }
            ImGui::EndPopup();
        }else if(state.search_active || state.search[0]){
            state.search_active=false;
            clear_search();
        }
        ImGui::PopStyleColor();
    }

    void render_shell(const ImGuiViewport& v,const gui::grim::page_callbacks& callbacks,ImTextureID scene)
    {
        const float avail=std::max(220.f,v.WorkSize.x-28);
        const float h=std::clamp(v.WorkSize.y-28,265.f,680.f);
        const bool open=state.selected!=nullptr;
        const bool narrow=avail<790 && open;
        const int frame = ImGui::GetFrameCount();
        const bool entering = state.shell_frame != frame-1 || state.shell_frame < 0;
        state.shell_frame = frame;
        if(entering){
            state.entrance = 0;
            state.panel = 0;
        }
        const bool instant = gui::ui_state::get_preferences().reduce_motion;
        if(entering || instant || state.current!=nav_page::modules ||
            ImGui::GetTime()-state.return_start>=.245 ||
            ImGui::IsPopupOpen(nullptr,ImGuiPopupFlags_AnyPopupId|ImGuiPopupFlags_AnyPopupLevel))
            state.returning=nullptr;
        const float dt = ImGui::GetIO().DeltaTime;
        state.entrance = instant ? 1.f : std::min(1.f,state.entrance+dt/.22f);
        const float target = open && !narrow ? 1.f : 0.f;
        state.panel = instant || avail<790 ? target : std::clamp(state.panel+(target?1:-1)*dt/.24f,0.f,1.f);
        auto ease=[](float t){return t*t*(3-2*t);};
        const float progress=ease(state.panel);
        const float sw=std::min(254.f,avail);
        const float extension=(sw+20)*progress;
        const float w=std::min(950.f,avail-extension);
        const float full=w+extension;
        const float offsetY=(1-ease(state.entrance))*std::min(18.f,std::max(0.f,(v.WorkSize.y-h)/2));
        const ImVec2 a{v.WorkPos.x+(v.WorkSize.x-full)/2,std::floor(v.WorkPos.y+(v.WorkSize.y-h)/2)+offsetY};
        ImGui::SetNextWindowPos(a);
        ImGui::SetNextWindowSize({full,h});
        ImGui::PushStyleVar(ImGuiStyleVar_WindowPadding,{0,0});
        ImGui::PushStyleVar(ImGuiStyleVar_WindowBorderSize,0);
        ImGui::PushStyleVar(ImGuiStyleVar_PopupRounding,16);
        ImGui::PushStyleVar(ImGuiStyleVar_PopupBorderSize,0);
        ImGui::PushStyleColor(ImGuiCol_ChildBg,IM_COL32(0,0,0,0));
        ImGui::PushStyleColor(ImGuiCol_PopupBg,IM_COL32(14,14,16,244));
        ImGui::PushStyleColor(ImGuiCol_Header,IM_COL32(255,255,255,18));
        ImGui::PushStyleColor(ImGuiCol_HeaderHovered,IM_COL32(255,255,255,28));
        if(ImGui::Begin("##onestep_console",nullptr,shell_flags|ImGuiWindowFlags_NoBackground)){
            auto* d=ImGui::GetWindowDrawList();
            auto glass=[&](ImVec2 p,float width,float height,float radius){
                ImVec2 b{p.x+width,p.y+height};
                auto uv=[&](ImVec2 t){return ImVec2((t.x-v.Pos.x)/v.Size.x,1-(t.y-v.Pos.y)/v.Size.y);};
                if(scene) d->AddImageRounded(scene,p,b,uv(p),uv(b),IM_COL32_WHITE,radius);
                d->AddRectFilled(p,b,gui::themes_page::colors[gui::themes_page::background],radius);
            };
            const float rail=w>=700?200.f:85.f;
            const float body=w-rail-20;
            ImVec2 top{a.x+rail,a.y+14};
            if(!narrow){
                glass(a,w,h,24);
                sidebar(d,a,rail,h);
                if(entering || state.current!=state.last_page || state.filter!=state.last_filter) state.page=0;
                state.last_page=state.current;
                state.last_filter=state.filter;
                state.page=instant?1.f:std::min(1.f,state.page+dt/.26f);
                const float pageY=state.current==nav_page::modules?0.f:std::round((1-ease(state.page))*10);
                ImGui::SetCursorScreenPos({top.x,a.y+84+pageY});
                const char* hover=nullptr;
                if(state.current==nav_page::modules) hover=grid(body,h-96);
                else{
                    ImGui::PushID((int)state.current);
                    if(ImGui::BeginChild("##body",{body,h-96})){
                        switch(state.current){
                        case nav_page::configs: if(callbacks.configs) callbacks.configs();break;
                        case nav_page::friends:
                            if(callbacks.friends) callbacks.friends();
                            if(gui::friends_page::open_configs){
                                gui::friends_page::open_configs=false;
                                navigate(nav_page::configs);
                            }
                            break;
                        case nav_page::keybinds: gui::keybinds_page::render();break;
                        default:break;
                        }
                    }
                    ImGui::EndChild();
                    ImGui::PopID();
                }
                auto info=rail_items[(int)state.current];
                if(state.current==nav_page::modules)
                    for(auto& c:categories) if(c.id==state.filter){
                        info.label=c.label;info.glyph=c.glyph;info.codepoint=c.codepoint;
                        info.subtitle=hover?hover:"";
                        if(!hover) for(auto* m:state.visible_modules) if(category_of(*m)==c.id){
                            info.subtitle=gui::module_description(m->get_name());break;
                        }
                    }
                const bool modules_page = state.current == nav_page::modules;
                const bool reset_description = entering || instant || !modules_page ||
                    state.description_category != state.filter || state.description.empty();
                if (!modules_page) {
                    state.description.clear();
                    state.previous_description.clear();
                } else {
                    state.description_category = state.filter;
                    const double now = ImGui::GetTime();
                    if (hover) state.last_hover = now;
                    // Crossing a gap between cards should not flash the first card's text.
                    if (!hover && !reset_description && now - state.last_hover < .10)
                        info.subtitle = state.description.c_str();
                    if (reset_description) {
                        state.description = info.subtitle;
                        state.previous_description.clear();
                        state.description_progress = 1.f;
                    } else if (state.description != info.subtitle) {
                        if (state.description_progress >= .5f)
                            state.previous_description = state.description;
                        state.description = info.subtitle;
                        state.description_progress = 0.f;
                    }
                    state.description_progress = std::min(1.f,state.description_progress + dt/.18f);
                    info.subtitle = state.description.c_str();
                }
                char count[56];
                if(state.current==nav_page::configs){
                    std::snprintf(count,sizeof count,"Total configs %d",gui::config_page::total);
                    info.subtitle=count;
                }
                d->AddRectFilled(top,{top.x+body,top.y+56},tile,14);
                icon(d,info.glyph,{top.x+24,top.y+28},gui::themes_page::colors[gui::themes_page::icons],16,info.codepoint);
                auto* bold=gui::ui_bold_font?gui::ui_bold_font:ImGui::GetFont();
                d->AddText(bold,16,{top.x+48,top.y+19},primary,info.label);
                float offset=bold->CalcTextSizeA(16,FLT_MAX,0,info.label).x+66;
                if(body>offset+84){
                    d->AddCircleFilled({top.x+offset,top.y+28},2,quiet);
                    const float left = top.x+offset+16, width = body-offset-76;
                    const float t = modules_page ? ease(state.description_progress) : 1.f;
                    d->PushClipRect({left,top.y+15},{left+width,top.y+41},true);
                    auto line = [&](const char* value,float dy,float opacity) {
                        d->AddText(gui::ui_font,16,{left,top.y+19+std::round(dy)},alpha(secondary,opacity),
                            truncate_text(gui::ui_font,16,value,width).c_str());
                    };
                    if (t < 1.f) line(state.previous_description.c_str(),22*t,1-t);
                    line(info.subtitle,-22*(1-t),t);
                    d->PopClipRect();
                }
                ImVec2 m{top.x+body-36,top.y+26};
                if(hit("##lookup",{m.x-20,top.y},56,56)){
                    if(state.current==nav_page::friends) gui::friends_page::focus_search=true;
                    else state.focus_search=true;
                }
                const float over=animate("##lookup_hover",ImGui::IsItemHovered(),20);
                const auto color=alpha(gui::themes_page::colors[gui::themes_page::icons],.80f+.20f*over);
                d->AddCircle(m,7.5f+over,color,24,1.5f);
                d->AddLine({m.x+5+over,m.y+5+over},{m.x+11+over,m.y+11+over},color,1.5f);
            }
            if(open && state.selected){
                ImVec2 at{a.x+w+20,a.y};
                if(narrow) at.x=a.x+(w-sw)/2;
                // Draw the backdrop behind the controls using this frame's measured height.
                d->ChannelsSplit(2);
                d->ChannelsSetCurrent(1);
                ImGui::PushID(state.selected);
                const float finalWidth=std::min(avail,950.f+20+sw);
                const float targetX=narrow?at.x:v.WorkPos.x+(v.WorkSize.x-finalWidth)/2+finalWidth-sw;
                const float panel_height=inspector(at,sw,h,move_card({targetX,at.y},sw));
                ImGui::PopID();
                d->ChannelsSetCurrent(0);
                if(panel_height>0.f) glass(at,sw,panel_height,16);
                d->ChannelsMerge();
            }
            if(!open && state.selected) move_card(state.card_origin,state.card_width);
            finder({a.x+w/2,std::max(v.WorkPos.y+4,a.y-20)},w,h-8);
        }
        ImGui::End();
        ImGui::PopStyleColor(4);
        ImGui::PopStyleVar(4);
    }
}

void gui::grim::reset_runtime_state()
{
    state = {};
    gui::keybinds_page::reset();
}

void gui::grim::render(const ImGuiViewport* viewport, const page_callbacks& callbacks, ImTextureID blurred_scene)
{
    if (!viewport || viewport->WorkSize.x < 220.f || viewport->WorkSize.y < 165.f) return;
    refresh_catalogue();
    const auto& theme=gui::themes_page::colors;
    primary=theme[gui::themes_page::text];
    ink=alpha(primary,.90f);
    quiet=alpha(primary,.71f);
    secondary=alpha(primary,.78f);
    muted=alpha(primary,.61f);
    tile=theme[gui::themes_page::surface];
    accent=theme[gui::themes_page::accent];
    active_title=blend(accent,IM_COL32_WHITE,.32f);
    accent_hover = blend(accent, primary, 0.24f);

    const bool inspector_was_open = state.selected != nullptr;
    const bool was_editing = gui::hud_layout_editor_active;
    const bool escape = ImGui::IsKeyPressed(ImGuiKey_Escape, false);
    const bool searching = state.search_active || state.search[0] != '\0';
    constexpr auto popup_flags = ImGuiPopupFlags_AnyPopupId | ImGuiPopupFlags_AnyPopupLevel;
    const bool had_popup = ImGui::IsPopupOpen(nullptr, popup_flags) ||
        (state.rendered_frame == ImGui::GetFrameCount() - 1 && state.had_popup);

    if (!state.selected || !is_click_gui(state.selected))
        gui::menu_key_scanning = false;

    const bool capturing = gui::capturing_hotkey || gui::menu_key_scanning || std::any_of(state.catalogue.begin(), state.catalogue.end(),
        [](const auto* module) { return module && module->is_keybind_capture_active(); });

    // Configs shares the module finder, including its keyboard shortcuts.
    if (!was_editing && !capturing && !had_popup &&
        (state.current == nav_page::modules || state.current == nav_page::configs) &&
        !ImGui::GetIO().WantTextInput &&
        (ImGui::IsKeyPressed(ImGuiKey_Slash, false) ||
         (ImGui::GetIO().KeyCtrl && ImGui::IsKeyPressed(ImGuiKey_F, false))))
    {
        state.focus_search = true;
    }

    if (escape && !capturing && ImGui::IsPopupOpen(nullptr, popup_flags) && !ImGui::GetTopMostPopupModal())
        ImGui::ClosePopupToLevel(ImGui::GetCurrentContext()->OpenPopupStack.Size - 1, true);

    if (escape && searching && !had_popup && !capturing)
    {
        clear_search();
        state.search_active = state.focus_search = false;
        ImGui::ClearActiveID();
    }

    if (was_editing)
    {
        gui::hud_editor_active = true;
        if (escape && !had_popup && !capturing) gui::hud_editor::close();
        else gui::hud_editor::render(viewport);
        if (!gui::hud_layout_editor_active) state.current = nav_page::modules;
    }
    else
    {
        gui::hud_editor_active = false;
        auto* background = ImGui::GetBackgroundDrawList();
        const ImVec2 end{viewport->Pos.x + viewport->Size.x, viewport->Pos.y + viewport->Size.y};
        const auto& prefs = gui::ui_state::get_preferences();
        const int dim_alpha = static_cast<int>(std::round(std::clamp(prefs.backdrop_dim, 0.0f, 0.85f) * 255.0f));

        if (dim_alpha > 0)
            background->AddRectFilled(viewport->Pos, end, IM_COL32(4, 4, 7, dim_alpha));

        if (state.current == nav_page::hud) state.current = nav_page::modules;
        render_shell(*viewport, callbacks, blurred_scene);
    }

    const bool popup = ImGui::IsPopupOpen(nullptr, popup_flags);
    if (escape && !was_editing && !searching && !had_popup && !popup && !capturing)
    {
        gui::suppress_escape_until_release.store(true, std::memory_order_release);
        select_module(nullptr);
        if (!inspector_was_open) gui::draw = false;
        ImGui::ClearActiveID();
    }
    gui::panel_motion::closing_panels(state.rendered_frame);
    gui::keybinds_page::finish_frame();
    state.had_popup = popup;
    state.rendered_frame = ImGui::GetFrameCount();
}
