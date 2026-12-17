#ifndef NOMINMAX
#define NOMINMAX
#endif
#include "hud_editor.hpp"
#include "hud_editor_layout.hpp"
#include "workspace_style.hpp"
#include "../gui/gui.hpp"
#include "../gui/hud_settings.hpp"
#include "../gui/ui_state.hpp"
#include "../gui/ui_typography.hpp"
#include "../gui/control_draw.hpp"
#include "../gui/watermark_draw.hpp"
#include "../modules/core/module_registry.hpp"
#include "../modules/render/arraylist.hpp"
#include "../modules/visual/spotify_hud.hpp"
#include "../modules/visual/target_hud.hpp"
#include "../modules/visual/potion_hud.hpp"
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

    constexpr int overlay_count = 5;
    using snapshot = std::array<gui::ui_state::hud_placement, overlay_count>;
    constexpr const char* ids[] = { "watermark", "arraylist", "spotify_hud", "target_hud", "potion_hud" };
    constexpr const char* names[] = { "Watermark", "ArrayList", "Spotify", "Target HUD", "Potion HUD" };
    int selected = 0, dragging = -1;
    bool grid = false, snap = true, restored = false;
    ImVec2 drag_offset{};
    std::vector<snapshot> history;

    modules::spotify_hud* spotify_module()
    {
        return dynamic_cast<modules::spotify_hud*>(modules::find_module_by_id(ids[2]));
    }
    modules::target_hud* target_module()
    {
        return dynamic_cast<modules::target_hud*>(modules::find_module_by_id(ids[3]));
    }
    modules::potion_hud* potion_module()
    {
        return dynamic_cast<modules::potion_hud*>(modules::find_module_by_id(ids[4]));
    }

    snapshot capture()
    {
        snapshot result{{ {gui::hud_pos_x, gui::hud_pos_y, gui::hud_scale},
            {gui::arraylist_pos_x, gui::arraylist_pos_y, gui::arraylist_scale}, {22, 60, 1.2f}, {360, 260, 1, false}, {18, 220, 1, false} }};
        if (auto* spotify = spotify_module()) { result[2].x = spotify->get_pos_x(); result[2].y = spotify->get_pos_y(); }
        if (auto* target = target_module())
        {
            const auto settings = target->get_settings();
            result[3].x = settings.position_x; result[3].y = settings.position_y; result[3].scale = settings.scale;
        }
        if (auto* potion = potion_module())
        {
            const auto settings = potion->get_settings();
            result[4].x = settings.pos_x; result[4].y = settings.pos_y; result[4].scale = settings.scale;
        }
        for (int index = 0; index < overlay_count; ++index)
            if (auto* module = modules::find_module_by_id(ids[index])) result[index].visible = module->enabled;
        return result;
    }

    void apply(const snapshot& value)
    {
        gui::hud_pos_x = value[0].x; gui::hud_pos_y = value[0].y; gui::hud_scale = value[0].scale;
        gui::arraylist_pos_x = value[1].x; gui::arraylist_pos_y = value[1].y; gui::arraylist_scale = value[1].scale;
        if (auto* spotify = spotify_module()) { spotify->set_pos_x(value[2].x); spotify->set_pos_y(value[2].y); }
        if (auto* target = target_module()) target->set_placement(value[3].x, value[3].y, value[3].scale);
        if (auto* potion = potion_module()) potion->set_placement(value[4].x, value[4].y, value[4].scale);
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
        history.push_back(capture());
    }

    void undo()
    {
        if (history.empty()) return;
        apply(history.back());
        history.pop_back();
        save();
        dragging = -1;
    }

    void reset_selected()
    {
        if (!modules::find_module_by_id(ids[selected])) return;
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
        if (selected == 2 || !modules::find_module_by_id(ids[selected])) return;
        auto value = capture();
        scale = std::clamp(scale, .5f, 2.f);
        if (value[selected].scale == scale) return;
        remember();
        value[selected].scale = scale;
        apply(value);
        save();
    }

    void set_position(int index, layout::point position, ImVec2 size, ImVec2 canvas)
    {
        position = layout::clamp(position, {size.x, size.y}, {canvas.x, canvas.y});
        if (index == 0) { gui::hud_pos_x = position.x; gui::hud_pos_y = position.y; }
        if (index == 1) { gui::arraylist_pos_x = std::max(8.f, canvas.x - position.x - size.x); gui::arraylist_pos_y = position.y; }
        if (index == 2) if (auto* spotify = spotify_module()) { spotify->set_pos_x(position.x); spotify->set_pos_y(position.y); }
        if (index == 3) if (auto* target = target_module()) target->set_placement(position.x, position.y, target->get_settings().scale);
        if (index == 4) if (auto* potion = potion_module()) potion->set_placement(position.x, position.y, potion->get_settings().scale);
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

        const ImU32 acc = gui::get_dynamic_color();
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
        gui::control_draw::centered_label(draw, font, 13.f, text_min, max_p, text_col, label, ImVec2(4.f, 2.f));
        ImGui::EndDisabled();
        return pressed;
    }

    void draw_corner_brackets(ImDrawList* draw, ImVec2 bmin, ImVec2 bmax, ImU32 color)
    {
        const float len = std::min({10.f, (bmax.x - bmin.x) * 0.28f, (bmax.y - bmin.y) * 0.28f});
        constexpr float thick = 1.8f;
        draw->AddLine(bmin, ImVec2(bmin.x + len, bmin.y), color, thick);
        draw->AddLine(bmin, ImVec2(bmin.x, bmin.y + len), color, thick);
        draw->AddLine(ImVec2(bmax.x, bmin.y), ImVec2(bmax.x - len, bmin.y), color, thick);
        draw->AddLine(ImVec2(bmax.x, bmin.y), ImVec2(bmax.x, bmin.y + len), color, thick);
        draw->AddLine(ImVec2(bmin.x, bmax.y), ImVec2(bmin.x + len, bmax.y), color, thick);
        draw->AddLine(ImVec2(bmin.x, bmax.y), ImVec2(bmin.x, bmax.y - len), color, thick);
        draw->AddLine(bmax, ImVec2(bmax.x - len, bmax.y), color, thick);
        draw->AddLine(bmax, ImVec2(bmax.x, bmax.y - len), color, thick);
    }
}

void gui::hud_editor::restore_saved_layout()
{
    if (restored || !modules::find_module_by_id(ids[2]) || !modules::find_module_by_id(ids[3]) || !modules::find_module_by_id(ids[4])) return;
    restored = true;
    const auto& preferences = gui::ui_state::get_preferences();
    if (preferences.has_hud_layout) apply(preferences.hud_layout);
}

void gui::hud_editor::close()
{
    dragging = -1;
    gui::hud_layout_editor_active = false;
    gui::hud_editor_active = false;
    gui::ui_state::flush_preferences(true);
}

void gui::hud_editor::render(const ImGuiViewport* viewport)
{
    if (!viewport || viewport->Size.x < 1 || viewport->Size.y < 1) return;
    restore_saved_layout();
    if (ImGui::IsKeyPressed(ImGuiKey_Escape, false)) { close(); return; }
    if (ImGui::GetIO().KeyCtrl && !ImGui::IsMouseDown(ImGuiMouseButton_Left) && ImGui::IsKeyPressed(ImGuiKey_Z, false)) undo();

    const ImVec2 canvas = viewport->Size, origin = viewport->Pos;
    const float toolbar_width = std::min(740.f, std::max(1.f, canvas.x - 24.f));
    const int element_columns = toolbar_width >= 560.f ? 5 : 2;
    const int control_columns = toolbar_width >= 560.f ? 7 : 4;
    const int element_rows = (overlay_count + element_columns - 1) / element_columns;
    const int control_rows = (7 + control_columns - 1) / control_columns;
    const float controls_top = 52.f + element_rows * 40.f;
    const float toolbar_height = controls_top + control_rows * 40.f + 12.f;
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
        const ImU32 accent = gui::get_dynamic_color();
        const ImVec4 acc_v = gui::get_dynamic_color().Value;

        // Subtle studio dim scrim over game world
        draw->AddRectFilled(origin, ImVec2(origin.x + canvas.x, origin.y + canvas.y), IM_COL32(4, 4, 6, 78));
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
            if (!item.module) continue;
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
            if (index == 2) if (auto* spotify = spotify_module())
            {
                const auto bounds = spotify->get_bounds(canvas.x, canvas.y);
                item.position = {bounds.x, bounds.y};
                item.size = {bounds.w, bounds.h};
                spotify->render_hud_preview(draw, item.position.x, item.position.y);
            }
            if (index == 3) if (auto* target = target_module())
            {
                const auto bounds = target->get_bounds(canvas.x, canvas.y);
                item.position = {bounds.x, bounds.y};
                item.size = {bounds.w, bounds.h};
                target->render_hud_preview(draw, item.position.x, item.position.y);
            }
            if (index == 4) if (auto* potion = potion_module())
            {
                const auto bounds = potion->get_bounds(canvas.x, canvas.y);
                item.position = {bounds.x, bounds.y};
                item.size = {bounds.w, bounds.h};
                potion->render_hud_preview(draw, item.position.x, item.position.y);
            }
            item.last = draw->VtxBuffer.Size;
        }

        for (int index = 0; index < overlay_count; ++index)
        {
            auto& item = items[index];
            if (!item.module || item.size.x < 1 || item.size.y < 1) continue;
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

            if (selected == index && dragging < 0 && !ImGui::GetIO().KeyCtrl && !ImGui::GetIO().WantTextInput)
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
                if (!item.module->enabled)
                {
                    const unsigned alpha_ch = (v.col & IM_COL32_A_MASK) >> IM_COL32_A_SHIFT;
                    v.col = (v.col & ~IM_COL32_A_MASK) | (static_cast<unsigned>(alpha_ch * 0.42f) << IM_COL32_A_SHIFT);
                }
            }

            const ImVec2 minimum(origin.x + item.position.x, origin.y + item.position.y);
            const ImVec2 bmin(minimum.x - 4.f, minimum.y - 4.f);
            const ImVec2 bmax(minimum.x + item.size.x + 4.f, minimum.y + item.size.y + 4.f);
            if (selected == index || hovered)
            {
                draw->AddRect(bmin, bmax, selected == index ? ws::with_alpha(accent, 0.55f) : IM_COL32(255, 255, 255, 80), 4.f, 0, 1.f);
                if (selected == index) draw_corner_brackets(draw, bmin, bmax, accent);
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
                const ImVec2 tsz = tag_font->CalcTextSizeA(11.5f, FLT_MAX, 0.f, coord);
                const float pill_w = tsz.x + 14.f;
                const float pill_h = 22.f;
                const float pill_x = std::clamp(minimum.x + (item.size.x - pill_w) * 0.5f,
                    origin.x + 8.f, origin.x + canvas.x - pill_w - 8.f);
                const float pill_y = minimum.y - pill_h - 10.f >= origin.y + 8.f
                    ? minimum.y - pill_h - 10.f : minimum.y + item.size.y + 10.f;
                draw->AddRectFilled(ImVec2(pill_x, pill_y), ImVec2(pill_x + pill_w, pill_y + pill_h), ws::shell_bg, 6.f);
                draw->AddRect(ImVec2(pill_x, pill_y), ImVec2(pill_x + pill_w, pill_y + pill_h), ws::with_alpha(accent, 0.72f), 6.f);
                draw->AddText(tag_font, 11.5f, ImVec2(pill_x + 7.f, pill_y + (pill_h - tsz.y) * 0.5f), ws::text_primary, coord);
            }
        }

        // Fixed Obsidian Floating Dock drawn last so overlays can never cover it.
        draw->AddRectFilled(ImVec2(toolbar.x - 2.f, toolbar.y + 4.f), ImVec2(toolbar_max.x + 2.f, toolbar_max.y + 8.f),
            IM_COL32(0, 0, 0, 96), 14.f);
        draw->AddRectFilled(toolbar, toolbar_max, ws::shell_bg, 12.f);
        draw->AddRect(toolbar, toolbar_max, ws::hairline_strong, 12.f);
        draw->AddLine(ImVec2(toolbar.x + 20.f, toolbar.y + 1.f), ImVec2(toolbar.x + 136.f, toolbar.y + 1.f),
            ws::with_alpha(accent, 0.55f), 1.5f);

        draw_editor_text(draw, ImVec2(toolbar.x + 16.f, toolbar.y + 16.f), 14.5f, ws::text_primary, "HUD EDITOR", true);
        if (toolbar_width >= 560.f)
        {
            char position_str[48]{};
            std::snprintf(position_str, sizeof(position_str), "X %.0f   Y %.0f",
                items[selected].position.x, items[selected].position.y);
            ws::badge(draw, gui::ui_bold_font, 11.5f, ImVec2(toolbar.x + 126.f, toolbar.y + 24.f),
                position_str, ws::text_secondary, ws::card_bg, ws::hairline);
        }

        auto* selected_module = items[selected].module;
        if (dock_button("##reset_all", "Reset All", ImVec2(toolbar_max.x - 268.f, toolbar.y + 10.f), ImVec2(88.f, 30.f)))
            reset_all();
        if (ImGui::IsItemHovered()) ImGui::SetTooltip("%s", "Restore all HUD overlays to default positions");
        if (dock_button("##reset", "Reset", ImVec2(toolbar_max.x - 172.f, toolbar.y + 10.f), ImVec2(72.f, 30.f),
            false, !selected_module))
            reset_selected();
        if (dock_button("##done", "Done", ImVec2(toolbar_max.x - 92.f, toolbar.y + 10.f), ImVec2(76.f, 30.f),
            false, false, true))
            close();
        if (ImGui::IsItemHovered()) ImGui::SetTooltip("%s", "Esc: return to OneStep console");

        // Overlay selector pills
        const float element_width = std::max(1.f, (toolbar_width - 32.f - 8.f * (element_columns - 1)) / element_columns);
        for (int index = 0; index < overlay_count; ++index)
        {
            const int dot = items[index].module ? (items[index].module->enabled ? 1 : 0) : -1;
            if (dock_button(ids[index], names[index],
                ImVec2(toolbar.x + 16.f + (index % element_columns) * (element_width + 8.f),
                    toolbar.y + 50.f + (index / element_columns) * 40.f),
                ImVec2(element_width, 32.f), selected == index, !items[index].module, false, dot))
                selected = index;
        }

        // Bottom control actions
        const float slot = std::max(1.f, (toolbar_width - 32.f - 8.f * (control_columns - 1)) / control_columns);
        const ImVec2 button_size(slot, 32.f);
        auto location = [&](int column) {
            return ImVec2(toolbar.x + 16.f + (column % control_columns) * (slot + 8.f),
                toolbar.y + controls_top + (column / control_columns) * 40.f);
        };
        selected_module = items[selected].module;
        const bool scalable = selected != 2 && selected_module;
        const auto value = capture();
        const float scale = value[selected].scale;

        if (dock_button("##visible", selected_module && selected_module->enabled ? "Visible" : "Hidden",
            location(0), button_size, selected_module && selected_module->enabled, !selected_module))
        {
            remember();
            selected_module->toggle_enabled();
            save();
        }
        if (dock_button("##scale_down", "-", location(1), button_size, false, !scalable || scale <= .5f))
            set_scale(scale - .05f);
        char scale_text[24]{};
        std::snprintf(scale_text, sizeof(scale_text), "%.2fx", scale);
        dock_button("##scale_value", scale_text, location(2), button_size, false, true);
        if (dock_button("##scale_up", "+", location(3), button_size, false, !scalable || scale >= 2.f))
            set_scale(scale + .05f);
        if (dock_button("##grid", "Grid", location(4), button_size, grid)) grid = !grid;
        if (ImGui::IsItemHovered()) ImGui::SetTooltip("%s", "Show alignment dot grid");
        if (dock_button("##snap", "Snap", location(5), button_size, snap)) snap = !snap;
        if (ImGui::IsItemHovered()) ImGui::SetTooltip("%s", "Snap to edges and overlays (hold Alt for free drag)");
        if (dock_button("##undo", "Undo", location(6), button_size, false, history.empty())) undo();
        if (ImGui::IsItemHovered(ImGuiHoveredFlags_AllowWhenDisabled))
            ImGui::SetTooltip("%s", "Ctrl+Z: undo  /  Arrows: 1px  /  Shift+Arrows: 10px");
    }
    ImGui::End();
    ImGui::PopStyleVar(2);
}
