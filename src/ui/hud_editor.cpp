#ifndef NOMINMAX
#define NOMINMAX
#endif
#include "hud_editor.hpp"
#include "themes_page.hpp"
#include "hud_editor_layout.hpp"
#include "workspace_style.hpp"
#include "../gui/gui.hpp"
#include "../gui/widgets.hpp"
#include "../gui/hud_settings.hpp"
#include "../gui/ui_state.hpp"
#include "../gui/ui_typography.hpp"
#include "../gui/control_draw.hpp"
#include "../gui/watermark_draw.hpp"
#include "../modules/core/module_registry.hpp"
#include "../modules/render/arraylist.hpp"
#include <algorithm>
#include <array>
#include <cfloat>
#include <cmath>
#include <cstdio>
#include <vector>

namespace
{
    namespace layout = gui::hud_editor_layout;
    namespace ws = gui::workspace_style;

    using gui::ui_state::performance;
    using gui::ui_state::overlay_count;
    using snapshot = std::array<gui::ui_state::hud_placement, overlay_count>;
    constexpr const char* ids[] = { "watermark", "arraylist", "performance", "coordinates" };
    constexpr const char* names[] = { "Watermark", "ArrayList", "FPS/BPS", "Coordinates" };
    int selected = 0, dragging = -1;
    bool grid = false, snap = true, restored = false;
    ImVec2 drag_offset{};
    struct edit_state
    {
        snapshot layout;
        module_settings::arraylist list;
    };
    std::vector<edit_state> history;
    constexpr const char* settings_id = "##hud_item_settings";

    snapshot capture()
    {
        auto result = gui::ui_state::get_preferences().hud_layout;
        result[0] = {gui::hud_pos_x, gui::hud_pos_y, gui::hud_scale};
        result[1] = {gui::arraylist_pos_x, gui::arraylist_pos_y, gui::arraylist_scale};
        for (int index = 0; index < overlay_count; ++index)
            if (auto* module = modules::find_module_by_id(ids[index])) result[index].visible = module->enabled;
        return result;
    }

    void apply(const snapshot& value)
    {
        gui::hud_pos_x = value[0].x; gui::hud_pos_y = value[0].y; gui::hud_scale = value[0].scale;
        gui::arraylist_pos_x = value[1].x; gui::arraylist_pos_y = value[1].y; gui::arraylist_scale = value[1].scale;
        gui::ui_state::get_preferences().hud_layout = value;
        for (int index = 0; index < overlay_count; ++index)
            if (auto* module = modules::find_module_by_id(ids[index])) module->enabled = value[index].visible;
    }

    void save()
    {
        auto& preferences = gui::ui_state::get_preferences();
        preferences.hud_layout = capture();
        preferences.has_hud_layout = true;
        gui::ui_state::mark_preferences_dirty();
    }

    void remember()
    {
        if (history.size() >= 32) history.erase(history.begin());
        history.push_back({capture(), gui::arraylist_settings});
    }

    void undo()
    {
        if (history.empty()) return;
        gui::arraylist_settings = history.back().list;
        apply(history.back().layout);
        history.pop_back();
        save();
        dragging = -1;
    }

    void reset_selected()
    {
        if (selected < performance && !modules::find_module_by_id(ids[selected])) return;
        remember();
        auto value = capture();
        const bool visible = value[selected].visible;
        value[selected] = gui::ui_state::preferences{}.hud_layout[selected];
        value[selected].visible = visible;
        apply(value);
        save();
    }

    void reset_all()
    {
        remember();
        auto value = capture();
        const auto defaults = gui::ui_state::preferences{}.hud_layout;
        for (int index = 0; index < overlay_count; ++index)
        {
            const bool visible = value[index].visible;
            value[index] = defaults[index];
            value[index].visible = visible;
        }
        apply(value);
        save();
        dragging = -1;
    }

    void set_scale(float scale)
    {
        if (selected < performance && !modules::find_module_by_id(ids[selected])) return;
        auto value = capture();
        scale = std::clamp(scale, .5f, 2.f);
        if (value[selected].scale == scale) return;
        value[selected].scale = scale;
        apply(value);
        save();
    }

    void set_position(int index, layout::point position, ImVec2 size, ImVec2 canvas)
    {
        position = layout::clamp(position, {size.x, size.y}, {canvas.x, canvas.y});
        if (index >= performance) {
            auto& placement = gui::ui_state::get_preferences().hud_layout[index];
            placement.x = std::max(8.f, canvas.x - position.x - size.x);
            placement.y = position.y / std::max(1.f, canvas.y - size.y);
        }
        if (index == 0) { gui::hud_pos_x = position.x; gui::hud_pos_y = position.y; }
        if (index == gui::ui_state::arraylist)
        {
            const float right = canvas.x - position.x - size.x;
            gui::arraylist_pos_x = position.x < right ? -std::max(4.f, position.x) : std::max(8.f, right);
            gui::arraylist_pos_y = position.y;
        }
        save();
    }

    void draw_editor_text(ImDrawList* draw, const ImVec2& position, float size, ImU32 color, const char* value, bool bold = false)
    {
        ImFont* font = bold ? gui::ui_bold_font : gui::ui_font;
        if (!font) font = ImGui::GetFont();
        draw->AddText(font, size, position, color, value);
    }

    bool dock_button(const char* id, const char* label, ImVec2 position, ImVec2 size,
        bool active = false, bool disabled = false, bool accent_primary = false, int status_dot = -1)
    {
        ImGui::SetCursorScreenPos(position);
        ImGui::BeginDisabled(disabled);
        const bool pressed = ImGui::InvisibleButton(id, size);
        const bool hovered = ImGui::IsItemHovered();
        const bool held = ImGui::IsItemActive();
        if (hovered && !disabled) ImGui::SetMouseCursor(ImGuiMouseCursor_Hand);

        const ImU32 acc = gui::themes_page::ui_accent();
        const ImVec2 max_p(position.x + size.x, position.y + size.y);
        ImDrawList* draw = ImGui::GetWindowDrawList();

        ImU32 fill = ws::card_bg;
        ImU32 border = ws::hairline;
        ImU32 text_col = disabled ? ws::text_muted : ws::text_secondary;

        if (accent_primary)
        {
            fill = ws::with_alpha(acc, held ? 0.34f : (hovered ? 0.26f : 0.18f));
            border = ws::with_alpha(acc, hovered ? 0.72f : 0.50f);
            text_col = ws::text_primary;
        }
        else if (active)
        {
            fill = ws::with_alpha(acc, held ? 0.24f : (hovered ? 0.18f : 0.13f));
            border = ws::with_alpha(acc, 0.48f);
            text_col = ws::text_primary;
        }
        else if (hovered && !disabled)
        {
            fill = ws::card_hover_bg;
            border = ws::hairline_strong;
            text_col = ws::text_primary;
        }

        draw->AddRectFilled(position, max_p, fill, 7.f);
        draw->AddRect(position, max_p, border, 7.f);

        ImVec2 text_min = position;
        if (status_dot >= 0 && size.x >= 72.f)
        {
            const ImVec2 dot_c(position.x + 12.f, position.y + size.y * 0.5f);
            draw->AddCircleFilled(dot_c, 2.8f, status_dot > 0 ? acc : ws::text_muted, 10);
            text_min.x += 12.f;
        }

        ImFont* font = (active || accent_primary) && gui::ui_bold_font ? gui::ui_bold_font
            : (gui::ui_font ? gui::ui_font : ImGui::GetFont());
        gui::control_draw::centered_label(draw, font, size.x < 80.f ? 15.f : 17.f, text_min, max_p, text_col, label, ImVec2(4.f, 2.f));
        ImGui::EndDisabled();
        return pressed;
    }

    bool settings_row(const char* label, ImU32 color, bool trash = false)
    {
        const auto p = ImGui::GetCursorScreenPos();
        const float width = ImGui::GetContentRegionAvail().x;
        const bool pressed = ImGui::InvisibleButton(label, {width, 36.f});
        auto* draw = ImGui::GetWindowDrawList();
        if (ImGui::IsItemHovered())
        {
            ImGui::SetMouseCursor(ImGuiMouseCursor_Hand);
            draw->AddRectFilled(p, {p.x + width, p.y + 36}, ws::with_alpha(color, .09f), 7.f);
        }
        draw_editor_text(draw, {p.x + gui::option_inset, p.y + 10}, 15, color, label);
        if (trash) gui::control_draw::trash_icon(draw, {p.x + width - 15, p.y + 18}, color);
        return pressed;
    }

    void item_settings(ImVec2 canvas)
    {
        if (!ImGui::IsPopupOpen(settings_id)) return;
        const ImU32 accent = gui::themes_page::ui_accent();
        ImGui::PushStyleVar(ImGuiStyleVar_WindowPadding, {10, 10});
        ImGui::PushStyleVar(ImGuiStyleVar_ItemSpacing, {0, 3});
        ImGui::PushStyleVar(ImGuiStyleVar_PopupRounding, 14.f);
        ImGui::PushStyleVar(ImGuiStyleVar_PopupBorderSize, 1.f);
        ImGui::PushStyleColor(ImGuiCol_PopupBg, IM_COL32(14, 14, 19, 246));
        ImGui::PushStyleColor(ImGuiCol_Border, ws::hairline_strong);
        ImGui::PushStyleColor(ImGuiCol_SliderGrabActive, accent);
        ImGui::PushStyleColor(ImGuiCol_CheckMark, accent);
        ImGui::SetNextWindowSize({std::clamp(canvas.x - 20.f, 160.f, 242.f), 0});
        ImGui::SetNextWindowSizeConstraints({0, 0}, {FLT_MAX, std::max(64.f, canvas.y - 24.f)});
        if (ImGui::BeginPopup(settings_id, ImGuiWindowFlags_NoMove))
        {
            ImGui::PushID(selected);
            const auto p = ImGui::GetCursorScreenPos();
            draw_editor_text(ImGui::GetWindowDrawList(), {p.x + gui::option_inset, p.y + 6},
                17, ws::text_primary, names[selected], true);
            ImGui::Dummy({1, 30});
            const auto current = capture()[selected];
            int percent = int(std::lround(current.scale * 100.f));
            const bool changed = gui::option_slider("Size", &percent, 50, 200, "%d%%");
            if (ImGui::IsItemActivated()) remember();
            if (changed) set_scale(percent * .01f);

            if (selected == 1)
            {
                auto list = gui::arraylist_settings;
                int opacity = int(std::lround(list.bg_opacity * 100.f));
                const bool background = gui::option_slider("Background", &opacity, 20, 100, "%d%%");
                if (ImGui::IsItemActivated()) remember();
                if (background) list.bg_opacity = opacity * .01f;
                const bool keys = gui::option_toggle("Show keybinds", &list.show_keybinds);
                const bool shadow = gui::option_toggle("Text shadow", &list.text_shadow);
                if (keys || shadow) remember();
                if (keys || shadow || background)
                {
                    gui::arraylist_settings = list;
                    save();
                }
            }

            ImGui::Separator();
            if (settings_row("Reset position and size", ws::text_secondary)) reset_selected();
            if (settings_row(current.visible ? "Remove" : "Show on HUD",
                current.visible ? ws::danger_col : ws::text_primary, current.visible))
            {
                remember();
                if (auto* module = modules::find_module_by_id(ids[selected])) module->toggle_enabled();
                else gui::ui_state::get_preferences().hud_layout[selected].visible = !current.visible;
                save();
                ImGui::CloseCurrentPopup();
            }
            ImGui::PopID();
            ImGui::EndPopup();
        }
        ImGui::PopStyleColor(4);
        ImGui::PopStyleVar(4);
    }
}

void gui::hud_editor::restore_saved_layout()
{
    if (restored || !modules::find_module_by_id(ids[0]) || !modules::find_module_by_id(ids[1])) return;
    restored = true;
    const auto& preferences = gui::ui_state::get_preferences();
    if (preferences.has_hud_layout) apply(preferences.hud_layout);
}

void gui::hud_editor::close()
{
    dragging = -1;
    gui::hud_layout_editor_active = false;
    gui::hud_editor_active = false;
}

void gui::hud_editor::render(const ImGuiViewport* viewport)
{
    if (!viewport || viewport->Size.x < 1 || viewport->Size.y < 1) return;
    restore_saved_layout();
    if (ImGui::GetIO().KeyCtrl && !ImGui::IsMouseDown(ImGuiMouseButton_Left) && ImGui::IsKeyPressed(ImGuiKey_Z, false)) undo();

    const ImVec2 canvas = viewport->Size, origin = viewport->Pos;
    static bool options = false;
    const float toolbar_width = std::clamp(canvas.x - 24.f, 80.f, 442.f);
    const float toolbar_height = options ? 148.f : 56.f;
    bool open_settings = false;
    const ImVec2 toolbar(std::floor(origin.x + (canvas.x - toolbar_width) * 0.5f),
        std::floor(origin.y + std::max(0.f, canvas.y - toolbar_height - 16.f)));
    const ImVec2 toolbar_max(toolbar.x + toolbar_width, toolbar.y + toolbar_height);

    ImGui::SetNextWindowPos(origin);
    ImGui::SetNextWindowSize(canvas);
    ImGui::SetNextWindowBgAlpha(0.f);
    ImGui::PushStyleVar(ImGuiStyleVar_WindowPadding, ImVec2(0.f, 0.f));
    ImGui::PushStyleVar(ImGuiStyleVar_WindowBorderSize, 0.f);

    if (ImGui::Begin("##HudLayoutEditor", nullptr, ImGuiWindowFlags_NoDecoration | ImGuiWindowFlags_NoSavedSettings |
        ImGuiWindowFlags_NoMove | ImGuiWindowFlags_NoScrollbar | ImGuiWindowFlags_NoScrollWithMouse))
    {
        ImDrawList* draw = ImGui::GetWindowDrawList();
        const ImU32 accent = gui::themes_page::ui_accent();
        const ImVec4 acc_v = gui::themes_page::ui_accent().Value;

        // Subtle studio dim scrim over game world
        draw->AddRectFilled(origin, ImVec2(origin.x + canvas.x, origin.y + canvas.y), IM_COL32(4, 4, 6, 32));
        if (grid)
        {
            for (float y = 8.f; y < canvas.y; y += 16.f)
                for (float x = 8.f; x < canvas.x; x += 16.f)
                    draw->AddCircleFilled(ImVec2(origin.x + x, origin.y + y), 0.7f, IM_COL32(255, 255, 255, 28), 4);
        }

        struct item { ImVec2 position{}, size{}; int first = 0, last = 0; modules::module* module = nullptr; };
        std::array<item, overlay_count> items{};

        // Capture actual drawing bounds once without substituting mock shapes.
        for (int index = 0; index < overlay_count; ++index)
        {
            auto& item = items[index];
            item.module = modules::find_module_by_id(ids[index]);
            item.first = draw->VtxBuffer.Size;
            if (index >= performance)
                draw_stat(index, draw, canvas, {}, item.position, item.size);
            else if (!item.module) continue;
            if (index == 0)
            {
                item.size = gui::watermark_draw::size();
                item.position = {gui::hud_pos_x, gui::hud_pos_y};
                gui::watermark_draw::draw(draw, item.position.x, item.position.y);
            }
            if (index == 1)
            {
                modules::arraylist::overlay_bounds bounds{};
                modules::arraylist::draw_overlay(draw, gui::arraylist_pos_x, gui::arraylist_pos_y, true, &bounds);
                item.position = {bounds.minimum_x, bounds.minimum_y};
                item.size = {bounds.width(), bounds.height()};
            }
            item.last = draw->VtxBuffer.Size;
        }

        for (int index = 0; index < overlay_count; ++index)
        {
            auto& item = items[index];
            if (item.size.x < 1 || item.size.y < 1) continue;
            const ImVec2 before = item.position;
            auto bounded = layout::clamp({before.x, before.y}, {item.size.x, item.size.y}, {canvas.x, canvas.y});
            item.position = {bounded.x, bounded.y};
            ImGui::SetCursorScreenPos(ImVec2(origin.x + item.position.x, origin.y + item.position.y));
            const ImVec2 mouse = ImGui::GetIO().MousePos;
            const bool over_toolbar = mouse.x >= toolbar.x && mouse.x <= toolbar_max.x && mouse.y >= toolbar.y && mouse.y <= toolbar_max.y;

            ImGui::PushID(index);
            ImGui::BeginDisabled(dragging < 0 && over_toolbar);
            ImGui::InvisibleButton("##move_overlay", item.size);
            const bool hovered = ImGui::IsItemHovered();
            if (dragging < 0 && ImGui::IsItemClicked(ImGuiMouseButton_Right))
            {
                selected = index;
                open_settings = true;
            }
            if (ImGui::IsItemActivated())
            {
                selected = index;
                dragging = index;
                remember();
                drag_offset = {mouse.x - origin.x - item.position.x, mouse.y - origin.y - item.position.y};
            }
            float guide_x = -1.f, guide_y = -1.f;
            if (ImGui::IsItemActive() && ImGui::IsMouseDragging(ImGuiMouseButton_Left))
            {
                std::vector<layout::rect> neighbours;
                for (int other = 0; other < overlay_count; ++other)
                    if (other != index && items[other].size.x > 0)
                        neighbours.push_back({items[other].position.x, items[other].position.y, items[other].size.x, items[other].size.y});
                const auto placed = layout::place({mouse.x - origin.x - drag_offset.x, mouse.y - origin.y - drag_offset.y},
                    {item.size.x, item.size.y}, {canvas.x, canvas.y}, snap, grid, neighbours, ImGui::GetIO().KeyAlt);
                item.position = {placed.position.x, placed.position.y};
                guide_x = placed.guide_x;
                guide_y = placed.guide_y;
            }
            if (dragging == index && !ImGui::IsMouseDown(ImGuiMouseButton_Left)) dragging = -1;
            ImGui::EndDisabled();
            ImGui::PopID();

            if (selected == index && dragging < 0 && !ImGui::IsPopupOpen(settings_id) && !ImGui::GetIO().KeyCtrl && !ImGui::GetIO().WantTextInput)
            {
                ImVec2 delta{};
                const float step = ImGui::GetIO().KeyShift ? 10.f : 1.f;
                if (ImGui::IsKeyPressed(ImGuiKey_LeftArrow)) delta.x -= step;
                if (ImGui::IsKeyPressed(ImGuiKey_RightArrow)) delta.x += step;
                if (ImGui::IsKeyPressed(ImGuiKey_UpArrow)) delta.y -= step;
                if (ImGui::IsKeyPressed(ImGuiKey_DownArrow)) delta.y += step;
                if (delta.x || delta.y)
                {
                    remember();
                    bounded = layout::clamp({item.position.x + delta.x, item.position.y + delta.y},
                        {item.size.x, item.size.y}, {canvas.x, canvas.y});
                    item.position = {bounded.x, bounded.y};
                }
            }

            if (item.position.x != before.x || item.position.y != before.y)
                set_position(index, {item.position.x, item.position.y}, item.size, canvas);

            const float dx = origin.x + item.position.x - before.x;
            const float dy = origin.y + item.position.y - before.y;
            for (int vertex = item.first; vertex < item.last; ++vertex)
            {
                auto& v = draw->VtxBuffer[vertex];
                v.pos.x += dx;
                v.pos.y += dy;
                if (item.module ? !item.module->enabled : !gui::ui_state::get_preferences().hud_layout[index].visible)
                {
                    const unsigned alpha_ch = (v.col & IM_COL32_A_MASK) >> IM_COL32_A_SHIFT;
                    v.col = (v.col & ~IM_COL32_A_MASK) | (static_cast<unsigned>(alpha_ch * 0.42f) << IM_COL32_A_SHIFT);
                }
            }

            const ImVec2 minimum(origin.x + item.position.x, origin.y + item.position.y);
            const ImVec2 bmin(minimum.x - 4.f, minimum.y - 4.f);
            const ImVec2 bmax(minimum.x + item.size.x + 4.f, minimum.y + item.size.y + 4.f);
            if (hovered || dragging == index || (selected == index && ImGui::IsPopupOpen(settings_id)))
            {
                draw->AddRect(bmin, bmax, selected == index ? ws::with_alpha(accent, 0.55f) : IM_COL32(255, 255, 255, 80), 12.f, 0, 1.f);
                if (hovered) ImGui::SetMouseCursor(ImGuiMouseCursor_ResizeAll);
            }

            if (guide_x >= 0.f)
            {
                const float gx = std::floor(origin.x + guide_x) + 0.5f;
                draw->AddLine(ImVec2(gx, origin.y), ImVec2(gx, origin.y + canvas.y),
                    ImGui::ColorConvertFloat4ToU32(ImVec4(acc_v.x, acc_v.y, acc_v.z, 0.72f)), 1.f);
                draw->AddCircleFilled(ImVec2(gx, minimum.y + item.size.y * 0.5f), 3.f, accent, 8);
            }
            if (guide_y >= 0.f)
            {
                const float gy = std::floor(origin.y + guide_y) + 0.5f;
                draw->AddLine(ImVec2(origin.x, gy), ImVec2(origin.x + canvas.x, gy),
                    ImGui::ColorConvertFloat4ToU32(ImVec4(acc_v.x, acc_v.y, acc_v.z, 0.72f)), 1.f);
                draw->AddCircleFilled(ImVec2(minimum.x + item.size.x * 0.5f, gy), 3.f, accent, 8);
            }

            if (dragging == index)
            {
                const float cx = std::floor(origin.x + canvas.x * 0.5f) + 0.5f;
                const float cy = std::floor(origin.y + canvas.y * 0.5f) + 0.5f;
                draw->AddLine(ImVec2(cx, origin.y), ImVec2(cx, origin.y + canvas.y), IM_COL32(255, 255, 255, 20), 1.f);
                draw->AddLine(ImVec2(origin.x, cy), ImVec2(origin.x + canvas.x, cy), IM_COL32(255, 255, 255, 20), 1.f);

                char coord[44]{};
                std::snprintf(coord, sizeof(coord), "%s  (%d, %d)", names[index],
                    static_cast<int>(std::round(item.position.x)), static_cast<int>(std::round(item.position.y)));
                ImFont* tag_font = gui::ui_bold_font ? gui::ui_bold_font : ImGui::GetFont();
                const ImVec2 tsz = tag_font->CalcTextSizeA(13.f, FLT_MAX, 0.f, coord);
                const float pill_w = tsz.x + 14.f;
                const float pill_h = 22.f;
                const float pill_x = std::clamp(minimum.x + (item.size.x - pill_w) * 0.5f,
                    origin.x + 8.f, origin.x + canvas.x - pill_w - 8.f);
                const float pill_y = minimum.y - pill_h - 10.f >= origin.y + 8.f
                    ? minimum.y - pill_h - 10.f : minimum.y + item.size.y + 10.f;
                draw->AddRectFilled(ImVec2(pill_x, pill_y), ImVec2(pill_x + pill_w, pill_y + pill_h), ws::shell_bg, 6.f);
                draw->AddRect(ImVec2(pill_x, pill_y), ImVec2(pill_x + pill_w, pill_y + pill_h), ws::with_alpha(accent, 0.72f), 6.f);
                draw->AddText(tag_font, 13.f, ImVec2(pill_x + 7.f, pill_y + (pill_h - tsz.y) * 0.5f), ws::text_primary, coord);
            }
        }

        if (open_settings) ImGui::OpenPopup(settings_id);
        item_settings(canvas);

        if (dragging < 0)
        {
            draw->AddRectFilled(toolbar, toolbar_max, ws::shell_bg, 14.f);
            draw->AddRect(toolbar, toolbar_max, ws::hairline_strong, 14.f);
            const float left = toolbar.x + 10.f, top = toolbar.y + 10.f;
            const float inner = toolbar_width - 20.f;
            const float action = std::min(84.f, (inner - 12.f) / 3.f);
            const float x = toolbar_max.x - 10.f - 3 * action - 12.f;
            if (x - left >= 138.f)
            {
                draw_editor_text(draw, {left + 6, top}, 16, ws::text_primary, "HUD Editor", true);
                draw_editor_text(draw, {left + 6, top + 19}, 13, ws::text_secondary, "Right-click to edit");
            }
            if (dock_button("##undo", "Undo", {x, top}, {action, 36}, false, history.empty())) undo();
            const bool toggle = dock_button("##options", options ? "Back" : "Options", {x + action + 6, top}, {action, 36}, options);
            if (dock_button("##done", "Done", {x + 2 * action + 12, top}, {action, 36}, false, false, true)) close();
            if (options)
            {
                const float half = (inner - 6.f) * .5f;
                if (dock_button("##grid", "Show grid", {left, top + 46}, {half, 36}, grid)) grid = !grid;
                if (dock_button("##snap", "Snap to edges", {left + half + 6, top + 46}, {half, 36}, snap)) snap = !snap;
                if (ImGui::IsItemHovered()) gui::typography::tooltip("Hold Alt to drag freely", gui::ui_font);
                if (dock_button("##reset_all", "Reset all overlays", {left, top + 92}, {inner, 36})) reset_all();
            }
            if (toggle) options = !options;
        }
    }
    ImGui::End();
    ImGui::PopStyleVar(2);
}
