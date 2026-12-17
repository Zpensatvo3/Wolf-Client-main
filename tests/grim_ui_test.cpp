// Include the shipping implementation to exercise private input/layout state
// without adding any test-only switches or entry points to the DLL.
#include "../src/ui/grim_ui.cpp"
#include "../src/ui/settings_renderer.hpp"
#include "../src/gui/surface_style.hpp"
#include "../src/modules/combat/legit_aim_config.hpp"
#include "../src/ui/keybinds_model.hpp"
#include "../src/ui/keyboard_layout.hpp"
#include "../src/configs/keybind_profile.hpp"
#include "../src/modules/core/public_config.hpp"
#include "../src/modules/render/arraylist.hpp"
#include "../src/modules/visual/spotify_hud.hpp"
#include "../src/modules/visual/target_hud.hpp"
#include "../src/modules/visual/potion_hud.hpp"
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
namespace modules {
    const std::vector<module*>& get_modules() { return entries; }
    module* find_module_by_id(const std::string& id) {
        for (auto* entry : entries) if (id == entry->get_id()) return entry;
        return nullptr;
    }
    std::uintptr_t player_esp::local_skin_texture_id() { return 0; }
    void player_esp::refresh_local_skin_texture() {}
    void player_esp::render_overlay() {}
    void player_esp::on_disable(::cache&) {}
    void player_esp::on_render_shutdown() {}
    void player_esp::render_options() {}
    bool arraylist::draw_overlay(ImDrawList*, float, float, bool, overlay_bounds*) { return false; }
    // The real HUD editor dynamic_casts registry entries to these types. Supply
    // complete inert virtual tables/RTTI in this fixture, without linking game
    // overlays, Spotify services or platform hooks into the headless test.
    void spotify_hud::run(::cache&) {}
    void spotify_hud::render_overlay() {}
    void spotify_hud::render_options() {}
    void spotify_hud::on_enable(::cache&) {}
    void spotify_hud::on_disable(::cache&) {}
    void spotify_hud::on_render_shutdown() {}
    spotify_hud::bounds spotify_hud::get_bounds(float, float) const { return {}; }
    void spotify_hud::render_hud_preview(ImDrawList*, float, float) {}
    struct target_hud::runtime {};
    target_hud::target_hud() : module("target hud", "Visual", "target_hud") {}
    target_hud::~target_hud() = default;
    void target_hud::render_overlay() {}
    void target_hud::render_options() {}
    void target_hud::on_enable(::cache&) {}
    void target_hud::on_disable(::cache&) {}
    target_hud::bounds target_hud::get_bounds(float, float) const { return {}; }
    void target_hud::render_hud_preview(ImDrawList*, float, float) {}
    void target_hud::set_placement(float, float, float) {}
    struct potion_hud::runtime {};
    potion_hud::potion_hud() : module("potion hud", "Visual", "potion_hud") {}
    potion_hud::~potion_hud() = default;
    void potion_hud::render_overlay() {}
    void potion_hud::render_options() {}
    potion_hud::bounds potion_hud::get_bounds(float, float) const { return {}; }
    void potion_hud::render_hud_preview(ImDrawList*, float, float) {}
    void potion_hud::set_placement(float, float, float) {}
}
namespace friends { std::string local_player_name() { return "Player"; } }
namespace gui {
    ImColor get_dynamic_color(int) { return ImColor(155, 69, 255); }
    ImTextureID get_icon_texture(icon_asset) { return nullptr; }
    void render_theme_selection() { ImGui::TextUnformatted("Appearance fixture"); }
    void request_panic() { should_unload = true; draw = false; }
    int get_last_pressed_key() { return last_key; }
    void reset_last_pressed_key() { last_key = 0; }
}
namespace gui::ui_state {
    preferences& get_preferences() { return ::preferences; }
    void mark_preferences_dirty() {}
    void flush_preferences(bool, bool) {}
}

namespace {
    void frame(int count = 1) {
        for (int i = 0; i < count; ++i) {
            ImGui::NewFrame();
            gui::grim::page_callbacks callbacks;
            callbacks.friends = [] { ++friends_rendered; ImGui::TextUnformatted("Friends fixture"); };
            callbacks.configs = [] { ++configs_rendered; ImGui::TextUnformatted("Configs fixture"); };
            gui::grim::render(ImGui::GetMainViewport(), callbacks);
            ImGui::Render();
        }
    }
    void click(ImVec2 p) {
        auto& io = ImGui::GetIO();
        io.AddMousePosEvent(p.x, p.y); frame(2);
        io.AddMouseButtonEvent(0, true); frame();
        io.AddMouseButtonEvent(0, false); frame(3);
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
    void select_keyboard_key(int code) {
        const auto* descriptor = platform::keys::find(code); assert(descriptor);
        const auto* surface = active_window("##keyboard_layout");
        const float unit = gui::keyboard_layout::measure(surface->Size.x).unit;
        const auto origin = active_window("##keyboard_layout")->DC.CursorStartPos;
        click({origin.x + (descriptor->x + descriptor->w * .5f) * unit,
            origin.y + (descriptor->y + descriptor->h * .5f) * unit});
    }
    void select_binding_row(int index, bool clear = false) {
        const auto* list = active_window("##module_selection");
        click({clear ? list->Pos.x + list->Size.x - 16.f : list->Pos.x + 60.f,
            list->DC.CursorStartPos.y + 24.f + index * 40.f + 18.f});
    }
}
bool initialize_saved(const std::filesystem::path& path)
{
    { std::ofstream marker(path.string() + ".consent", std::ios::binary); marker << "accepted\n"; }
    return configs::keybind_profile::initialize(path);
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
    ImFontConfig font_config;
    font_config.OversampleH = 3; font_config.OversampleV = 1;
    // Re-rasterize glyphs for the 2x capture; never enlarge an existing PNG.
    font_config.RasterizerDensity = capture_dir.empty() ? 1.f : 2.f;
    io.DisplayFramebufferScale = capture_dir.empty() ? ImVec2(1,1) : ImVec2(2,2);
    gui::ui_font = io.Fonts->AddFontFromFileTTF("assets/fonts/Montserrat-SemiBold.ttf", 19.5f, &font_config);
    gui::ui_bold_font = io.Fonts->AddFontFromFileTTF("assets/fonts/Montserrat-Bold.ttf", 22.5f, &font_config);
    static constexpr ImWchar icon_range[]{0xf000, 0xf8ff, 0};
    gui::icon_font = io.Fonts->AddFontFromFileTTF("assets/fonts/FontAwesome-Free-Solid-900.otf", 20.f, &font_config, icon_range);
    assert(gui::ui_font && gui::ui_bold_font && gui::icon_font);
    io.FontDefault = gui::ui_font;
    io.Fonts->Build(); io.Fonts->SetTexID(reinterpret_cast<ImTextureID>(1));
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
    // No binding is read or written without an explicit decision.
    const auto consent_test_path = profile_path.parent_path() / "consent-test.json";
    using configs::keybind_profile::consent;
    assert(configs::keybind_profile::initialize(consent_test_path));
    assert(configs::keybind_profile::storage_consent() == consent::pending);
    entries[0]->set_keybind(65);
    assert(configs::keybind_profile::flush(true) && !std::filesystem::exists(consent_test_path));
    assert(configs::keybind_profile::set_storage_consent(true));
    assert(std::filesystem::exists(consent_test_path));
    entries[0]->set_keybind(0);
    assert(configs::keybind_profile::initialize(consent_test_path));
    assert(configs::keybind_profile::storage_consent() == consent::accepted && entries[0]->get_keybind() == 65);
    assert(configs::keybind_profile::set_storage_consent(false));
    assert(entries[0]->get_keybind() == 65 && !std::filesystem::exists(consent_test_path));
    entries[0]->set_keybind(66);
    assert(configs::keybind_profile::flush(true) && !std::filesystem::exists(consent_test_path));
    assert(configs::keybind_profile::initialize(consent_test_path));
    assert(configs::keybind_profile::storage_consent() == consent::declined);
    // A pre-consent profile is preserved until the user decides, never loaded.
    std::filesystem::remove(consent_test_path.string() + ".consent");
    { std::ofstream legacy(consent_test_path); legacy << modules::export_keybind_config(); }
    entries[0]->set_keybind(0);
    assert(configs::keybind_profile::initialize(consent_test_path));
    assert(entries[0]->get_keybind() == 0 && configs::keybind_profile::storage_consent() == consent::pending);
    assert(configs::keybind_profile::set_storage_consent(true));
    assert(entries[0]->get_keybind() == 66);
    assert(configs::keybind_profile::set_storage_consent(false));
    assert(!std::filesystem::exists(consent_test_path));
    assert(initialize_saved(profile_path));
    // Save and reopen a real local file using production config parsing. Only
    // bindings may change; startup loading must not enable gameplay modules.
    entries[0]->set_keybind(platform::keys::num_enter);
    assert(configs::keybind_profile::flush(true) && std::filesystem::exists(profile_path));
    entries[0]->set_keybind(0); entries[0]->enabled = true;
    assert(initialize_saved(profile_path));
    assert(entries[0]->get_keybind() == platform::keys::num_enter && entries[0]->enabled);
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
    assert(configs::keybind_profile::flush(true));
    entries.pop_back(); entries.pop_back();
    // A failing path must be reported, not counted as a successful save.
    const auto blocked = profile_path.parent_path() / "blocked";
    { std::ofstream file(blocked); file << "not a directory"; }
    assert(!initialize_saved(blocked / "keybinds.json"));
    entries[0]->set_keybind('A');
    assert(!configs::keybind_profile::flush(true) && !configs::keybind_profile::healthy());
    // Invalid existing profiles must neither partially apply nor be silently
    // overwritten on a frame with no user edits.
    const auto corrupt = profile_path.parent_path() / "corrupt.json";
    const std::string broken = R"({"modules":[{"id":"click_aim_assist","keybind":66},{"id":"triggerbot","keybind":256}]})";
    { std::ofstream file(corrupt); file << broken; }
    const auto before_corrupt = modules::export_keybind_config();
    assert(!initialize_saved(corrupt));
    assert(modules::export_keybind_config() == before_corrupt);
    assert(!configs::keybind_profile::flush(true));
    { std::ifstream file(corrupt); assert(std::string((std::istreambuf_iterator<char>(file)),{}) == broken); }
    // A destination directory causes atomic replacement to fail. Its contents
    // must survive, and the temporary file must not be left behind.
    const auto directory_target = profile_path.parent_path() / "directory.json";
    std::filesystem::create_directory(directory_target);
    { std::ofstream file(directory_target / "keep"); file << "keep"; }
    assert(!initialize_saved(directory_target));
    entries[0]->set_keybind('B');
    assert(!configs::keybind_profile::flush(true));
    assert(std::filesystem::exists(directory_target / "keep"));
    assert(!std::filesystem::exists(directory_target.string() + ".tmp"));
    assert(initialize_saved(profile_path));
    entries[0]->set_keybind(0); entries[0]->enabled = false;
    assert(configs::keybind_profile::flush(true));
    frame(3);
    modules::module movement("movement fixture", "Movement"), player("player fixture", "Player"),
        visual("visual fixture", "Visual"), utility("utility fixture", "World");
    entries.insert(entries.end(),{&movement,&visual,&player,&utility});
    frame(4);
    auto* list_window = active_window("##module_list_scroll");
    const auto first = list_window->DC.CursorStartPos;
    capture(capture_dir,"combat-grid");
    const ImVec2 toggle{list_window->WorkRect.Max.x-22.f,first.y+28.f+row_height*.5f};
    click(toggle);
    assert(entries[0]->enabled);
    click({first.x+48.f,toggle.y});
    assert(state.selected == entries[0] && entries[0]->enabled);
    auto* options = active_window("##inspector_options");
    assert(options->Pos.x >= list_window->Pos.x + list_window->Size.x);
    capture(capture_dir,"combat-settings");
    if (!capture_dir.empty())
        capture_imgui(capture_dir + "/settings-detail.ppm", 2.f, options->Pos, options->Size);
    click(toggle);
    assert(!entries[0]->enabled && state.selected == entries[0]);
    owned[0]->extra_rows = 35; frame(3);
    assert(options->ScrollMax.y > 0 && !options->ScrollbarY);
    io.AddMousePosEvent(options->Pos.x + 35.f,options->Pos.y + 85.f); frame(2);
    io.AddMouseWheelEvent(0,-5); frame(5);
    assert(options->Scroll.y > 0 && list_window->Scroll.y == 0);
    owned[0]->extra_rows = 0; frame(3);
    entries[0]->begin_keybind_capture();
    auto nav_click = [&](nav_page page) {
        const auto* shell = active_window("##onestep_console");
        const float rail = shell->Size.x >= 620.f ? 66.f : 54.f;
        for (std::size_t i=0;i<std::size(rail_items);++i) {
            if (rail_items[i].page != page) continue;
            click({shell->Pos.x+rail*.5f,shell->Pos.y+header_height+14.f+(rail-18.f)*.5f+i*(rail-10.f)});
            assert(state.current==page);
            return;
        }
        assert(false);
    };
    auto check_center = [&] {
        const auto* panel = active_window("##onestep_console");
        const auto center = ImGui::GetMainViewport()->GetWorkCenter();
        assert(std::abs(panel->Pos.x + panel->Size.x*.5f - center.x) < 1.f);
        assert(std::abs(panel->Pos.y + panel->Size.y*.5f - center.y) < 1.f);
    };
    nav_click(nav_page::configs);
    assert(configs_rendered && !entries[0]->is_keybind_capture_active());
    check_center();
    nav_click(nav_page::friends);
    assert(friends_rendered);
    check_center();
    nav_click(nav_page::appearance);
    nav_click(nav_page::hud);
    assert(gui::hud_layout_editor_active);
    capture(capture_dir,"hud-controls");
    io.DisplaySize={900,700}; frame(3);
    capture(capture_dir,"hud-controls-narrow");
    key(ImGuiKey_Escape);
    assert(gui::draw && state.current == nav_page::modules && !gui::hud_layout_editor_active);
    check_center();
    entries.resize(owned.size()); io.DisplaySize={1600,900}; frame(3);
    nav_click(nav_page::keybinds);
    capture(capture_dir,"keybinds-keyboard");
    select_keyboard_key(0x75); // F6
    const bool was_enabled = entries[0]->enabled;
    select_binding_row(0);
    assert(entries[0]->get_keybind() == 0x75 && entries[0]->enabled == was_enabled);
    select_binding_row(1);
    assert(entries[1]->get_keybind() == 0x75 && gui::keybinds_model::counts()[0x75] == 2);
    select_keyboard_key(platform::keys::num_enter);
    select_binding_row(0);
    assert(entries[0]->get_keybind() == platform::keys::num_enter && entries[1]->get_keybind() == 0x75);
    io.AddMousePosEvent(-100,-100); frame(2);
    capture(capture_dir,"keybinds-assignment");
    assert(initialize_saved(profile_path));
    assert(entries[0]->get_keybind() == platform::keys::num_enter);
    // The visually unified category control must open from either its label
    // or arrow, and Escape must dismiss the popup without closing the menu.
    for (float offset : {100.f,12.f}) {
        const auto* list = active_window("##module_selection");
        click({list->Pos.x + list->Size.x - offset,list->Pos.y - 23.f});
        assert(ImGui::IsPopupOpen(nullptr,ImGuiPopupFlags_AnyPopupId | ImGuiPopupFlags_AnyPopupLevel));
        key(ImGuiKey_Escape);
        assert(gui::draw && !ImGui::IsPopupOpen(nullptr,ImGuiPopupFlags_AnyPopupId | ImGuiPopupFlags_AnyPopupLevel));
    }
    // Hit-test every physical position using the shipping UI, not just the
    // layout model. All assignable keys must reach the same real module field.
    for (const auto& keyboard_key : platform::keys::keyboard) {
        select_keyboard_key(keyboard_key.code);
        const int previous_binding = entries[0]->get_keybind();
        select_binding_row(0);
        if (platform::keys::assignable(keyboard_key.code))
            assert(entries[0]->get_keybind() == keyboard_key.code);
        else assert(entries[0]->get_keybind() == previous_binding);
        assert(entries[0]->enabled == was_enabled);
    }
    select_keyboard_key(platform::keys::num_enter); select_binding_row(0);
    assert(entries[0]->get_keybind() == platform::keys::num_enter);
    auto* module_list = active_window("##module_selection");
    assert(module_list->ScrollMax.y > 0.f && !module_list->ScrollbarY);
    io.AddMousePosEvent(module_list->Pos.x + 50.f,module_list->Pos.y + 70.f); frame(2);
    io.AddMouseWheelEvent(0,-3); frame(4); assert(module_list->Scroll.y > 0.f);
    io.AddMouseWheelEvent(0,100); frame(4); assert(module_list->Scroll.y == 0.f);
    select_keyboard_key(0x23); // Reserved End: assignment blocked, clear remains usable.
    select_binding_row(0); assert(entries[0]->get_keybind() == platform::keys::num_enter);
    select_binding_row(0,true); assert(entries[0]->get_keybind() == 0);
    entries[0]->set_keybind(0x23); frame(2); select_binding_row(0);
    assert(entries[0]->get_keybind() == 0); // Remove an imported reserved binding.
    select_keyboard_key('H');
    auto* selection_list = active_window("##module_selection");
    // Clicking the trailing magnifier focuses the same real search field.
    click({selection_list->Pos.x + selection_list->Size.x - 190.f,selection_list->Pos.y - 23.f});
    assert(ImGui::GetActiveID() == active_window("##keybind_picker")->GetID("##module_search"));
    io.AddInputCharactersUTF8("shield"); frame(3);
    assert(active_window("##module_selection")->ContentSize.y < 100.f);
    select_binding_row(0); assert(entries.back()->get_keybind() == 'H');
    assert(state.search[0] == 0); // Not the unrelated sidebar search field.
    // All keyboard rectangles stay inside the surface after viewport changes.
    for (ImVec2 viewport : {ImVec2(1024,720),ImVec2(900,700),ImVec2(1600,900)}) {
        io.DisplaySize = viewport; frame(4);
        const auto* surface = active_window("##keybind_picker");
        assert(surface->ScrollMax.x == 0.f && surface->Pos.x + surface->Size.x <= viewport.x);
    }
    entries[0]->set_keybind(0); frame(2);
    nav_click(nav_page::modules);
    io.DisplaySize = {1280,720}; frame(4);
    capture(capture_dir, "combat-1280");
    assert(active_window("##module_list_scroll")->ScrollMax.x == 0.f);
    auto* saved_bold = gui::ui_bold_font;
    gui::ui_bold_font = nullptr; frame(); gui::ui_bold_font = saved_bold;
    clear_search(); state.focus_search = true; frame(3);
    io.AddInputCharactersUTF8("shield"); frame(3);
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
    // The actual consent modal appears for an undecided user, and the saved
    // refusal prevents another prompt on subsequent starts.
    const auto prompt_path = profile_path.parent_path() / "prompt.json";
    assert(configs::keybind_profile::initialize(prompt_path));
    gui::should_unload = false; gui::draw = true;
    frame(3);
    const auto* prompt = active_window("Save keybinds locally?");
    assert(prompt->Flags & ImGuiWindowFlags_Modal);
    assert(!std::filesystem::exists(prompt_path));
    assert(configs::keybind_profile::set_storage_consent(false));
    ImGui::ClosePopupToLevel(0, true);
    assert(configs::keybind_profile::initialize(prompt_path));
    frame(3);
    for (const auto* window : GImGui->Windows)
        assert(!window->Active || !std::strstr(window->Name, "Save keybinds locally?"));
    ImGui::DestroyContext();
    std::cout << "PASS: OneStep console, inspector, navigation, keybinds, search, profiles, scrolling, Escape and reset\n";
}
