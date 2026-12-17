#ifndef NOMINMAX
#define NOMINMAX
#endif
#include "grim_ui.hpp"
#include "workspace_style.hpp"
#include "hud_editor.hpp"
#include "keybinds_page.hpp"

#include "../gui/gui.hpp"
#include "../gui/brand_mark.hpp"
#include "../gui/module_descriptions.hpp"
#include "../gui/control_draw.hpp"
#include "../gui/ui_state.hpp"
#include "../gui/widgets.hpp"
#include "../gui/ui_typography.hpp"
#include "../modules/core/module.hpp"
#include "../modules/core/module_registry.hpp"
#include "../modules/visual/player_esp.hpp"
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
    constexpr ImU32 primary = ws::text_primary;
    constexpr ImU32 secondary = ws::text_secondary;
    constexpr ImU32 muted = ws::text_muted;

    constexpr float shell_margin = 18.f;
    constexpr float shell_rounding = 12.f;
    constexpr float header_height = 54.f;
    constexpr float row_height = 52.f;

    constexpr ImGuiWindowFlags shell_flags = ImGuiWindowFlags_NoDecoration | ImGuiWindowFlags_NoSavedSettings |
        ImGuiWindowFlags_NoMove | ImGuiWindowFlags_NoScrollbar | ImGuiWindowFlags_NoScrollWithMouse;

    enum class nav_page { modules, configs, keybinds, appearance, hud, friends };
    enum class category_id { all, combat, movement, visuals, player, other };

    struct category_meta
    {
        category_id id;
        const char* label;
        const char* glyph;
        ImWchar codepoint;
    };

    constexpr category_meta categories[]{
        { category_id::combat,   "Combat",   "\xEF\x81\x9B", 0xF05B },
        { category_id::movement, "Movement", "\xEF\x95\x94", 0xF554 },
        { category_id::visuals,  "Visuals",  "\xEF\x81\xAE", 0xF06E },
        { category_id::player,   "Player",   "\xEF\x80\x87", 0xF007 },
        { category_id::other,    "Other",    "\xEF\x80\x93", 0xF013 },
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
        { nav_page::configs,    "Configs",    "Local profiles and saved module setups",      "\xEF\x81\xBC", 0xF07C },
        { nav_page::keybinds,   "Keybinds",   "Visual keyboard map and module shortcuts",    "\xEF\x84\x9C", 0xF11C },
        { nav_page::appearance, "Appearance", "Dynamic accent palettes and motion preferences", "\xEF\x94\xBF", 0xF53F },
        { nav_page::hud,        "HUD Editor", "Interactive on-screen overlay placement",     "\xEF\x84\x88", 0xF108 },
        { nav_page::friends,    "Friends",    "Session friend list and server lookup",       "\xEF\x83\x80", 0xF0C0 },
    };

    struct runtime_state
    {
        nav_page current = nav_page::modules;
        category_id filter = category_id::all;
        bool active_only = false;
        bool compact_inspector = false;
        modules::module* selected = nullptr;
        modules::module* reveal = nullptr;

        bool search_active = false;
        bool focus_search = false;
        ImGuiID search_input_id = 0;
        int search_selection = 0;
        char search[96]{};
        std::string search_completion_target;
        std::size_t search_completion_cursor = 0;
        double search_completion_step_at = 0.0;
        bool search_completion_active = false;
        bool search_completion_pending = false;

        float player_preview_yaw = -0.38f;
        float player_preview_pitch = 0.14f;
        bool player_preview_auto_spin = false;
        double profile_refreshed_at = -10.0;
        std::string cached_player_name;

        bool had_popup = false;
        int rendered_frame = -1;
        int shell_frame = -1;
        float entrance = 0.f;
        float page_fade = 1.f;
        float inspector_fade = 1.f;
        std::array<float, std::size(rail_items)> rail_hover{};

        std::vector<modules::module*> catalogue, visible_modules, search_modules;
        bool search_cached = false;
        std::string cached_search;

        category_id scroll_list_filter = category_id::all;
        bool scroll_list_active_only = false;
        std::string scroll_list_search;
        modules::module* scroll_inspector_module = nullptr;
    } state;

    category_id category_of(const modules::module& module)
    {
        const std::string_view name = module.get_category();
        if (name == "Combat") return category_id::combat;
        if (name == "Movement") return category_id::movement;
        if (name == "Visual" || name == "Visuals" || name == "Render" || name == "Hud") return category_id::visuals;
        if (name == "Player") return category_id::player;
        return category_id::other;
    }

    const char* category_label(category_id id)
    {
        for (const auto& c : categories)
            if (c.id == id) return c.label;
        return "All";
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
        if (state.selected) state.selected->cancel_keybind_capture();
        gui::menu_key_scanning = false;
        state.selected = module;
        state.inspector_fade = 0.f;
        if (module) state.compact_inspector = true;
    }

    void activate_module(modules::module* module, bool allow_toggle_simple)
    {
        if (!module) return;
        if (is_panic(module))
        {
            select_module(nullptr);
            gui::request_panic();
            return;
        }
        select_module(module);
        if (allow_toggle_simple && !has_settings_panel(module) && is_toggleable(module))
            module->toggle_enabled();
    }

    bool matches(const modules::module* module, const char* query)
    {
        if (!module || !query || !*query) return true;
        std::string needle(query);
        std::string haystack = std::string(module->get_name()) + " " +
            gui::module_description(module->get_name()) + " " +
            category_label(category_of(*module));
        std::transform(needle.begin(), needle.end(), needle.begin(), [](unsigned char c) { return static_cast<char>(std::tolower(c)); });
        std::transform(haystack.begin(), haystack.end(), haystack.begin(), [](unsigned char c) { return static_cast<char>(std::tolower(c)); });
        return haystack.find(needle) != std::string::npos;
    }

    void refresh_catalogue()
    {
        const auto& registry = modules::get_modules();
        if (state.catalogue == registry) return;
        state.catalogue = registry;
        // Friends has its own dedicated navigation view, never a duplicate module row.
        state.visible_modules.clear();
        for (auto* module : registry)
            if (module && std::strcmp(module->get_id(), "friends_manager") != 0)
                state.visible_modules.push_back(module);
        if (std::find(registry.begin(), registry.end(), state.selected) == registry.end()) state.selected = nullptr;
        if (std::find(registry.begin(), registry.end(), state.reveal) == registry.end()) state.reveal = nullptr;
        state.search_cached = false;
    }

    const std::vector<modules::module*>& search_results()
    {
        refresh_catalogue();
        if (!state.search_cached || state.cached_search != state.search)
        {
            state.search_modules.clear();
            if (state.search[0])
            {
                for (const auto& cat : categories)
                {
                    for (auto* module : state.visible_modules)
                        if (module && category_of(*module) == cat.id && matches(module, state.search))
                            state.search_modules.push_back(module);
                }
            }
            state.cached_search = state.search;
            state.search_cached = true;
        }
        return state.search_modules;
    }

    void clear_search()
    {
        if (auto* context = ImGui::GetCurrentContext(); context && state.search_input_id)
        {
            if (auto* input = ImGui::GetInputTextState(state.search_input_id);
                input && input->TextW.Size && input->TextA.Size)
            {
                input->ClearText();
                if (input->InitialTextA.Size) input->InitialTextA[0] = '\0';
            }
            if (context->InputTextDeactivatedState.ID == state.search_input_id)
                context->InputTextDeactivatedState.ID = 0;
        }
        state.search[0] = '\0';
        state.search_selection = 0;
        state.search_completion_active = false;
        state.search_completion_pending = false;
        state.search_completion_target.clear();
        state.search_cached = false;
    }

    void open_search_result(modules::module* module)
    {
        if (!module) return;
        activate_module(module, true);
        state.filter = category_id::all;
        state.active_only = false;
        state.reveal = module;
        clear_search();
        state.search_active = false;
        ImGui::ClearActiveID();
    }

    int search_completion_callback(ImGuiInputTextCallbackData* data)
    {
        if (!data) return 0;
        if (data->EventFlag == ImGuiInputTextFlags_CallbackCompletion && data->UserData)
        {
            const modules::module* module = static_cast<const modules::module*>(data->UserData);
            state.search_completion_target = module->get_name();
            state.search_completion_cursor = std::min<std::size_t>(std::strlen(data->Buf), state.search_completion_target.size());
            state.search_completion_step_at = ImGui::GetTime();
            state.search_completion_active = state.search_completion_cursor < state.search_completion_target.size();
            state.search_completion_pending = false;
        }
        else if (data->EventFlag == ImGuiInputTextFlags_CallbackAlways && state.search_completion_active &&
            ImGui::GetTime() >= state.search_completion_step_at)
        {
            state.search_completion_cursor = std::min(state.search_completion_cursor + 1, state.search_completion_target.size());
            const std::string value = state.search_completion_target.substr(0, state.search_completion_cursor);
            data->DeleteChars(0, data->BufTextLen);
            data->InsertChars(0, value.c_str());
            state.search_completion_step_at = ImGui::GetTime() + 0.028;
            state.search_completion_active = state.search_completion_cursor < state.search_completion_target.size();
        }
        return 0;
    }

    void draw_text(ImDrawList* draw, ImFont* font, float size, const ImVec2& position, ImU32 color, const char* value)
    {
        draw->AddText(font ? font : ImGui::GetFont(), gui::typography::readable(size), position, color, value ? value : "");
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
#include "grim_ui_esp_preview.inl"

    void navigate(nav_page next)
    {
        if (state.current == next && next != nav_page::hud) return;
        if (gui::hud_layout_editor_active && next != nav_page::hud) gui::hud_editor::close();
        state.current = next;
        state.page_fade = 0.f;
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

    int count_active_modules()
    {
        int count = 0;
        for (const auto* module : state.visible_modules)
            if (is_toggleable(module) && module->enabled.load(std::memory_order_relaxed))
                ++count;
        return count;
    }

    int count_bound_modules()
    {
        int count = 0;
        for (const auto* module : state.visible_modules)
            if (module && module->supports_keybind() && module->get_keybind() != 0)
                ++count;
        return count;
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
        const float kx = std::floor(tmin.x + th * 0.5f + eased * travel);
        const float ky = std::floor(tmin.y + th * 0.5f);
        draw->AddCircleFilled(ImVec2(kx, ky), 6.f,
            eased > 0.25f ? IM_COL32(252, 252, 255, 255) : IM_COL32(174, 176, 190, 255), 16);
    }

    void render_rail(ImDrawList* draw, ImVec2 origin, float rail_w, float shell_h)
    {
        const ImVec2 rail_max(origin.x + rail_w, origin.y + shell_h);
        draw->AddRectFilled(origin, rail_max, ws::rail_bg, shell_rounding, ImDrawFlags_RoundCornersLeft);
        draw->AddLine(ImVec2(rail_max.x, origin.y + 1.f), ImVec2(rail_max.x, rail_max.y - 1.f), ws::hairline);

        // Brand emblem at top of rail
        gui::brand_mark::draw_badge(draw, ImVec2(origin.x + rail_w * 0.5f, origin.y + header_height * 0.5f),
            rail_w >= 62.f ? 17.f : 15.f, accent, accent_hover);
        draw->AddLine(ImVec2(origin.x + 12.f, origin.y + header_height),
            ImVec2(rail_max.x - 12.f, origin.y + header_height), ws::hairline);

        // Navigation buttons
        const float btn_size = rail_w - 18.f;
        const float start_y = origin.y + header_height + 14.f;
        const float step_y = btn_size + 8.f;
        for (std::size_t i = 0; i < std::size(rail_items); ++i)
        {
            const auto& item = rail_items[i];
            const bool active = state.current == item.page;
            const ImVec2 bmin(std::floor(origin.x + (rail_w - btn_size) * 0.5f), std::floor(start_y + i * step_y));
            const ImVec2 bmax(bmin.x + btn_size, bmin.y + btn_size);

            ImGui::PushID(static_cast<int>(i));
            ImGui::SetCursorScreenPos(bmin);
            if (ImGui::InvisibleButton("##rail_nav", {btn_size, btn_size}))
                navigate(item.page);
            const bool hovered = ImGui::IsItemHovered();
            if (hovered) ImGui::SetMouseCursor(ImGuiMouseCursor_Hand);
            state.rail_hover[i] = gui::approach(state.rail_hover[i], hovered || active ? 1.f : 0.f, 18.f);

            if (active)
            {
                draw->AddRectFilled(bmin, bmax, alpha(accent, 0.16f), 9.f);
                draw->AddRect(bmin, bmax, alpha(accent, 0.42f), 9.f);
                // Crisp left accent indicator bar
                draw->AddRectFilled(ImVec2(origin.x + 1.f, bmin.y + 9.f),
                    ImVec2(origin.x + 4.f, bmax.y - 9.f), accent_hover, 2.f);
            }
            else if (state.rail_hover[i] > 0.01f)
            {
                draw->AddRectFilled(bmin, bmax, IM_COL32(255, 255, 255, static_cast<int>(14.f * state.rail_hover[i])), 9.f);
            }

            const ImU32 glyph_col = active ? accent_hover : blend(muted, primary, state.rail_hover[i]);
            icon(draw, item.glyph, ImVec2((bmin.x + bmax.x) * 0.5f, (bmin.y + bmax.y) * 0.5f),
                glyph_col, rail_w >= 62.f ? 16.5f : 15.f, item.codepoint);

            if (hovered)
            {
                ImGui::PushStyleVar(ImGuiStyleVar_WindowPadding, ImVec2(10.f, 6.f));
                ImGui::PushStyleVar(ImGuiStyleVar_WindowRounding, 7.f);
                ImGui::PushStyleColor(ImGuiCol_PopupBg, ImVec4(0.05f, 0.05f, 0.07f, 0.98f));
                ImGui::PushStyleColor(ImGuiCol_Border, ImVec4(1.f, 1.f, 1.f, 0.14f));
                ImGui::BeginTooltip();
                ImGui::PushFont(gui::ui_bold_font ? gui::ui_bold_font : ImGui::GetFont());
                ImGui::TextUnformatted(item.label);
                ImGui::PopFont();
                ImGui::EndTooltip();
                ImGui::PopStyleColor(2);
                ImGui::PopStyleVar(2);
            }
            ImGui::PopID();
        }

        // Bottom active module telemetry pill on rail
        const int active_count = count_active_modules();
        const ImVec2 pill_min(std::floor(origin.x + 10.f), std::floor(rail_max.y - 44.f));
        const ImVec2 pill_max(std::floor(rail_max.x - 10.f), std::floor(rail_max.y - 14.f));
        draw->AddRectFilled(pill_min, pill_max, IM_COL32(18, 18, 24, 255), 7.f);
        draw->AddRect(pill_min, pill_max, active_count > 0 ? alpha(accent, 0.34f) : ws::hairline, 7.f);
        const float pc_y = (pill_min.y + pill_max.y) * 0.5f;
        draw->AddCircleFilled(ImVec2(pill_min.x + 11.f, pc_y), 3.f,
            active_count > 0 ? accent_hover : muted, 12);
        char count_str[16]{};
        std::snprintf(count_str, sizeof(count_str), "%d", active_count);
        gui::control_draw::centered_label(draw, gui::ui_bold_font ? gui::ui_bold_font : ImGui::GetFont(), 12.5f,
            ImVec2(pill_min.x + 16.f, pill_min.y), pill_max,
            active_count > 0 ? primary : muted, count_str, {2.f, 1.f});
        ImGui::SetCursorScreenPos(pill_min);
        ImGui::InvisibleButton("##rail_active_counter", {pill_max.x - pill_min.x, pill_max.y - pill_min.y});
        if (ImGui::IsItemHovered())
        {
            ImGui::SetTooltip("%d active module%s", active_count, active_count == 1 ? "" : "s");
        }
    }

    void render_header(ImDrawList* draw, ImVec2 origin, float width)
    {
        const ImVec2 hmax(origin.x + width, origin.y + header_height);
        draw->AddLine(ImVec2(origin.x, hmax.y), ImVec2(hmax.x, hmax.y), ws::hairline);

        const rail_item* current_meta = &rail_items[0];
        for (const auto& item : rail_items)
            if (item.page == state.current) { current_meta = &item; break; }

        ImFont* bold = gui::ui_bold_font ? gui::ui_bold_font : ImGui::GetFont();
        ImFont* regular = gui::ui_font ? gui::ui_font : ImGui::GetFont();

        // Brand + page breadcrumb
        const float text_x = origin.x + 20.f;
        const char* brand = "ONESTEP";
        const ImVec2 brand_sz = bold->CalcTextSizeA(15.f, FLT_MAX, 0.f, brand);
        draw->AddText(bold, 15.f, ImVec2(text_x, origin.y + (header_height - brand_sz.y) * 0.5f), primary, brand);

        const float sep_x = text_x + brand_sz.x + 12.f;
        draw->AddLine(ImVec2(sep_x, origin.y + 18.f), ImVec2(sep_x, origin.y + header_height - 18.f), ws::hairline_strong, 1.f);

        const float title_x = sep_x + 12.f;
        const ImVec2 title_sz = regular->CalcTextSizeA(15.f, FLT_MAX, 0.f, current_meta->label);
        draw->AddText(regular, 15.f, ImVec2(title_x, origin.y + (header_height - title_sz.y) * 0.5f), secondary, current_meta->label);

        if (state.current == nav_page::modules)
        {
            const float max_search = std::max(140.f, width - (title_x - origin.x + title_sz.x + 28.f));
            const float search_w = std::min(310.f, max_search);
            const ImVec2 search_pos(hmax.x - search_w - 16.f, origin.y + (header_height - 34.f) * 0.5f);
            render_search(search_pos, search_w, 34.f);
        }
        else if (width >= 420.f)
        {
            const char* hint = "ESC  Close";
            const ImVec2 hsz = regular->CalcTextSizeA(12.5f, FLT_MAX, 0.f, hint);
            const ImVec2 bmin(hmax.x - hsz.x - 30.f, origin.y + (header_height - 24.f) * 0.5f);
            const ImVec2 bmax(hmax.x - 16.f, bmin.y + 24.f);
            draw->AddRectFilled(bmin, bmax, IM_COL32(18, 18, 23, 255), 6.f);
            draw->AddRect(bmin, bmax, ws::hairline, 6.f);
            gui::control_draw::centered_label(draw, regular, 12.5f, bmin, bmax, muted, hint, {6.f, 2.f});
        }
    }

    void render_category_strip(float width)
    {
        auto* draw = ImGui::GetWindowDrawList();
        ImFont* bold = gui::ui_bold_font ? gui::ui_bold_font : ImGui::GetFont();
        const ImVec2 start = ImGui::GetCursorScreenPos();
        constexpr float strip_h = 30.f;
        float x = start.x;
        const float max_x = start.x + width;

        struct chip_spec { category_id id; const char* label; };
        constexpr chip_spec chips[]{
            { category_id::all,      "All" },
            { category_id::combat,   "Combat" },
            { category_id::movement, "Movement" },
            { category_id::visuals,  "Visuals" },
            { category_id::player,   "Player" },
            { category_id::other,    "Other" },
        };

        // Right-aligned "Active" filter toggle pill
        const char* active_lbl = "Active";
        const float active_w = bold->CalcTextSizeA(12.5f, FLT_MAX, 0.f, active_lbl).x + 28.f;
        const bool show_active_pill = width >= 340.f;
        const float chips_limit = show_active_pill ? (max_x - active_w - 8.f) : max_x;

        for (const auto& chip : chips)
        {
            const float cw = bold->CalcTextSizeA(12.5f, FLT_MAX, 0.f, chip.label).x + 20.f;
            if (x + cw > chips_limit && chip.id != category_id::all) break;

            const bool selected = state.filter == chip.id && state.search[0] == '\0';
            const ImVec2 cmin(std::floor(x), start.y);
            const ImVec2 cmax(cmin.x + cw, cmin.y + strip_h);
            ImGui::PushID(static_cast<int>(chip.id));
            ImGui::SetCursorScreenPos(cmin);
            if (ImGui::InvisibleButton("##cat_chip", {cw, strip_h}))
            {
                state.filter = chip.id;
                if (state.search[0]) clear_search();
            }
            const bool hovered = ImGui::IsItemHovered();
            if (hovered) ImGui::SetMouseCursor(ImGuiMouseCursor_Hand);

            if (selected)
            {
                draw->AddRectFilled(cmin, cmax, alpha(accent, 0.16f), 6.f);
                draw->AddRect(cmin, cmax, alpha(accent, 0.44f), 6.f);
            }
            else
            {
                draw->AddRectFilled(cmin, cmax, hovered ? IM_COL32(24, 24, 31, 255) : IM_COL32(16, 16, 21, 255), 6.f);
                draw->AddRect(cmin, cmax, hovered ? ws::hairline_strong : ws::hairline, 6.f);
            }
            gui::control_draw::centered_label(draw, bold, 12.5f, cmin, cmax,
                selected ? primary : (hovered ? primary : secondary), chip.label, {5.f, 2.f});
            ImGui::PopID();
            x += cw + 6.f;
        }

        if (show_active_pill)
        {
            const ImVec2 amin(std::floor(max_x - active_w), start.y);
            const ImVec2 amax(max_x, start.y + strip_h);
            ImGui::SetCursorScreenPos(amin);
            if (ImGui::InvisibleButton("##active_only_chip", {active_w, strip_h}))
                state.active_only = !state.active_only;
            const bool hovered = ImGui::IsItemHovered();
            if (hovered) ImGui::SetMouseCursor(ImGuiMouseCursor_Hand);
            draw->AddRectFilled(amin, amax,
                state.active_only ? alpha(accent, 0.18f) : (hovered ? IM_COL32(24, 24, 31, 255) : IM_COL32(16, 16, 21, 255)), 6.f);
            draw->AddRect(amin, amax,
                state.active_only ? alpha(accent, 0.50f) : (hovered ? ws::hairline_strong : ws::hairline), 6.f);
            draw->AddCircleFilled(ImVec2(amin.x + 11.f, amin.y + strip_h * 0.5f), 2.8f,
                state.active_only ? accent_hover : muted, 10);
            gui::control_draw::centered_label(draw, bold, 12.5f,
                ImVec2(amin.x + 16.f, amin.y), amax,
                state.active_only ? primary : (hovered ? primary : secondary), active_lbl, {4.f, 2.f});
        }

        ImGui::SetCursorScreenPos(ImVec2(start.x, start.y + strip_h + 10.f));
    }

    void render_module_row(modules::module* module, bool search_focus)
    {
        ImGui::PushID(module->get_id());
        const float width = ImGui::GetContentRegionAvail().x;
        const ImVec2 at = ImGui::GetCursorScreenPos();
        const ImVec2 end(at.x + width, at.y + row_height);

        const bool toggleable = is_toggleable(module);
        const bool panic = is_panic(module);
        const bool enabled = toggleable && module->enabled.load(std::memory_order_relaxed);
        const bool selected = state.selected == module;
        constexpr float switch_zone = 52.f;

        ImGui::SetCursorScreenPos(at);
        const bool row_clicked = ImGui::InvisibleButton("##mod_select",
            { std::max(1.f, width - (toggleable ? switch_zone : 0.f)), row_height },
            ImGuiButtonFlags_MouseButtonLeft | ImGuiButtonFlags_MouseButtonRight);
        const bool row_right_clicked = ImGui::IsItemClicked(ImGuiMouseButton_Right);
        bool hovered = ImGui::IsItemHovered();

        if (row_clicked)
        {
            if (row_right_clicked && toggleable)
                module->toggle_enabled();
            else
                activate_module(module, false);
        }

        bool switch_hovered = false;
        if (toggleable)
        {
            ImGui::SameLine(0.f, 0.f);
            if (ImGui::InvisibleButton("##mod_toggle", {switch_zone, row_height}))
                module->toggle_enabled();
            switch_hovered = ImGui::IsItemHovered();
            hovered = hovered || switch_hovered;
        }
        if (hovered) ImGui::SetMouseCursor(ImGuiMouseCursor_Hand);

        auto* storage = ImGui::GetStateStorage();
        const auto en_id = ImGui::GetID("##en_anim");
        const auto sel_id = ImGui::GetID("##sel_anim");
        const float en_level = gui::approach(storage->GetFloat(en_id, enabled ? 1.f : 0.f), enabled ? 1.f : 0.f, 20.f);
        const float sel_level = gui::approach(storage->GetFloat(sel_id, selected ? 1.f : 0.f), selected || search_focus ? 1.f : 0.f, 20.f);
        storage->SetFloat(en_id, en_level);
        storage->SetFloat(sel_id, sel_level);

        if (state.reveal == module || (search_focus && state.search_active &&
            (ImGui::IsKeyPressed(ImGuiKey_UpArrow) || ImGui::IsKeyPressed(ImGuiKey_DownArrow))))
        {
            ImGui::SetScrollHereY(0.32f);
            state.reveal = nullptr;
        }

        if (!ImGui::IsRectVisible(at, end))
        {
            ImGui::PopID();
            return;
        }

        auto* draw = ImGui::GetWindowDrawList();
        ImFont* bold = gui::ui_bold_font ? gui::ui_bold_font : ImGui::GetFont();
        ImFont* regular = gui::ui_font ? gui::ui_font : ImGui::GetFont();

        // Card fill & hairline border
        const ImU32 base_bg = hovered ? ws::card_hover_bg : ws::card_bg;
        const ImU32 card_col = sel_level > 0.01f
            ? blend(base_bg, accent, 0.11f * sel_level)
            : (en_level > 0.01f ? blend(base_bg, accent, 0.04f * en_level) : base_bg);
        draw->AddRectFilled(at, end, card_col, 8.f);

        const ImU32 border_col = search_focus
            ? alpha(accent_hover, 0.72f)
            : (sel_level > 0.02f ? alpha(accent, 0.45f * sel_level)
                : (hovered ? ws::hairline_strong : ws::hairline));
        draw->AddRect(at, end, border_col, 8.f);

        // Animated left selection accent rail
        if (sel_level > 0.02f)
        {
            const float bar_half = 12.f * sel_level;
            const float cy = (at.y + end.y) * 0.5f;
            draw->AddRectFilled(ImVec2(at.x + 1.f, cy - bar_half), ImVec2(at.x + 3.5f, cy + bar_half),
                alpha(accent_hover, sel_level), 1.5f);
        }

        // Left status indicator dot
        const ImVec2 dot_c(at.x + 16.f, at.y + row_height * 0.5f);
        if (panic)
        {
            draw->AddCircleFilled(dot_c, 3.5f, ws::danger_col, 12);
        }
        else if (toggleable)
        {
            if (en_level > 0.05f)
                draw->AddCircleFilled(dot_c, 6.5f, alpha(accent, 0.18f * en_level), 14);
            draw->AddCircleFilled(dot_c, 3.2f, blend(IM_COL32(62, 64, 78, 255), accent_hover, en_level), 12);
        }
        else
        {
            draw->AddCircle(dot_c, 3.2f, muted, 12, 1.3f);
        }

        // Right-side controls & metadata chips
        float right_cursor = end.x - 12.f;
        if (toggleable)
        {
            draw_toggle_pill(draw, ImVec2(right_cursor, at.y + row_height * 0.5f), en_level, switch_hovered);
            right_cursor -= 44.f;
        }
        else if (panic)
        {
            const char* tag = "UNLOAD";
            const float tw = bold->CalcTextSizeA(11.f, FLT_MAX, 0.f, tag).x + 14.f;
            const ImVec2 bmin(right_cursor - tw, at.y + (row_height - 20.f) * 0.5f);
            const ImVec2 bmax(right_cursor, bmin.y + 20.f);
            draw->AddRectFilled(bmin, bmax, IM_COL32(238, 96, 114, 28), 5.f);
            draw->AddRect(bmin, bmax, IM_COL32(238, 96, 114, 90), 5.f);
            gui::control_draw::centered_label(draw, bold, 11.f, bmin, bmax, ws::danger_col, tag, {4.f, 1.f});
            right_cursor -= (tw + 8.f);
        }

        // Keybind pill if bound
        if (module->supports_keybind() && module->get_keybind() != 0 && width >= 260.f)
        {
            const std::string key_lbl = platform::keys::label(module->get_keybind());
            const float kw = std::min(72.f, bold->CalcTextSizeA(11.f, FLT_MAX, 0.f, key_lbl.c_str()).x + 12.f);
            const ImVec2 kmin(right_cursor - kw, at.y + (row_height - 19.f) * 0.5f);
            const ImVec2 kmax(right_cursor, kmin.y + 19.f);
            draw->AddRectFilled(kmin, kmax, IM_COL32(255, 255, 255, 10), 4.f);
            draw->AddRect(kmin, kmax, ws::hairline_strong, 4.f);
            gui::control_draw::centered_label(draw, bold, 11.f, kmin, kmax, secondary, key_lbl.c_str(), {4.f, 1.f});
            right_cursor -= (kw + 8.f);
        }

        // Optional mode tag pill
        if (const char* mode = module->get_mode_tag(); mode && *mode && width >= 340.f)
        {
            const float mw = std::min(88.f, regular->CalcTextSizeA(11.f, FLT_MAX, 0.f, mode).x + 12.f);
            const ImVec2 mmin(right_cursor - mw, at.y + (row_height - 19.f) * 0.5f);
            const ImVec2 mmax(right_cursor, mmin.y + 19.f);
            draw->AddRectFilled(mmin, mmax, alpha(accent, 0.11f), 4.f);
            gui::control_draw::centered_label(draw, regular, 11.f, mmin, mmax, accent_hover, mode, {4.f, 1.f});
            right_cursor -= (mw + 8.f);
        }

        // Title + concise muted subtitle
        const float text_left = at.x + 29.f;
        const float text_max_w = std::max(24.f, right_cursor - text_left - 6.f);
        const std::string name = truncate_text(bold, 14.5f, title_case(module->get_name()).c_str(), text_max_w);
        const std::string desc = truncate_text(regular, 12.f, gui::module_description(module->get_name()), text_max_w);

        const ImU32 name_col = panic
            ? (hovered ? IM_COL32(255, 134, 148, 255) : ws::danger_col)
            : (hovered || selected || en_level > 0.25f ? primary : blend(secondary, primary, std::max(sel_level, en_level)));
        draw->AddText(bold, 14.5f, ImVec2(text_left, at.y + 8.f), name_col, name.c_str());
        draw->AddText(regular, 12.f, ImVec2(text_left, at.y + 28.f), muted, desc.c_str());

        ImGui::PopID();
    }

    void render_module_browser(float width, float height)
    {
        ImGui::PushStyleVar(ImGuiStyleVar_WindowPadding, ImVec2(0.f, 0.f));
        ImGui::PushStyleColor(ImGuiCol_ChildBg, IM_COL32(0, 0, 0, 0));
        if (ImGui::BeginChild("##module_browser", {width, height}, ImGuiChildFlags_None,
            ImGuiWindowFlags_NoScrollbar | ImGuiWindowFlags_NoScrollWithMouse))
        {
            render_category_strip(width);

            const bool searching = state.search[0] != '\0';
            const auto& source = searching ? search_results() : state.visible_modules;
            const auto* highlighted = searching && !source.empty()
                ? source[std::clamp(state.search_selection, 0, static_cast<int>(source.size()) - 1)]
                : nullptr;

            const float list_h = std::max(40.f, ImGui::GetContentRegionAvail().y);
            ImGui::PushStyleVar(ImGuiStyleVar_ItemSpacing, ImVec2(0.f, 6.f));
            if (ImGui::BeginChild("##module_list_scroll", {width, list_h}, ImGuiChildFlags_None,
                ImGuiWindowFlags_NoScrollbar | ImGuiWindowFlags_NoScrollWithMouse))
            {
                const bool reset_list_scroll = state.scroll_list_filter != state.filter ||
                    state.scroll_list_active_only != state.active_only ||
                    state.scroll_list_search != state.search;
                if (reset_list_scroll)
                {
                    state.scroll_list_filter = state.filter;
                    state.scroll_list_active_only = state.active_only;
                    state.scroll_list_search = state.search;
                }
                smooth_scroll(false, reset_list_scroll);
                auto* draw = ImGui::GetWindowDrawList();
                ImFont* bold = gui::ui_bold_font ? gui::ui_bold_font : ImGui::GetFont();
                ImFont* regular = gui::ui_font ? gui::ui_font : ImGui::GetFont();

                int total_shown = 0;
                for (const auto& cat : categories)
                {
                    if (!searching && state.filter != category_id::all && state.filter != cat.id)
                        continue;

                    std::vector<modules::module*> group;
                    int group_active = 0;
                    for (auto* mod : source)
                    {
                        if (!mod || category_of(*mod) != cat.id) continue;
                        const bool is_on = is_toggleable(mod) && mod->enabled.load(std::memory_order_relaxed);
                        if (!searching && state.active_only && !is_on) continue;
                        if (is_on) ++group_active;
                        group.push_back(mod);
                    }
                    if (group.empty()) continue;

                    // Category section header
                    if (total_shown > 0) ImGui::Dummy({0.f, 6.f});
                    const ImVec2 hdr = ImGui::GetCursorScreenPos();
                    const float avail_w = ImGui::GetContentRegionAvail().x;
                    icon(draw, cat.glyph, ImVec2(hdr.x + 8.f, hdr.y + 9.f), group_active > 0 ? accent_hover : muted, 12.f, cat.codepoint);
                    draw->AddText(bold, 12.f, ImVec2(hdr.x + 22.f, hdr.y + 2.f), secondary, cat.label);

                    char stat[24]{};
                    std::snprintf(stat, sizeof(stat), "%d / %zu", group_active, group.size());
                    const ImVec2 stat_sz = regular->CalcTextSizeA(11.5f, FLT_MAX, 0.f, stat);
                    draw->AddText(regular, 11.5f, ImVec2(hdr.x + avail_w - stat_sz.x - 2.f, hdr.y + 2.5f),
                        group_active > 0 ? accent_hover : muted, stat);

                    const float label_end = hdr.x + 22.f + bold->CalcTextSizeA(12.f, FLT_MAX, 0.f, cat.label).x + 10.f;
                    const float line_end = hdr.x + avail_w - stat_sz.x - 12.f;
                    if (line_end > label_end + 8.f)
                        draw->AddLine(ImVec2(label_end, hdr.y + 9.f), ImVec2(line_end, hdr.y + 9.f), ws::hairline);

                    ImGui::Dummy({avail_w, 22.f});

                    for (auto* mod : group)
                    {
                        render_module_row(mod, highlighted == mod);
                        ++total_shown;
                    }
                }

                if (total_shown == 0)
                {
                    const ImVec2 p = ImGui::GetCursorScreenPos();
                    const float avail_w = ImGui::GetContentRegionAvail().x;
                    const float cy = p.y + std::min(120.f, std::max(40.f, list_h * 0.35f));
                    const char* msg = searching ? "No modules match your search"
                        : (state.active_only ? "No active modules in this view" : "No modules available");
                    const ImVec2 msz = regular->CalcTextSizeA(14.f, FLT_MAX, 0.f, msg);
                    draw->AddText(regular, 14.f, ImVec2(p.x + (avail_w - msz.x) * 0.5f, cy), muted, msg);
                }
            }
            ImGui::EndChild();
            ImGui::PopStyleVar();
        }
        ImGui::EndChild();
        ImGui::PopStyleColor();
        ImGui::PopStyleVar();
    }

    void render_inspector_empty(float width, float height)
    {
        auto* draw = ImGui::GetWindowDrawList();
        ImFont* bold = gui::ui_bold_font ? gui::ui_bold_font : ImGui::GetFont();
        ImFont* regular = gui::ui_font ? gui::ui_font : ImGui::GetFont();
        const ImVec2 top = ImGui::GetCursorScreenPos();

        // Subtle console overview hero card
        const ImVec2 hero_min = top;
        const ImVec2 hero_max(top.x + width, top.y + 114.f);
        draw->AddRectFilled(hero_min, hero_max, ws::card_bg, 9.f);
        draw->AddRect(hero_min, hero_max, ws::hairline, 9.f);

        gui::brand_mark::draw_badge(draw, ImVec2(hero_min.x + 30.f, hero_min.y + 34.f), 15.f, accent, accent_hover);
        draw->AddText(bold, 15.5f, ImVec2(hero_min.x + 56.f, hero_min.y + 18.f), primary, "Module Inspector");
        draw->AddText(regular, 12.5f, ImVec2(hero_min.x + 56.f, hero_min.y + 39.f), muted,
            "Select any module to configure parameters.");

        // 3 stat tiles
        const int active_n = count_active_modules();
        const int total_n = static_cast<int>(state.visible_modules.size());
        const int bound_n = count_bound_modules();
        struct stat_tile { const char* name; int value; bool accent_lit; };
        const stat_tile tiles[]{
            { "ACTIVE", active_n, active_n > 0 },
            { "MODULES", total_n, false },
            { "BOUND", bound_n, false },
        };
        const float tile_w = (width - 36.f) / 3.f;
        for (int i = 0; i < 3; ++i)
        {
            const ImVec2 tmin(hero_min.x + 12.f + i * (tile_w + 6.f), hero_min.y + 66.f);
            const ImVec2 tmax(tmin.x + tile_w, hero_max.y - 10.f);
            draw->AddRectFilled(tmin, tmax, IM_COL32(12, 12, 16, 255), 6.f);
            draw->AddRect(tmin, tmax, tiles[i].accent_lit ? alpha(accent, 0.34f) : ws::hairline, 6.f);
            char num[16]{};
            std::snprintf(num, sizeof(num), "%d", tiles[i].value);
            draw->AddText(bold, 13.5f, ImVec2(tmin.x + 9.f, tmin.y + 4.f),
                tiles[i].accent_lit ? accent_hover : primary, num);
            draw->AddText(regular, 10.5f, ImVec2(tmin.x + 9.f, tmin.y + 20.f), muted, tiles[i].name);
        }

        ImGui::SetCursorScreenPos(ImVec2(top.x, hero_max.y + 14.f));

        // Active modules quick-jump list
        draw->AddText(bold, 12.f, ImGui::GetCursorScreenPos(), secondary, "ACTIVE MODULES");
        ImGui::Dummy({width, 20.f});

        const float list_h = std::max(60.f, height - (ImGui::GetCursorScreenPos().y - top.y) - 96.f);
        ImGui::PushStyleVar(ImGuiStyleVar_ItemSpacing, ImVec2(0.f, 5.f));
        if (ImGui::BeginChild("##active_quick_list", {width, list_h}, ImGuiChildFlags_None,
            ImGuiWindowFlags_NoScrollbar | ImGuiWindowFlags_NoScrollWithMouse))
        {
            smooth_scroll(false);
            auto* ldraw = ImGui::GetWindowDrawList();
            int shown = 0;
            for (auto* mod : state.visible_modules)
            {
                if (!is_toggleable(mod) || !mod->enabled.load(std::memory_order_relaxed)) continue;
                ++shown;
                ImGui::PushID(mod->get_id());
                const ImVec2 p = ImGui::GetCursorScreenPos();
                const float rw = ImGui::GetContentRegionAvail().x;
                const ImVec2 rmax(p.x + rw, p.y + 34.f);
                if (ImGui::InvisibleButton("##jump_active", {rw, 34.f}))
                    select_module(mod);
                const bool hov = ImGui::IsItemHovered();
                if (hov) ImGui::SetMouseCursor(ImGuiMouseCursor_Hand);
                ldraw->AddRectFilled(p, rmax, hov ? ws::card_hover_bg : ws::card_bg, 6.f);
                ldraw->AddRect(p, rmax, hov ? alpha(accent, 0.36f) : ws::hairline, 6.f);
                ldraw->AddCircleFilled(ImVec2(p.x + 12.f, p.y + 17.f), 2.8f, accent_hover, 10);
                const std::string title = truncate_text(bold, 13.5f, title_case(mod->get_name()).c_str(), rw - 88.f);
                ldraw->AddText(bold, 13.5f, ImVec2(p.x + 22.f, p.y + 9.5f), primary, title.c_str());
                const char* cat = category_label(category_of(*mod));
                const ImVec2 csz = regular->CalcTextSizeA(11.5f, FLT_MAX, 0.f, cat);
                ldraw->AddText(regular, 11.5f, ImVec2(rmax.x - csz.x - 10.f, p.y + 10.5f), muted, cat);
                ImGui::PopID();
            }
            if (shown == 0)
            {
                const ImVec2 p = ImGui::GetCursorScreenPos();
                ldraw->AddText(regular, 13.f, ImVec2(p.x + 2.f, p.y + 4.f), muted, "No modules enabled right now.");
            }
        }
        ImGui::EndChild();
        ImGui::PopStyleVar();

        // Compact keyboard reference footer
        const ImVec2 kmin(top.x, top.y + height - 78.f);
        const ImVec2 kmax(top.x + width, top.y + height);
        if (kmin.y > hero_max.y + 40.f)
        {
            draw->AddRectFilled(kmin, kmax, IM_COL32(11, 11, 15, 255), 8.f);
            draw->AddRect(kmin, kmax, ws::hairline, 8.f);
            draw->AddText(bold, 11.5f, ImVec2(kmin.x + 12.f, kmin.y + 9.f), secondary, "SHORTCUTS");
            draw->AddText(regular, 12.f, ImVec2(kmin.x + 12.f, kmin.y + 29.f), muted, "/   Focus search     Tab   Autocomplete");
            draw->AddText(regular, 12.f, ImVec2(kmin.x + 12.f, kmin.y + 49.f), muted, "Enter   Open match   Esc   Clear / Close");
        }
    }

    void render_inspector(float width, float height, bool compact_mode)
    {
        state.inspector_fade = gui::approach(state.inspector_fade, 1.f, 18.f);
        const ImVec2 panel_pos = ImGui::GetCursorScreenPos();
        const ImVec2 panel_max(panel_pos.x + width, panel_pos.y + height);
        auto* shell_draw = ImGui::GetWindowDrawList();
        shell_draw->AddRectFilled(panel_pos, panel_max, ws::rail_bg, 9.f);
        shell_draw->AddRect(panel_pos, panel_max, ws::hairline, 9.f);

        ImGui::SetCursorScreenPos(ImVec2(panel_pos.x + 14.f, panel_pos.y + 14.f));
        const float inner_w = std::max(1.f, width - 28.f);
        const float inner_h = std::max(1.f, height - 28.f);

        ImGui::PushStyleVar(ImGuiStyleVar_WindowPadding, ImVec2(0.f, 0.f));
        ImGui::PushStyleVar(ImGuiStyleVar_Alpha, ImGui::GetStyle().Alpha * std::max(0.15f, state.inspector_fade));
        ImGui::PushStyleColor(ImGuiCol_ChildBg, IM_COL32(0, 0, 0, 0));

        if (ImGui::BeginChild("##module_inspector", {inner_w, inner_h}, ImGuiChildFlags_None,
            ImGuiWindowFlags_NoScrollbar | ImGuiWindowFlags_NoScrollWithMouse))
        {
            if (!state.selected)
            {
                render_inspector_empty(inner_w, inner_h);
            }
            else
            {
                modules::module* module = state.selected;
                auto* draw = ImGui::GetWindowDrawList();
                ImFont* bold = gui::ui_bold_font ? gui::ui_bold_font : ImGui::GetFont();
                ImFont* regular = gui::ui_font ? gui::ui_font : ImGui::GetFont();
                const ImVec2 top = ImGui::GetCursorScreenPos();

                // Optional back button on compact screens
                float y_cursor = top.y;
                if (compact_mode)
                {
                    if (gui::action_button("< Back to modules", {148.f, 28.f}, gui::action_tone::neutral))
                        state.compact_inspector = false;
                    ImGui::Dummy({0.f, 6.f});
                    y_cursor = ImGui::GetCursorScreenPos().y;
                }

                // Category eyebrow + close inspector button
                const char* cat_name = category_label(category_of(*module));
                draw->AddText(bold, 11.5f, ImVec2(top.x, y_cursor + 2.f), accent_hover, cat_name);

                const ImVec2 close_min(top.x + inner_w - 24.f, y_cursor - 2.f);
                const ImVec2 close_max(top.x + inner_w, y_cursor + 22.f);
                ImGui::SetCursorScreenPos(close_min);
                if (ImGui::InvisibleButton("##close_inspector", {24.f, 24.f}))
                    select_module(nullptr);
                const bool close_hov = ImGui::IsItemHovered();
                if (close_hov) ImGui::SetMouseCursor(ImGuiMouseCursor_Hand);
                if (close_hov)
                    draw->AddRectFilled(close_min, close_max, IM_COL32(255, 255, 255, 14), 5.f);
                gui::control_draw::close_icon(draw, ImVec2((close_min.x + close_max.x) * 0.5f, (close_min.y + close_max.y) * 0.5f),
                    close_hov ? primary : muted);

                // Module title + description
                const std::string name = title_case(module->get_name());
                draw->AddText(bold, 19.f, ImVec2(top.x, y_cursor + 20.f), primary, name.c_str());

                const char* desc = gui::module_description(module->get_name());
                const ImVec2 desc_sz = regular->CalcTextSizeA(13.f, FLT_MAX, inner_w, desc);
                draw->AddText(regular, 13.f, ImVec2(top.x, y_cursor + 44.f), muted, desc, nullptr, inner_w);
                y_cursor += 50.f + desc_sz.y + 6.f;

                // Action bar card: Status toggle + Keybind selector
                const bool toggleable = is_toggleable(module);
                const bool keybindable = module->supports_keybind();
                if (toggleable || keybindable)
                {
                    const float card_h = (toggleable ? 38.f : 0.f) + (keybindable ? 38.f : 0.f) + (toggleable && keybindable ? 1.f : 0.f);
                    const ImVec2 cmin(top.x, y_cursor);
                    const ImVec2 cmax(top.x + inner_w, y_cursor + card_h);
                    draw->AddRectFilled(cmin, cmax, ws::card_bg, 8.f);
                    draw->AddRect(cmin, cmax, ws::hairline, 8.f);

                    float row_y = cmin.y;
                    if (toggleable)
                    {
                        const bool is_on = module->enabled.load(std::memory_order_relaxed);
                        ImGui::SetCursorScreenPos(ImVec2(cmin.x, row_y));
                        if (ImGui::InvisibleButton("##insp_toggle", {inner_w, 38.f}))
                            module->toggle_enabled();
                        const bool hov = ImGui::IsItemHovered();
                        if (hov) ImGui::SetMouseCursor(ImGuiMouseCursor_Hand);

                        auto* storage = ImGui::GetStateStorage();
                        const auto tid = ImGui::GetID("##insp_en");
                        const float lvl = gui::approach(storage->GetFloat(tid, is_on ? 1.f : 0.f), is_on ? 1.f : 0.f, 20.f);
                        storage->SetFloat(tid, lvl);

                        draw->AddText(bold, 13.5f, ImVec2(cmin.x + 12.f, row_y + 11.f),
                            is_on ? primary : secondary, is_on ? "Enabled" : "Disabled");
                        draw_toggle_pill(draw, ImVec2(cmax.x - 12.f, row_y + 19.f), lvl, hov);
                        row_y += 38.f;
                        if (keybindable)
                        {
                            draw->AddLine(ImVec2(cmin.x + 10.f, row_y), ImVec2(cmax.x - 10.f, row_y), ws::hairline);
                            row_y += 1.f;
                        }
                    }

                    if (keybindable)
                    {
                        const bool unbound = !module->get_keybind() && !module->is_keybind_capture_active() && !is_click_gui(module);
                        const float bind_w = unbound ? 64.f : std::min(118.f, inner_w * 0.48f);
                        const float bind_h = unbound ? 21.f : 28.f;
                        draw->AddText(regular, 13.5f, ImVec2(cmin.x + 12.f, row_y + 11.f), secondary, "Keybind");
                        ImGui::SetCursorScreenPos(ImVec2(cmax.x - bind_w - 10.f, row_y + (38.f - bind_h) * 0.5f));
                        ImGui::PushStyleColor(ImGuiCol_Button, IM_COL32(28, 28, 36, 255));
                        ImGui::PushStyleColor(ImGuiCol_ButtonHovered, IM_COL32(42, 42, 54, 255));
                        ImGui::PushStyleColor(ImGuiCol_ButtonActive, IM_COL32(54, 54, 68, 255));
                        module->key_bind_selector(bind_w);
                        ImGui::PopStyleColor(3);
                    }

                    y_cursor = cmax.y + 12.f;
                }

                // Hairline separator before scrollable parameter area
                draw->AddLine(ImVec2(top.x, y_cursor), ImVec2(top.x + inner_w, y_cursor), ws::hairline);
                ImGui::SetCursorScreenPos(ImVec2(top.x, y_cursor + 10.f));

                const float opts_h = std::max(40.f, inner_h - (y_cursor + 10.f - top.y));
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

                if (ImGui::BeginChild("##inspector_options", {inner_w, opts_h}, ImGuiChildFlags_None,
                    ImGuiWindowFlags_NoScrollbar | ImGuiWindowFlags_NoScrollWithMouse))
                {
                    const bool reset_inspector_scroll = state.scroll_inspector_module != module;
                    if (reset_inspector_scroll)
                        state.scroll_inspector_module = module;
                    smooth_scroll(false, reset_inspector_scroll);
                    gui::typography::scoped_font opt_font(gui::ui_font, 14.5f);

                    if (const char* warning = module_conflict_warning(module))
                        gui::conflict_banner("Module Notice", warning);

                    if (auto* preview = dynamic_cast<modules::player_esp*>(module);
                        preview && ImGui::GetContentRegionAvail().x >= 220.f)
                    {
                        const ImVec2 p_at = ImGui::GetCursorScreenPos();
                        render_player_preview(p_at, *preview);
                        ImGui::SetCursorScreenPos(p_at);
                        ImGui::Dummy({ImGui::GetContentRegionAvail().x, 434.f});
                    }

                    if (has_settings_panel(module))
                    {
                        ImGui::PushItemWidth(-1.f);
                        module->render_options();
                        ImGui::PopItemWidth();
                    }
                    else
                    {
                        const ImVec2 nmin = ImGui::GetCursorScreenPos();
                        const float nw = ImGui::GetContentRegionAvail().x;
                        const ImVec2 nmax(nmin.x + nw, nmin.y + 62.f);
                        auto* odraw = ImGui::GetWindowDrawList();
                        odraw->AddRectFilled(nmin, nmax, ws::card_bg, 8.f);
                        odraw->AddRect(nmin, nmax, ws::hairline, 8.f);
                        odraw->AddText(regular, 13.f, ImVec2(nmin.x + 12.f, nmin.y + 14.f), muted,
                            "No additional parameters for this module.\nToggle it above or assign a keybind.", nullptr, nw - 24.f);
                        ImGui::Dummy({nw, 66.f});
                    }
                    ImGui::Dummy({0.f, 8.f});
                }
                ImGui::EndChild();
                ImGui::PopStyleColor(8);
                ImGui::PopStyleVar(2);
            }
        }
        ImGui::EndChild();
        ImGui::PopStyleColor();
        ImGui::PopStyleVar(2);
    }

    void render_console_body(ImVec2 origin, float width, float height, const gui::grim::page_callbacks& callbacks)
    {
        state.page_fade = gui::approach(state.page_fade, 1.f, 20.f);
        ImGui::PushStyleVar(ImGuiStyleVar_Alpha, ImGui::GetStyle().Alpha * std::max(0.2f, state.page_fade));

        constexpr float pad = 16.f;
        const ImVec2 body_pos(origin.x + pad, origin.y + pad);
        const float body_w = std::max(1.f, width - pad * 2.f);
        const float body_h = std::max(1.f, height - pad * 2.f);
        ImGui::SetCursorScreenPos(body_pos);

        if (state.current == nav_page::modules)
        {
            const bool compact = body_w < 680.f;
            if (compact)
            {
                if (state.selected && state.compact_inspector)
                    render_inspector(body_w, body_h, true);
                else
                    render_module_browser(body_w, body_h);
            }
            else
            {
                constexpr float split_gap = 14.f;
                const float inspector_w = std::clamp(std::floor(body_w * 0.41f), 320.f, 420.f);
                const float browser_w = std::max(220.f, body_w - inspector_w - split_gap);

                render_module_browser(browser_w, body_h);
                ImGui::SetCursorScreenPos(ImVec2(body_pos.x + browser_w + split_gap, body_pos.y));
                render_inspector(inspector_w, body_h, false);
            }
        }
        else
        {
            ImGui::PushID(static_cast<int>(state.current));
            ImGui::PushStyleVar(ImGuiStyleVar_WindowPadding, ImVec2(0.f, 0.f));
            ImGui::PushStyleColor(ImGuiCol_ChildBg, IM_COL32(0, 0, 0, 0));
            if (ImGui::BeginChild("##console_workspace_body", {body_w, body_h}, ImGuiChildFlags_None,
                ImGuiWindowFlags_NoScrollbar | ImGuiWindowFlags_NoScrollWithMouse))
            {
                switch (state.current)
                {
                case nav_page::configs:
                    if (callbacks.configs) callbacks.configs();
                    break;
                case nav_page::keybinds:
                    gui::keybinds_page::render();
                    break;
                case nav_page::appearance:
                    gui::render_theme_selection();
                    break;
                case nav_page::friends:
                    if (callbacks.friends) callbacks.friends();
                    break;
                default:
                    break;
                }
            }
            ImGui::EndChild();
            ImGui::PopStyleColor();
            ImGui::PopStyleVar();
            ImGui::PopID();
        }

        ImGui::PopStyleVar();
    }

    void render_shell(const ImGuiViewport& viewport, const gui::grim::page_callbacks& callbacks)
    {
        const int frame = ImGui::GetFrameCount();
        if (state.shell_frame != frame - 1) state.entrance = 0.f;
        state.shell_frame = frame;
        state.entrance = gui::approach(state.entrance, 1.f, 18.f);

        const float eased = state.entrance * state.entrance * (3.f - 2.f * state.entrance);
        const float rise = std::round(14.f * (1.f - eased));

        const float shell_w = std::clamp(viewport.WorkSize.x - 2.f * shell_margin, 320.f, 1140.f);
        const float shell_h = std::clamp(viewport.WorkSize.y - 2.f * shell_margin, 240.f, 710.f);
        const ImVec2 center = viewport.GetWorkCenter();
        const ImVec2 shell_pos(
            std::floor(center.x - shell_w * 0.5f),
            std::floor(center.y - shell_h * 0.5f + rise));

        ImGui::SetNextWindowPos(shell_pos, ImGuiCond_Always);
        ImGui::SetNextWindowSize({shell_w, shell_h}, ImGuiCond_Always);
        ImGui::PushStyleVar(ImGuiStyleVar_WindowPadding, ImVec2(0.f, 0.f));
        ImGui::PushStyleVar(ImGuiStyleVar_WindowRounding, shell_rounding);
        ImGui::PushStyleVar(ImGuiStyleVar_WindowBorderSize, 0.f);
        ImGui::PushStyleVar(ImGuiStyleVar_Alpha, std::max(0.05f, eased));
        ImGui::PushStyleColor(ImGuiCol_WindowBg, IM_COL32(0, 0, 0, 0));

        if (ImGui::Begin("##onestep_console", nullptr, shell_flags))
        {
            auto* draw = ImGui::GetWindowDrawList();
            const ImVec2 smin = ImGui::GetWindowPos();
            const ImVec2 smax(smin.x + shell_w, smin.y + shell_h);

            // Soft layered outer shadow & obsidian console body
            draw->AddRectFilled(ImVec2(smin.x - 2.f, smin.y + 4.f), ImVec2(smax.x + 2.f, smax.y + 8.f),
                IM_COL32(0, 0, 0, 96), shell_rounding + 2.f);
            draw->AddRectFilled(smin, smax, ws::shell_bg, shell_rounding);
            draw->AddRect(smin, smax, ws::hairline_strong, shell_rounding, 0, 1.f);

            // Subtle top-edge accent precision glint
            draw->AddLine(ImVec2(smin.x + 24.f, smin.y + 1.f), ImVec2(smin.x + 150.f, smin.y + 1.f),
                alpha(accent, 0.55f), 1.5f);

            const float rail_w = shell_w >= 620.f ? 66.f : 54.f;
            render_rail(draw, smin, rail_w, shell_h);

            const ImVec2 content_origin(smin.x + rail_w, smin.y);
            const float content_w = shell_w - rail_w;
            render_header(draw, content_origin, content_w);
            render_console_body(ImVec2(content_origin.x, content_origin.y + header_height),
                content_w, shell_h - header_height, callbacks);

            gui::keybinds_page::render_storage_consent();
        }
        ImGui::End();
        ImGui::PopStyleColor();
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
    accent = gui::get_dynamic_color();
    accent_hover = blend(accent, primary, 0.24f);

    const bool was_editing = gui::hud_layout_editor_active;
    const bool escape = ImGui::IsKeyPressed(ImGuiKey_Escape, false);
    const bool searching = state.search_active || state.search[0] != '\0';
    constexpr auto popup_flags = ImGuiPopupFlags_AnyPopupId | ImGuiPopupFlags_AnyPopupLevel;
    const bool had_popup = ImGui::IsPopupOpen(nullptr, popup_flags) ||
        (state.rendered_frame == ImGui::GetFrameCount() - 1 && state.had_popup);

    if (!state.selected || !is_click_gui(state.selected))
        gui::menu_key_scanning = false;

    const bool capturing = gui::menu_key_scanning || std::any_of(state.catalogue.begin(), state.catalogue.end(),
        [](const auto* module) { return module && module->is_keybind_capture_active(); });

    // Quick keyboard shortcut: '/' or Ctrl+F focuses module search when on Modules page
    if (!was_editing && !capturing && !had_popup && state.current == nav_page::modules &&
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
        gui::hud_editor::render(viewport);
        if (!gui::hud_layout_editor_active) state.current = nav_page::modules;
    }
    else
    {
        gui::hud_editor_active = false;
        auto* background = ImGui::GetBackgroundDrawList();
        const ImVec2 end{viewport->Pos.x + viewport->Size.x, viewport->Pos.y + viewport->Size.y};
        if (blurred_scene)
            background->AddImage(blurred_scene, viewport->Pos, end, {0, 1}, {1, 0}, IM_COL32(255, 255, 255, 255));
        background->AddRectFilled(viewport->Pos, end, IM_COL32(4, 4, 7, blurred_scene ? 112 : 84));

        if (state.current == nav_page::hud) state.current = nav_page::modules;
        render_shell(*viewport, callbacks);
    }

    const bool popup = ImGui::IsPopupOpen(nullptr, popup_flags);
    if (escape && !was_editing && !searching && !had_popup && !popup && !capturing)
    {
        gui::suppress_escape_until_release.store(true, std::memory_order_release);
        select_module(nullptr);
        gui::draw = false;
        ImGui::ClearActiveID();
    }
    state.had_popup = popup;
    state.rendered_frame = ImGui::GetFrameCount();
}
