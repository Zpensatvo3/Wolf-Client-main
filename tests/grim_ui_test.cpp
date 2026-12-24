// Include the shipping implementation to exercise private input/layout state
// without adding any test-only switches or entry points to the DLL.
#include "../src/ui/grim_ui.cpp"
#include "../src/ui/themes_page.hpp"
#include "../src/ui/settings_renderer.hpp"
#include "../src/gui/surface_style.hpp"
#include "../src/modules/combat/legit_aim_config.hpp"
#include "../src/ui/keybinds_model.hpp"

#include "../src/configs/keybind_profile.hpp"
#include "../src/configs/configs.hpp"
#include "../src/configs/cloud.hpp"
#include "../src/modules/core/public_config.hpp"
#include "../src/modules/render/arraylist.hpp"
#include "support/imgui_capture.hpp"
#include <cassert>
#include <csignal>
#include <cstdlib>
#include <iostream>
#include <memory>

namespace {
    std::vector<modules::module*> entries;
    gui::ui_state::preferences preferences;
    int last_key = 0, configs_rendered = 0, friends_rendered = 0;
    class fixture_module : public modules::module {
    public:
        using module::module;
        legit_aim_engine::config settings;
        int extra_rows = 0;
        float get_options_height() override { return 280.f; }
        void render_options() override {
            gui::settings::render(settings, legit_aim_engine::schema());
            for (int i = 0; i < extra_rows; ++i) {
                ImGui::PushID(i); gui::option_toggle("Extra test control", &settings.weapon_only); ImGui::PopID();
            }
        }
    };
    class fixed_shortcut : public modules::module {
    public:
        fixed_shortcut() : module("fixed shortcut", "System", "fixed_shortcut") {}
        bool supports_keybind() const override { return false; }
    };
    class information_only : public modules::module {
    public:
        information_only() : module("information only", "Visual", "information_only") {}
        float get_options_height() override { return 120.f; }
        bool has_custom_options() override { return false; }
        void render_options() override { assert(false); } // Must never open.
    };
}
// Only platform/game services are fixtures; actual GrimUI, widgets, module base,
// keybind UI, schema renderer, font atlas and Dear ImGui are compiled unchanged.
namespace configs {
    snapshot get_snapshot() {
        snapshot s;
        s.entries.push_back({1,"Arena","Player","Sample",3,0,"2026-12-21","2026-12-21",true});
        return s;
    }
    bool consume_pending_payload(std::string&,std::string&) { return false; }
    void refresh() {}
    void load(int) {}
    void remove(int) {}
    void publish(int,const std::string&,const std::string&,const std::string&,const std::string&,int,visibility) {}
    namespace cloud {
        std::string submitted;
        bool signed_in=false;
        view snapshot() { view result; result.signed_in=signed_in; return result; }
        std::string recovery_code() { return {}; }
        void request(action task,std::string code,int) {
            assert(task==action::restore);
            submitted=code;
        }
    }
}
namespace modules {
    int enabled_module_count() { return 0; }
    const std::vector<module*>& get_modules() { return entries; }
    module* find_module_by_id(const std::string& id) {
        for (auto* entry : entries) if (id == entry->get_id()) return entry;
        return nullptr;
    }
    bool arraylist::draw_overlay(ImDrawList*, float, float, bool, overlay_bounds*) { return false; }
}
namespace friends {
    std::string local_player_name() { return "Player"; }
    std::string status_message() { return {}; }
    std::vector<std::string> friend_names_snapshot() { return {"Alex"}; }
    std::vector<server_player> server_players_snapshot() { return {{"Player",true,false},{"Alex",false,true}}; }
    void add(std::string_view) {}
    void remove(std::string_view) {}
}
namespace gui {
    ImColor get_dynamic_color(int) { return ImColor(155, 69, 255); }
    ImTextureID get_icon_texture(icon_asset) { return nullptr; }
    void request_panic() { should_unload = true; draw = false; }
    int get_last_pressed_key() { return last_key; }
    void reset_last_pressed_key() { last_key = 0; }
}
namespace gui::hud_editor {
    void draw_stat(int index,ImDrawList*,ImVec2,ImVec2,ImVec2& p,ImVec2& s) {p={12,210.f+44.f*(index-2)};s={150,34};}
}
namespace gui::ui_state {
    preferences& get_preferences() { return ::preferences; }
    void mark_preferences_dirty() {}
}

namespace {
    void frame(int count = 1) {
        for (int i = 0; i < count; ++i) {
            ImGui::NewFrame();
            gui::grim::page_callbacks callbacks;
            callbacks.friends = [] { ++friends_rendered; gui::friends_page::render(true); };
            callbacks.configs = [] { ++configs_rendered; gui::config_page::render(true); };
            gui::grim::render(ImGui::GetMainViewport(), callbacks);
            ImGui::Render();
        }
    }
    void click(ImVec2 p, int button=0) {
        auto& io = ImGui::GetIO();
        io.AddMousePosEvent(p.x, p.y); frame(2);
        io.AddMouseButtonEvent(button, true); frame();
        io.AddMouseButtonEvent(button, false); frame(3);
    }
    void key(ImGuiKey value) {
        ImGui::GetIO().AddKeyEvent(value, true); frame();
        ImGui::GetIO().AddKeyEvent(value, false); frame(2);
    }
    void capture(const std::string& directory, const char* name) {
        if (!directory.empty()) capture_imgui(directory + '/' + name + ".ppm", 2.f);
    }
    ImGuiWindow* active_window(const char* token) {
        for (auto* window : ImGui::GetCurrentContext()->Windows)
            if (window->Active && std::strstr(window->Name,token)) return window;
        assert(false); return nullptr;
    }
}
int main(int argc, char** argv)
{
    std::signal(SIGABRT, [](int) {
        if (GImGui && GImGui->CurrentWindow)
            std::cerr << "Active UI window on assertion: " << GImGui->CurrentWindow->Name << '\n';
        std::_Exit(EXIT_FAILURE);
    });
    const std::string capture_dir = argc > 1 ? argv[1] : "";
    ImGui::CreateContext();
    auto& io = ImGui::GetIO();
    io.DisplaySize = {1600, 900}; io.DeltaTime = 1.f / 60.f; io.IniFilename = nullptr;
    auto font_config = gui::typography::font_config();
    auto icon_config = gui::typography::font_config(true);
    io.DisplayFramebufferScale = capture_dir.empty() ? ImVec2(1,1) : ImVec2(2,2);
    gui::ui_font = io.Fonts->AddFontFromFileTTF("assets/fonts/Roboto-SemiBold.ttf", 15.f, &font_config);
    gui::ui_bold_font = io.Fonts->AddFontFromFileTTF("assets/fonts/Roboto-Bold.ttf", 15.f, &font_config);
    static constexpr ImWchar icon_range[]{0xf000, 0xf8ff, 0};
    gui::icon_font = io.Fonts->AddFontFromFileTTF("assets/fonts/FontAwesome-Free-Solid-900.otf", 20.f, &icon_config, icon_range);
    gui::arraylist_font = io.Fonts->AddFontFromFileTTF("assets/fonts/Roboto-SemiBold.ttf", 20.f, &font_config);
    assert(gui::ui_font && gui::ui_bold_font && gui::icon_font && gui::arraylist_font);
    io.FontDefault = gui::ui_font;
    io.Fonts->TexGlyphPadding = 4;
    assert(io.Fonts->Build());
    const auto icon_before = *gui::icon_font->FindGlyph(0xf013);
    const auto before = *gui::ui_font->FindGlyph('l');
    assert(gui::typography::build_font_atlas(*io.Fonts, gui::icon_font));
    const auto after = *gui::ui_font->FindGlyph('l');
    assert(after.AdvanceX == before.AdvanceX && after.X0 == before.X0-1 && after.X1 == before.X1+1);
    assert(after.Y0 == before.Y0-1 && after.Y1 == before.Y1+1);
    assert(after.U0 == before.U0-2*io.Fonts->TexUvScale.x && after.V1 == before.V1+2*io.Fonts->TexUvScale.y);
    assert(gui::icon_font->FindGlyph(0xf013)->X0 == icon_before.X0);
    for (auto* face : {gui::ui_font, gui::ui_bold_font, gui::arraylist_font})
        assert(face->ConfigData->RasterizerDensity == 2.f);
    io.Fonts->SetTexID(reinterpret_cast<ImTextureID>(1));
    auto& style = ImGui::GetStyle();
    gui::surface_style::configure(style);
    style.WindowPadding = {14,14}; style.ItemSpacing = {10,9}; style.FramePadding = {10,7};
    style.Colors[ImGuiCol_SliderGrabActive] = ImColor(155, 69, 255);
    style.Colors[ImGuiCol_Text] = ImColor(235, 235, 242);
    ::preferences.reduce_motion = true;
    gui::draw = true;
    std::vector<std::unique_ptr<fixture_module>> owned;
    for (const char* name : {"click aim assist", "aim assist", "triggerbot",
        "mace swap", "anchor macro", "safe anchor", "hit crystal", "crystal aura", "jump reset", "shield breaker"}) {
        owned.push_back(std::make_unique<fixture_module>(name)); entries.push_back(owned.back().get());
    }
    assert(argc > 2);
    const auto profile_path = std::filesystem::path(argv[2]);
    entries[0]->set_keybind(platform::keys::num_enter);
    gui::menu_key = 46;
    const auto cloud_keys = configs::keybind_profile::capture();
    entries[0]->set_keybind(0); entries[0]->enabled = true;
    gui::menu_key = 45;
    assert(configs::keybind_profile::apply(cloud_keys));
    assert(entries[0]->get_keybind() == platform::keys::num_enter && entries[0]->enabled && gui::menu_key==46);
    gui::menu_key=45;
    const auto saved_bindings = modules::export_keybind_config();
    std::string import_message;
    for (const char* invalid : {
        R"({"modules":[{"id":"click_aim_assist","keybind":65},{"id":"triggerbot","keybind":256}]})",
        R"({"modules":[{"id":"click_aim_assist","keybind":65},{"id":"click_aim_assist","keybind":66}]})",
        R"({"modules":[{"id":"triggerbot","keybind":1.5}]})", R"({"modules":[null]})"}) {
        assert(!modules::apply_keybind_config(invalid,import_message));
        assert(modules::export_keybind_config() == saved_bindings);
    }
    // Public configs retain the new exact code and all historical VK values.
    const auto shared = modules::export_public_config();
    entries[0]->set_keybind(0);
    assert(modules::apply_public_config(shared,import_message));
    assert(entries[0]->get_keybind() == platform::keys::num_enter);
    modules::module no_options("plain module", "Custom group", "plain_module");
    fixed_shortcut fixed;
    entries.push_back(&no_options); entries.push_back(&fixed);
    assert(gui::keybinds_model::filtered("plain", "Custom group").size() == 1);
    assert(gui::keybinds_model::filtered("fixed shortcut", "").empty());
    assert(gui::keybinds_model::assign(no_options,'G') && !gui::keybinds_model::assign(fixed,'G'));
    assert(!gui::keybinds_model::assign(no_options,0x2d));
    assert(gui::keybinds_model::assign(no_options,0xa1));
    auto groups = gui::keybinds_model::categories();
    assert(std::find(groups.begin(),groups.end(),"Custom group") != groups.end());
    {
        modules::module movement("movement fixture", "Movement"), player("player fixture", "Player"),
            world("world fixture", "World"), friends_page("friends fixture", "Friends");
        const auto previous_size = entries.size();
        entries.insert(entries.end(), {&movement, &player, &world, &friends_page});
        const auto normalized = gui::keybinds_model::categories();
        assert(std::count(normalized.begin(), normalized.end(), "Misc") == 1);
        for (const auto legacy : {"Friends", "Movement", "Player", "World"})
            assert(std::find(normalized.begin(), normalized.end(), legacy) == normalized.end());
        assert(gui::keybinds_model::filtered("fixture", "Misc").size() == 3);
        assert(gui::keybinds_model::filtered("friends fixture", "").empty());
        entries.resize(previous_size);
    }
    entries.pop_back(); entries.pop_back();
    entries[0]->set_keybind(0); entries[0]->enabled=false;
    ::preferences.reduce_motion = false;
    frame();
    assert(state.entrance>0 && state.entrance<1 && state.page<1);
    frame(18);
    assert(state.entrance==1 && state.page==1);
    auto* animated_shell=active_window("##onestep_console");
    auto card=active_window("##module_list_scroll")->DC.CursorStartPos;
    click({card.x+42,card.y+25},1);
    assert(state.selected==entries[0] && state.panel>0 && state.panel<1);
    assert(state.card_start>=0 && state.card_origin.x==card.x && state.card_origin.y==card.y);
    float width=animated_shell->Size.x;
    frame(3);
    assert(animated_shell->Size.x>width);
    frame(18);
    assert(state.panel==1 && state.card_start<0 && animated_shell->Size.x==1224);
    key(ImGuiKey_Escape);
    assert(gui::draw && !state.selected && state.panel>0 && state.panel<1);
    assert(state.returning==entries[0]);
    ::preferences.reduce_motion=true;
    frame();
    assert(!state.returning && state.panel==0 && animated_shell->Size.x==950);
    ::preferences.reduce_motion=false;
    click({card.x+140,card.y+25},1);
    click({card.x+510,card.y+25},1);
    assert(state.selected==entries[1] && state.returning==entries[0]);
    frame(20);
    assert(!state.returning && state.card_start<0 && state.selected==entries[1]);
    key(ImGuiKey_Escape);
    ::preferences.reduce_motion=true;
    frame(3);
    modules::module movement("movement fixture", "Movement"), player("player fixture", "Player"),
        visual("visual fixture", "Visual"), utility("utility fixture", "World");
    entries.insert(entries.end(),{&movement,&visual,&player,&utility});
    frame(4);
    auto* list_window = active_window("##module_list_scroll");
    const auto first = list_window->DC.CursorStartPos;
    capture(capture_dir,"combat-grid");
    const ImVec2 toggle{first.x+48,first.y+28};
    click(toggle);
    assert(entries[0]->enabled);
    assert(!state.selected);
    click(toggle,1);
    assert(state.selected == entries[0] && entries[0]->enabled);
    auto* options = active_window("##inspector_options");
    assert(options->Pos.x >= list_window->Pos.x + list_window->Size.x);
    capture(capture_dir,"combat-settings");
    if (!capture_dir.empty())
        capture_imgui(capture_dir + "/settings-detail.ppm", 2.f, options->Pos, options->Size);
    click({options->Pos.x+25,options->Pos.y-58});
    assert(!entries[0]->enabled && state.selected == entries[0]);
    click({options->Pos.x+180,options->Pos.y-22});
    auto* shortcuts=active_window("##Popup");
    click({shortcuts->Pos.x+70,shortcuts->Pos.y+107});
    assert(!gui::capturing_hotkey);
    click({shortcuts->Pos.x+110,shortcuts->Pos.y+25});
    assert(gui::capturing_hotkey);
    last_key=0x75; frame(2);
    assert(entries[0]->get_keybind()==0x75);
    click({shortcuts->Pos.x+72,shortcuts->Pos.y+74});
    frame(18);
    assert(GImGui->OpenPopupStack.Size == 2);
    auto* modes_window = GImGui->OpenPopupStack.back().Window;
    assert(modes_window && (modes_window->Pos.x >= shortcuts->Pos.x+shortcuts->Size.x ||
        modes_window->Pos.x + modes_window->Size.x <= shortcuts->Pos.x));
    click({modes_window->Pos.x+48,modes_window->Pos.y+59});
    assert(entries[0]->bindings()[0].mode == modules::hotkey_mode::hold);
    assert(GImGui->OpenPopupStack.Size == 1);
    click({shortcuts->Pos.x+60,shortcuts->Pos.y+112});
    assert(!entries[0]->bindings()[0].visible);
    key(ImGuiKey_Escape);frame(3);
    click({options->Pos.x+180,options->Pos.y-22});
    shortcuts=active_window("##Popup");
    click({shortcuts->Pos.x+70,shortcuts->Pos.y+107});
    click({shortcuts->Pos.x+110,shortcuts->Pos.y+25});
    last_key=5;frame(2);
    assert(entries[0]->bindings()[1].code==5);
    const auto multi=configs::keybind_profile::capture();
    assert(multi.find("\"hotkeys\"")!=std::string::npos);
    assert(configs::keybind_profile::capture(false).find("\"hotkeys\"")==std::string::npos);
    entries[0]->set_keybind(0);
    assert(configs::keybind_profile::apply(multi));
    assert(entries[0]->bindings()[1].code==5 && !entries[0]->bindings()[0].visible);
    key(ImGuiKey_Escape);frame(3);
    click({options->Pos.x+180,options->Pos.y-22});
    shortcuts=active_window("##Popup");
    click({shortcuts->Pos.x+70,shortcuts->Pos.y+66});
    auto* table=active_window("All Hotkeys");
    assert(table->Size.x>900);
    capture(capture_dir,"keybinds-assignment");
    auto* hotkey_rows=active_window("##hotkey_rows");
    click({hotkey_rows->Pos.x+hotkey_rows->Size.x-24,hotkey_rows->Pos.y+61});
    assert(entries[0]->bindings()[1].code==0 && entries[0]->get_keybind()==0x75);
    click({hotkey_rows->Pos.x+(hotkey_rows->Size.x-44)*.37f,hotkey_rows->Pos.y+19});
    assert(gui::capturing_hotkey);
    last_key=2;frame(2);
    assert(entries[0]->get_keybind()==2);

    click({table->Pos.x+table->Size.x-28,table->Pos.y+26});
    frame(3);
    key(ImGuiKey_Escape);frame(3);
    entries[0]->set_keybind(0);
    owned[0]->extra_rows = 35; frame(3);
    assert(options->ScrollMax.y > 0 && !options->ScrollbarY);
    io.AddMousePosEvent(options->Pos.x + 35.f,options->Pos.y + 85.f); frame(2);
    io.AddMouseWheelEvent(0,-5); frame(5);
    assert(options->Scroll.y > 0 && list_window->Scroll.y == 0);
    owned[0]->extra_rows = 0; frame(3);
    entries[0]->begin_keybind_capture();
    auto nav_click = [&](nav_page page) {
        const auto* shell = active_window("##onestep_console");
        if(page==nav_page::configs || page==nav_page::hud || page==nav_page::modules)
            click({shell->Pos.x+65,shell->Pos.y+(page==nav_page::modules?136.f:page==nav_page::configs?374.f:416.f)});
        else {
            click({shell->Pos.x+45,shell->Pos.y+650});
            auto* menu=active_window("##Popup");
            const float dy=page==nav_page::friends?0:page==nav_page::keybinds?39:78;
            click({menu->Pos.x+45,menu->Pos.y+170+dy});
        }
        assert(state.current==page);
    };
    auto check_center = [&] {
        const auto* panel = active_window("##onestep_console");
        const auto center = ImGui::GetMainViewport()->GetWorkCenter();
        assert(std::abs(panel->Pos.x + panel->Size.x*.5f - center.x) < 1.f);
        assert(std::abs(panel->Pos.y + panel->Size.y*.5f - center.y) < 1.f);
    };
    nav_click(nav_page::configs);
    assert(configs_rendered && !entries[0]->is_keybind_capture_active());
    auto* login=active_window("cloud_panel");
    auto origin=login->Pos;
    click({origin.x+90,origin.y+130});
    io.AddInputCharactersUTF8("ABCD"); frame(2);
    key(ImGuiKey_Enter);
    assert(configs::cloud::submitted.empty());
    click({origin.x+320,origin.y+130});
    key(ImGuiKey_End);
    const auto original_clipboard=io.GetClipboardTextFn;
    io.GetClipboardTextFn=[](void*) -> const char* {
        static const std::string sample=" "+std::string(60,'F')+" ";
        return sample.c_str();
    };
    io.AddKeyEvent(ImGuiMod_Ctrl,true); frame();
    key(ImGuiKey_V);
    io.AddKeyEvent(ImGuiMod_Ctrl,false); frame(2);
    io.GetClipboardTextFn=original_clipboard;
    assert(login->Scroll.x==0 && login->Pos.x==origin.x);
    key(ImGuiKey_Enter);
    assert(configs::cloud::submitted=="abcd"+std::string(60,'f'));
    check_center();
    configs::cloud::signed_in=true;
    frame(4);
    auto* library=active_window("##profile_library");
    assert(gui::config_page::total==1);
    for(int i=1;i<=4;++i){
        ::preferences.reduce_motion=i==4;
        click({library->Pos.x+library->Size.x-10-50*(5.5f-i),library->Pos.y+30});
        auto* menu=active_window("##Popup");
        const float initial_y=menu->Pos.y;
        frame(15);
        assert(::preferences.reduce_motion ? menu->Pos.y==initial_y : menu->Pos.y>initial_y);
        assert(menu->ScrollMax.y==0 && menu->Pos.x+menu->Size.x<=io.DisplaySize.x);
        click({library->Pos.x+15,library->Pos.y+150});
    }
    click({library->Pos.x+82,library->Pos.y+134});
    click({library->Pos.x+140,library->Pos.y+30});
    assert(gui::config_page::total==1);
    click({library->Pos.x+82,library->Pos.y+134});
    assert(gui::config_page::total==0);
    nav_click(nav_page::friends);
    assert(friends_rendered);
    configs::cloud::signed_in=true;
    frame(3);
    assert(active_window("##directory")->ScrollMax.x==0);
    capture(capture_dir,"friends-table");
    gui::friends_page::focus_search=true;
    frame(3);
    assert(ImGui::GetIO().WantTextInput);
    configs::cloud::signed_in=false;
    frame(2);
    check_center();
    auto shell_pos=active_window("##onestep_console")->Pos;
    click({shell_pos.x+45,shell_pos.y+650});
    auto account_pos=active_window("##Popup")->Pos;
    click({account_pos.x+45,account_pos.y+248});
    auto theme_pos=active_window("##Popup")->Pos;
    assert(state.current==nav_page::friends && theme_pos.x<shell_pos.x);
    click({theme_pos.x+228,theme_pos.y+100});
    auto* picker_window=ImGui::GetTopMostPopupModal();
    assert(!picker_window);
    auto picker_pos=ImGui::GetCurrentContext()->OpenPopupStack.back().Window->Pos;
    click({picker_pos.x+110,picker_pos.y+120});
    assert(gui::themes_page::colors!=gui::themes_page::defaults);
    click({theme_pos.x+80,theme_pos.y+45});
    click({theme_pos.x+127,theme_pos.y+322});
    assert(gui::themes_page::colors==gui::themes_page::defaults);
    click({theme_pos.x+226,theme_pos.y+20});
    ::preferences.reduce_motion=false;
    nav_click(nav_page::hud);
    assert(gui::hud_layout_editor_active);
    capture(capture_dir,"hud-controls");
    click({66, 227}, ImGuiMouseButton_Right);
    assert(!ImGui::GetCurrentContext()->OpenPopupStack.empty());
    capture(capture_dir,"hud-settings");
    key(ImGuiKey_Escape);
    assert(gui::hud_layout_editor_active && ImGui::GetCurrentContext()->OpenPopupStack.empty());
    const int closing_vertices = ImGui::GetForegroundDrawList()->VtxBuffer.Size;
    assert(closing_vertices > 0);
    frame(12);
    assert(ImGui::GetForegroundDrawList()->VtxBuffer.Size < closing_vertices);
    ::preferences.reduce_motion = true;
    click({66,227}, ImGuiMouseButton_Right);
    key(ImGuiKey_Escape);
    assert(ImGui::GetForegroundDrawList()->VtxBuffer.Size < closing_vertices);
    ::preferences.reduce_motion = false;
    io.DisplaySize={900,700}; frame(3);
    capture(capture_dir,"hud-controls-narrow");
    key(ImGuiKey_Escape);
    assert(gui::draw && state.current == nav_page::modules && !gui::hud_layout_editor_active);
    // Reset restores motion. Check the final position after the menu slides in.
    frame(15);
    assert(state.entrance==1.f);
    check_center();
    ::preferences.reduce_motion=true;
    entries.resize(owned.size()); io.DisplaySize={1600,900}; frame(3);
    entries[0]->set_keybind(0x75);
    nav_click(nav_page::keybinds);
    capture(capture_dir,"keybinds-table");
    auto* rows=active_window("##hotkey_rows");
    for(int keycode : {1,2,4,5,6,0x2c,platform::keys::num_enter}) {
        click({rows->Pos.x+(rows->Size.x-44)*.37f,rows->Pos.y+19});
        assert(gui::capturing_hotkey);
        last_key=keycode; frame(2);
        assert(entries[0]->get_keybind()==keycode);
    }
    for (ImVec2 viewport : {ImVec2(1024,720),ImVec2(900,700),ImVec2(1600,900)}) {
        io.DisplaySize = viewport; frame(4);
        const auto* surface = active_window("##hotkey_rows");
        assert(surface->Pos.x + surface->Size.x <= viewport.x);
    }
    const float assigned_height = active_window("##hotkey_rows")->ContentSize.y;
    entries[0]->set_keybind(0); frame(3);
    assert(active_window("##hotkey_rows")->ContentSize.y < assigned_height);
    nav_click(nav_page::modules);
    io.DisplaySize = {1280,720}; frame(4);
    capture(capture_dir, "combat-1280");
    assert(active_window("##module_list_scroll")->ScrollMax.x == 0.f);
    auto* saved_bold = gui::ui_bold_font;
    gui::ui_bold_font = nullptr; frame(); gui::ui_bold_font = saved_bold;
    clear_search(); state.focus_search = true; frame(3);
    // Deliver one character per frame, including a selection that disappears
    // when the query changes. A single paste misses these transitions.
    io.AddInputCharactersUTF8("a"); frame(2);
    assert(state.search_active && search_results().size()>1);
    key(ImGuiKey_DownArrow);
    assert(state.search_selection==1);
    io.AddInputCharactersUTF8("zz"); frame(2);
    assert(search_results().empty() && state.search_selection==0);
    key(ImGuiKey_Backspace); key(ImGuiKey_Backspace); key(ImGuiKey_Backspace);
    assert(!state.search[0]);
    for(const char* letter : {"s","h","i","e","l","d"}){
        io.AddInputCharactersUTF8(letter); frame(2);
        assert(state.search_active && !search_results().empty());
    }
    key(ImGuiKey_Tab);
    assert(std::string(state.search)==entries.back()->get_name());
    assert(search_results().size() == 1);
    key(ImGuiKey_Enter);
    assert(state.selected == entries.back() && !state.search[0]);

    // Search must reach a plain action on a narrow viewport.
    modules::module panic("panic", "Client", "panic");
    entries.push_back(&panic);
    io.DisplaySize={720,600};
    select_module(nullptr);
    state.focus_search = true; frame(4);
    io.AddInputCharactersUTF8("panic"); frame(3);
    assert(search_results().size()==1 && search_results().front()==&panic);
    key(ImGuiKey_Enter);
    assert(gui::should_unload && !gui::draw && !panic.enabled && !has_settings_panel(&panic));
    entries.pop_back();
    gui::grim::reset_runtime_state(); gui::reset_widget_runtime_state();
    assert(!state.selected && !state.reveal && state.catalogue.empty());
    assert(!std::filesystem::exists(profile_path));
    for (const auto* window : GImGui->Windows)
        assert(!window->Active || !std::strstr(window->Name, "Save keybinds locally?"));
    // The value follows input immediately while the white thumb eases towards it.
    ::preferences.reduce_motion = false;
    io.DeltaTime = 1.f / 144.f;
    gui::workspace_style::tab_highlight highlight;
    auto tab_frame = [&](float left, float right, bool instant=false) {
        ImGui::NewFrame();
        ImGui::Begin("##tab_motion_test");
        highlight.draw({20,20},left,right,instant);
        ImGui::End();
        ImGui::Render();
        return highlight.edges;
    };
    assert(tab_frame(2,98).x == 2);
    for (int i=0; i<8; ++i) tab_frame(102,228);
    const auto mid = highlight.edges;
    assert(mid.x>2 && mid.x<102 && mid.y>98 && mid.y<228);
    const auto reversed = tab_frame(2,98);
    assert(reversed.x>2 && reversed.x<mid.x);
    for (int i=0; i<32; ++i) tab_frame(2,98);
    assert(highlight.edges.x==2 && highlight.edges.y==98);
    assert(tab_frame(102,228,true).x==102);
    int slider = 0, preset = 0;
    float check_y = 0.f;
    auto controls = [&] {
        ImGui::NewFrame();
        ImGui::SetNextWindowPos({0,0});
        ImGui::SetNextWindowSize({260,260});
        ImGui::Begin("##controls_test", nullptr, ImGuiWindowFlags_NoDecoration);
        ImGui::SetCursorScreenPos({20,20});
        auto* draw = ImGui::GetWindowDrawList();
        const int first = draw->VtxBuffer.Size;
        gui::option_slider("Size", &slider, 0, 100);
        float thumb = 0;
        for (int i = first; i < draw->VtxBuffer.Size; ++i) {
            const auto& vertex = draw->VtxBuffer[i];
            if (vertex.col == IM_COL32_WHITE && vertex.pos.y > 50)
                thumb = std::max(thumb, vertex.pos.x);
        }
        ImGui::SetCursorScreenPos({20,90});
        const gui::settings::preset_option choices[]{
            {"Clean 2D", nullptr, preset == 0}, {"Corner", nullptr, preset == 1},
            {"Full Info", nullptr, preset == 2}
        };
        const int list_start = draw->VtxBuffer.Size;
        const int chosen = gui::settings::render_presets(choices);
        check_y = 0.f;
        for (int i = list_start; i < draw->VtxBuffer.Size; ++i) {
            const auto& vertex = draw->VtxBuffer[i];
            if (vertex.col == IM_COL32_WHITE && vertex.pos.x < 50 && vertex.pos.y > 128)
                check_y = std::max(check_y, vertex.pos.y);
        }
        if (chosen >= 0) preset = chosen;
        ImGui::End();
        ImGui::Render();
        return thumb;
    };
    io.AddMousePosEvent(30,60); controls(); controls();
    io.AddMouseButtonEvent(0,true);
    const float initial = controls();
    io.AddMousePosEvent(190,60);
    const float moving = controls();
    assert(slider > 65 && moving > initial && moving < 185);
    for (int i = 0; i < 15; ++i) controls();
    assert(controls() > 190);
    io.AddMouseButtonEvent(0,false); controls();
    const float first_row = check_y;
    io.AddMousePosEvent(90,166); controls();
    io.AddMouseButtonEvent(0,true); controls();
    io.AddMouseButtonEvent(0,false); controls();
    assert(preset == 1 && first_row > 128);
    for (int i = 0; i < 5; ++i) controls();
    assert(check_y > first_row && check_y < first_row + 25.f);
    const float midway = check_y;
    preset = 2; controls();
    assert(check_y > midway && check_y < first_row + 25.f);
    for (int i = 0; i < 60; ++i) controls();
    assert(std::abs(check_y - first_row - 50.f) < .1f);
    ::preferences.reduce_motion = true;
    preset = 1; controls();
    assert(std::abs(check_y - first_row - 25.f) < .1f);
    capture(capture_dir,"preset-controls");
    ImGui::DestroyContext();
    std::cout << "PASS: OneStep console, inspector, navigation, keybinds, search, profiles, scrolling, Escape and reset\n";
}
