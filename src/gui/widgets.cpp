#ifndef NOMINMAX
#define NOMINMAX
#endif
#include "widgets.hpp"
#include "gui.hpp"
#include "ui_state.hpp"
#include "control_draw.hpp"
#include "popup_controls.hpp"
#include "../services/notifications/notification_service.hpp"
#include "../ui/notification_renderer.hpp"
#include <algorithm>
#include <cfloat>
#include <cmath>
#include <cstdio>
#include <cstring>
#include <type_traits>
#include <unordered_map>
#include <string>

namespace
{
    struct animation_state
    {
        float toggle = 0.0f;
        float hover = 0.0f;
        bool color_open = false;
        float color_popup = 0.0f;
    };

    std::unordered_map<ImGuiID, animation_state> animations;

    constexpr float option_inset = 10.0f;
    constexpr float option_right_gutter = 0.0f;
    constexpr float toggle_height = 36.0f;
    constexpr float slider_height = 48.0f;

    void draw_option_row(ImDrawList* draw, const ImVec2& start, float width, float height, float hover)
    {
        const ImVec2 end(start.x + width, start.y + height);
        if (hover > 0.01f)
        {
            draw->AddRectFilled(start, end,
                ImGui::GetColorU32(ImVec4(1.0f, 1.0f, 1.0f, 0.036f * hover)), 6.0f);
        }
        draw->AddLine(ImVec2(start.x + 8.0f, end.y),
            ImVec2(end.x - 8.0f, end.y),
            IM_COL32(255, 255, 255, 11));
    }

    gui::notification_ui::renderer notification_renderer;

    const char* visible_end(const char* label)
    {
        const char* marker = std::strstr(label, "##");
        return marker ? marker : label + std::strlen(label);
    }

    ImU32 with_alpha(const ImVec4& color, float alpha)
    {
        ImVec4 value = color;
        value.w *= alpha;
        return ImGui::GetColorU32(value);
    }

    void draw_text_right(ImDrawList* draw, ImFont* font, float size, const ImVec2& right,
        ImU32 color, const char* text)
    {
        const ImVec2 extent = font->CalcTextSizeA(size, FLT_MAX, 0.0f, text);
        draw->AddText(font, size, ImVec2(right.x - extent.x, right.y), color, text);
    }

    std::string fit_option_value(ImFont* font, float size, float width, const char* text)
    {
        if (!text || width <= 0.f) return {};
        if (font->CalcTextSizeA(size, FLT_MAX, 0.f, text).x <= width) return text;
        constexpr const char* ellipsis = "...";
        const float ellipsis_width = font->CalcTextSizeA(size, FLT_MAX, 0.f, ellipsis).x;
        if (width <= ellipsis_width) return {};
        const char* remaining = text;
        font->CalcTextSizeA(size, width - ellipsis_width, 0.f, text, nullptr, &remaining);
        return std::string(text, remaining) + ellipsis;
    }

    void draw_label_clipped(ImDrawList* draw, ImFont* font, float size, const ImVec2& position,
        float maximum_x, ImU32 color, const char* label)
    {
        const ImVec4 clip(position.x, position.y - 2.0f, maximum_x, position.y + size + 4.0f);
        const char* end = visible_end(label);
        const std::string fitted = fit_option_value(font, size, maximum_x - position.x, std::string(label, end).c_str());
        draw->AddText(font, size, position, color, fitted.c_str(), nullptr, 0.f, &clip);
    }

    void render_precision_slider(ImDrawList* draw, ImVec2 start, float width, float height, const char* label,
        const char* value, float hover, float low, float high, bool range)
    {
        const float left = start.x + option_inset;
        const float right = start.x + width - option_inset;
        const float y = start.y + height - 11.f;
        const auto accent = ImGui::GetStyleColorVec4(ImGuiCol_SliderGrabActive);
        auto* font = gui::ui_font ? gui::ui_font : ImGui::GetFont();
        auto* bold = gui::ui_bold_font ? gui::ui_bold_font : font;
        const float val_size = 13.0f;
        const auto fitted = fit_option_value(bold, val_size, right - left, value);
        const float value_width = bold->CalcTextSizeA(val_size, FLT_MAX, 0.f, fitted.c_str()).x;

        draw_option_row(draw, start, width, height, hover);
        draw_label_clipped(draw, font, 14.5f, {left, start.y + 6.f},
            right - value_width - 14.f,
            IM_COL32(226, 227, 236, 255), label);

        // Value readout chip
        const float val_y = start.y + 6.f;
        const ImVec2 chip_min(right - value_width - 10.f, val_y - 1.f);
        const ImVec2 chip_max(right, val_y + val_size + 3.f);
        draw->AddRectFilled(chip_min, chip_max,
            hover > 0.05f ? with_alpha(accent, 0.14f * hover) : IM_COL32(255, 255, 255, 8), 4.f);
        draw_text_right(draw, bold, val_size, {right - 5.f, val_y + 0.5f},
            hover > 0.05f ? with_alpha(accent, 1.f) : IM_COL32(180, 182, 196, 255), fitted.c_str());

        // Track
        const float a = left + (right - left) * low;
        const float b = left + (right - left) * high;
        draw->AddRectFilled({left, y - 1.5f}, {right, y + 1.5f}, IM_COL32(38, 39, 48, 255), 1.5f);
        if (b > a)
            draw->AddRectFilled({a, y - 1.5f}, {b, y + 1.5f}, with_alpha(accent, 0.94f), 1.5f);

        auto knob = [&](float x) {
            if (hover > 0.01f)
                draw->AddCircleFilled({x, y}, 7.5f, with_alpha(accent, 0.22f * hover), 16);
            draw->AddCircleFilled({x, y}, 4.2f + hover * 0.7f, IM_COL32(246, 246, 250, 255), 16);
            draw->AddCircle({x, y}, 4.2f + hover * 0.7f, with_alpha(accent, 0.9f), 16, 1.3f);
        };
        if (range) knob(a);
        knob(b);
    }

    template <typename T>
    bool scalar_slider(const char* label, T* value, T minimum, T maximum, const char* format)
    {
        ImGui::PushID(label);
        const ImGuiID id = ImGui::GetID("##option_slider");
        animation_state& anim = animations[id];
        const ImVec2 start = ImGui::GetCursorScreenPos();
        const float width = std::max(120.0f, ImGui::GetContentRegionAvail().x - option_right_gutter);
        const float height = slider_height;
        ImGui::InvisibleButton("##option_slider", ImVec2(width, height));
        const bool hovered = ImGui::IsItemHovered();
        const bool held = ImGui::IsItemActive();
        if (hovered || held) ImGui::SetMouseCursor(ImGuiMouseCursor_Hand);
        anim.hover = gui::approach(anim.hover, hovered || held ? 1.0f : 0.0f, 16.f);

        const ImVec2 mouse = ImGui::GetIO().MousePos;
        const float track_left = start.x + option_inset;
        const float track_right = start.x + width - option_inset;
        bool changed = false;

        if (held && ImGui::IsMouseDown(ImGuiMouseButton_Left))
        {
            if (mouse.y >= start.y + 20.f)
            {
                if (mouse.x < track_left)
                {
                    const T step = std::is_integral_v<T> ? T(1) : T((maximum - minimum) / T(100));
                    const T next = std::max(minimum, T(*value - step));
                    changed = next != *value;
                    *value = next;
                }
                else if (mouse.x > track_right)
                {
                    const T step = std::is_integral_v<T> ? T(1) : T((maximum - minimum) / T(100));
                    const T next = std::min(maximum, T(*value + step));
                    changed = next != *value;
                    *value = next;
                }
                else
                {
                    const float ratio = std::clamp((mouse.x - track_left) / std::max(1.f, track_right - track_left), 0.0f, 1.0f);
                    T next = T(minimum + T((maximum - minimum) * ratio));
                    if constexpr (std::is_integral_v<T>)
                        next = T(std::lround(static_cast<double>(minimum) + static_cast<double>(maximum - minimum) * ratio));
                    next = std::clamp(next, minimum, maximum);
                    changed = next != *value;
                    *value = next;
                }
            }
        }

        char value_text[64]{};
        if constexpr (std::is_integral_v<T>)
            std::snprintf(value_text, sizeof(value_text), format ? format : "%d", static_cast<int>(*value));
        else
            std::snprintf(value_text, sizeof(value_text), format ? format : "%.3f", static_cast<double>(*value));

        ImDrawList* draw = ImGui::GetWindowDrawList();
        const float t = maximum > minimum
            ? std::clamp(static_cast<float>(*value - minimum) / static_cast<float>(maximum - minimum), 0.f, 1.f)
            : 0.f;
        render_precision_slider(draw, start, width, height, label, value_text, anim.hover, 0.f, t, false);
        ImGui::PopID();
        return changed;
    }

    template <typename T>
    bool range_slider(const char* label, T value[2], T minimum, T maximum, const char* format)
    {
        ImGui::PushID(label);
        const ImGuiID id = ImGui::GetID("##option_range");
        animation_state& anim = animations[id];
        const ImVec2 start = ImGui::GetCursorScreenPos();
        const float width = std::max(120.0f, ImGui::GetContentRegionAvail().x - option_right_gutter);
        const float height = slider_height;
        ImGui::InvisibleButton("##option_range", ImVec2(width, height));
        const bool hovered = ImGui::IsItemHovered();
        const bool held = ImGui::IsItemActive();
        if (hovered || held) ImGui::SetMouseCursor(ImGuiMouseCursor_Hand);
        anim.hover = gui::approach(anim.hover, hovered || held ? 1.0f : 0.0f, 16.f);
        const float track_left = start.x + option_inset;
        const float track_right = start.x + width - option_inset;
        bool changed = false;

        if (held && ImGui::IsMouseDown(ImGuiMouseButton_Left))
        {
            const float ratio = std::clamp((ImGui::GetIO().MousePos.x - track_left) / std::max(1.f, track_right - track_left), 0.0f, 1.0f);
            T next = T(minimum + T((maximum - minimum) * ratio));
            if constexpr (std::is_integral_v<T>)
                next = T(std::lround(static_cast<double>(minimum) + static_cast<double>(maximum - minimum) * ratio));
            next = std::clamp(next, minimum, maximum);
            const float denom = std::max(0.0001f, static_cast<float>(maximum - minimum));
            const float low_ratio = static_cast<float>(value[0] - minimum) / denom;
            const float high_ratio = static_cast<float>(value[1] - minimum) / denom;
            const int selected = std::abs(ratio - low_ratio) <= std::abs(ratio - high_ratio) ? 0 : 1;
            if (selected == 0) next = std::min(next, value[1]);
            else next = std::max(next, value[0]);
            changed = next != value[selected];
            value[selected] = next;
        }

        char first[48]{}, second[48]{}, combined[104]{};
        if constexpr (std::is_integral_v<T>)
        {
            std::snprintf(first, sizeof(first), format ? format : "%d", static_cast<int>(value[0]));
            std::snprintf(second, sizeof(second), format ? format : "%d", static_cast<int>(value[1]));
        }
        else
        {
            std::snprintf(first, sizeof(first), format ? format : "%.3f", static_cast<double>(value[0]));
            std::snprintf(second, sizeof(second), format ? format : "%.3f", static_cast<double>(value[1]));
        }
        std::snprintf(combined, sizeof(combined), "%s - %s", first, second);

        auto ratio_of = [&](T v) {
            return maximum > minimum ? std::clamp(static_cast<float>(v - minimum) / static_cast<float>(maximum - minimum), 0.f, 1.f) : 0.f;
        };
        render_precision_slider(ImGui::GetWindowDrawList(), start, width, height, label, combined,
            anim.hover, ratio_of(value[0]), ratio_of(value[1]), true);
        ImGui::PopID();
        return changed;
    }
}

static bool centered_text_button(const char* label, const ImVec2& size, gui::action_tone tone)
{
    const ImVec2 resolved(
        size.x > 0.0f ? size.x : (std::max)(1.0f, ImGui::GetContentRegionAvail().x),
        size.y > 0.0f ? size.y : 30.0f);
    const ImVec2 button_min = ImGui::GetCursorScreenPos();
    const ImVec2 button_max(button_min.x + resolved.x, button_min.y + resolved.y);
    const bool pressed = ImGui::InvisibleButton(label, resolved);
    const ImGuiID id = ImGui::GetItemID();
    const bool hovered = ImGui::IsItemHovered();
    const bool held = ImGui::IsItemActive();
    if (hovered) ImGui::SetMouseCursor(ImGuiMouseCursor_Hand);

    animation_state& anim = animations[id];
    anim.hover = gui::approach(anim.hover, (hovered || held) ? 1.0f : 0.0f, 16.0f);

    const ImVec4 accent = ImGui::GetStyleColorVec4(ImGuiCol_CheckMark);
    ImU32 fill_col = 0;
    ImU32 border_col = 0;
    ImU32 text_col = IM_COL32(238, 240, 248, 255);

    if (tone == gui::action_tone::accent)
    {
        const float fill_a = held ? 0.30f : (0.14f + 0.11f * anim.hover);
        const float border_a = held ? 0.85f : (0.40f + 0.30f * anim.hover);
        fill_col = ImGui::ColorConvertFloat4ToU32(ImVec4(accent.x, accent.y, accent.z, fill_a));
        border_col = ImGui::ColorConvertFloat4ToU32(ImVec4(accent.x, accent.y, accent.z, border_a));
        text_col = IM_COL32(248, 249, 252, 255);
    }
    else if (tone == gui::action_tone::danger)
    {
        const float fill_a = held ? 0.28f : (0.10f + 0.10f * anim.hover);
        const float border_a = held ? 0.72f : (0.28f + 0.26f * anim.hover);
        fill_col = ImGui::ColorConvertFloat4ToU32(ImVec4(0.92f, 0.28f, 0.34f, fill_a));
        border_col = ImGui::ColorConvertFloat4ToU32(ImVec4(0.94f, 0.36f, 0.42f, border_a));
        text_col = IM_COL32(252, 204, 210, 255);
    }
    else
    {
        const float fill_a = held ? 0.13f : (0.045f + 0.045f * anim.hover);
        const float border_a = held ? 0.22f : (0.075f + 0.085f * anim.hover);
        fill_col = ImGui::ColorConvertFloat4ToU32(ImVec4(1.0f, 1.0f, 1.0f, fill_a));
        border_col = ImGui::ColorConvertFloat4ToU32(ImVec4(1.0f, 1.0f, 1.0f, border_a));
    }

    ImDrawList* draw = ImGui::GetWindowDrawList();
    constexpr float radius = 6.0f;
    draw->AddRectFilled(button_min, button_max, fill_col, radius);
    draw->AddRect(button_min, button_max, border_col, radius, 0, 1.0f);

    const char* end = visible_end(label);
    ImFont* font = gui::ui_bold_font ? gui::ui_bold_font : ImGui::GetFont();
    const float font_size = gui::typography::caption;
    const ImVec2 text_size = font->CalcTextSizeA(font_size, FLT_MAX, 0.0f, label, end);
    const ImVec2 text_pos(
        button_min.x + std::floor((resolved.x - text_size.x) * 0.5f),
        button_min.y + std::floor((resolved.y - text_size.y) * 0.5f));
    const ImVec4 clip(button_min.x + 6.0f, button_min.y, button_max.x - 6.0f, button_max.y);
    draw->AddText(font, font_size, text_pos, text_col, label, end, 0.0f, &clip);
    return pressed;
}

float gui::approach(float current, float target, float speed)
{
    if (gui::ui_state::get_preferences().reduce_motion) return target;
    const float dt = std::clamp(ImGui::GetIO().DeltaTime, 0.0001f, 0.05f);
    const float diff = target - current;
    if (std::abs(diff) < 0.0005f)
        return target;
    return current + diff * (1.0f - std::exp(-speed * dt));
}

ImVec2 gui::page_header(const char* title, const char* subtitle)
{
    const ImVec2 start = ImGui::GetCursorScreenPos();
    ImDrawList* draw = ImGui::GetWindowDrawList();
    ImFont* title_font = ui_bold_font ? ui_bold_font : ImGui::GetFont();
    const ImVec4 accent = ImGui::GetStyleColorVec4(ImGuiCol_CheckMark);
    draw->AddRectFilled(start, ImVec2(start.x + 3.0f, start.y + 40.0f), with_alpha(accent, 0.90f), 1.5f);
    draw->AddText(title_font, 19.0f, ImVec2(start.x + 12.0f, start.y), IM_COL32(244, 244, 248, 255), title);
    if (subtitle && *subtitle)
        draw->AddText(ImGui::GetFont(), 13.5f, ImVec2(start.x + 12.0f, start.y + 23.0f),
            IM_COL32(126, 128, 142, 255), subtitle);
    ImGui::Dummy(ImVec2(ImGui::GetContentRegionAvail().x, 48.0f));
    return start;
}

bool gui::action_button(const char* label, const ImVec2& size, action_tone tone)
{
    return centered_text_button(label, size, tone);
}

bool gui::icon_action(const char* id, const char* glyph, const char* fallback, const char* tooltip,
    bool danger, bool accent)
{
    ImGui::PushID(id);
    const ImVec2 position = ImGui::GetCursorScreenPos();
    const ImVec2 size(30.0f, 30.0f);
    ImGui::InvisibleButton("##icon_action", size);
    const bool hovered = ImGui::IsItemHovered();
    const bool held = ImGui::IsItemActive();
    const bool clicked = ImGui::IsItemClicked();
    if (hovered) ImGui::SetMouseCursor(ImGuiMouseCursor_Hand);

    const ImVec4 accent_color = ImGui::GetStyleColorVec4(ImGuiCol_CheckMark);
    ImDrawList* draw = ImGui::GetWindowDrawList();
    const ImVec2 maximum(position.x + size.x, position.y + size.y);
    if (hovered || held || accent)
    {
        const ImU32 background = danger
            ? IM_COL32(130, 34, 50, held ? 110 : (hovered ? 76 : 40))
            : with_alpha(accent_color, held ? 0.24f : (hovered ? 0.14f : 0.09f));
        const ImU32 border = danger
            ? IM_COL32(238, 96, 114, hovered ? 110 : 60)
            : with_alpha(accent_color, hovered ? 0.42f : 0.24f);
        draw->AddRectFilled(position, maximum, background, 6.0f);
        draw->AddRect(position, maximum, border, 6.0f);
    }
    else
    {
        draw->AddRectFilled(position, maximum, IM_COL32(255, 255, 255, 7), 6.0f);
        draw->AddRect(position, maximum, IM_COL32(255, 255, 255, 14), 6.0f);
    }

    ImFont* font = icon_font ? icon_font : ImGui::GetFont();
    const char* text = icon_font && glyph && *glyph ? glyph : fallback;
    const float text_size = icon_font ? 14.0f : 13.5f;
    const ImVec2 extent = font->CalcTextSizeA(text_size, FLT_MAX, 0.0f, text);
    const ImU32 color = danger
        ? (hovered ? IM_COL32(248, 96, 112, 255) : IM_COL32(152, 154, 168, 255))
        : (hovered || accent ? with_alpha(accent_color, 1.0f) : IM_COL32(158, 160, 174, 255));
    draw->AddText(font, text_size,
        ImVec2(position.x + std::floor((size.x - extent.x) * 0.5f),
            position.y + std::floor((size.y - extent.y) * 0.5f)), color, text);
    if (hovered && tooltip && *tooltip)
    {
        ImGui::BeginTooltip();
        ImGui::TextUnformatted(tooltip);
        ImGui::EndTooltip();
    }
    ImGui::PopID();
    return clicked;
}

void gui::push_workspace_toast(const std::string& message, bool success)
{
    services::notifications::operation_result(message, success);
}

void gui::render_notifications()
{
    if (gui::should_unload)
    {
        services::notifications::clear(); notification_renderer.clear(); return;
    }
    if (gui::loader_visible) { notification_renderer.clear(); return; }
    gui::notification_ui::appearance style;
    style.font = gui::ui_font;
    style.bold_font = gui::ui_bold_font;
    style.check_icon = gui::get_icon_texture(gui::icon_asset::check);
    style.cross_icon = gui::get_icon_texture(gui::icon_asset::cross);
    style.accent = gui::get_dynamic_color().Value;
    style.secondary = gui::get_dynamic_color(40).Value;
    style.reduce_motion = gui::ui_state::get_preferences().reduce_motion;
    notification_renderer.render(services::notifications::collect(), *ImGui::GetMainViewport(), style);
}

void gui::reset_widget_runtime_state()
{
    animations.clear();
    notification_renderer.clear();
}

void gui::list_row_background(const ImVec2& minimum, const ImVec2& maximum, bool hovered, bool selected)
{
    const ImVec4 accent_color = ImGui::GetStyleColorVec4(ImGuiCol_CheckMark);
    ImDrawList* draw = ImGui::GetWindowDrawList();
    draw->AddRectFilled(minimum, maximum,
        selected ? with_alpha(accent_color, hovered ? 0.16f : 0.10f)
            : (hovered ? IM_COL32(26, 26, 33, 255) : IM_COL32(18, 18, 23, 255)), 6.0f);
    draw->AddRect(minimum, maximum,
        selected ? with_alpha(accent_color, 0.36f)
            : (hovered ? IM_COL32(255, 255, 255, 24) : IM_COL32(255, 255, 255, 12)), 6.0f);
}

bool gui::option_toggle(const char* label, bool* value)
{
    return option_toggle(label, value, true);
}

bool gui::option_toggle(const char* label, bool* value, bool highlight_row)
{
    ImGui::PushID(label);
    const ImGuiID id = ImGui::GetID("##option_toggle");
    animation_state& anim = animations[id];
    const ImVec2 start = ImGui::GetCursorScreenPos();
    const float width = std::max(120.0f, ImGui::GetContentRegionAvail().x - option_right_gutter);
    const float height = toggle_height;
    ImGui::InvisibleButton("##option_toggle", ImVec2(width, height));
    const bool hovered = ImGui::IsItemHovered();
    if (hovered) ImGui::SetMouseCursor(ImGuiMouseCursor_Hand);
    const bool pressed = ImGui::IsItemClicked();
    if (pressed)
        *value = !*value;

    anim.toggle = gui::approach(anim.toggle, *value ? 1.0f : 0.0f, 16.0f);
    anim.hover = gui::approach(anim.hover, hovered ? 1.0f : 0.0f, 16.0f);

    const float eased = anim.toggle * anim.toggle * (3.0f - 2.0f * anim.toggle);
    ImDrawList* draw = ImGui::GetWindowDrawList();
    ImFont* font = gui::ui_font ? gui::ui_font : ImGui::GetFont();
    draw_option_row(draw, start, width, height, highlight_row ? anim.hover : 0.f);

    const float track_h = 18.f;
    const float track_w = 34.f;
    const float travel = track_w - track_h;
    const float right = start.x + width - option_inset;
    const float top = std::floor(start.y + (height - track_h) * 0.5f);

    draw_label_clipped(draw, font, 14.5f,
        ImVec2(start.x + option_inset, std::floor(start.y + (height - 14.5f) * 0.5f)),
        right - track_w - 12.f,
        *value || hovered ? IM_COL32(240, 241, 247, 255) : IM_COL32(198, 200, 212, 255), label);

    const ImVec2 track_min(std::floor(right - track_w), top);
    const ImVec2 track_max(std::floor(right), top + track_h);
    const ImVec4 off(0.145f, 0.148f, 0.185f, 1.0f);
    const ImVec4 on = ImGui::GetStyleColorVec4(ImGuiCol_CheckMark);
    const ImVec4 mixed(
        off.x + (on.x - off.x) * eased,
        off.y + (on.y - off.y) * eased,
        off.z + (on.z - off.z) * eased, 1.0f);

    const float radius = track_h * 0.5f;
    draw->AddRectFilled(track_min, track_max, ImGui::GetColorU32(mixed), radius);
    draw->AddRect(track_min, track_max,
        eased > 0.15f ? with_alpha(on, 0.55f * eased) : IM_COL32(255, 255, 255, hovered ? 36 : 20), radius);

    const float knob_r = track_h * 0.5f - 3.0f;
    const float knob_x = std::floor(track_min.x + radius + eased * travel);
    const float knob_y = std::floor(track_min.y + radius);
    draw->AddCircleFilled(ImVec2(knob_x, knob_y), knob_r,
        eased > 0.25f ? IM_COL32(250, 250, 254, 255) : IM_COL32(182, 184, 198, 255), 16);

    ImGui::PopID();
    return pressed;
}

bool gui::option_slider(const char* label, float* value, float minimum, float maximum, const char* format, ImGuiSliderFlags)
{
    return scalar_slider(label, value, minimum, maximum, format);
}

bool gui::option_slider(const char* label, int* value, int minimum, int maximum, const char* format, ImGuiSliderFlags)
{
    return scalar_slider(label, value, minimum, maximum, format);
}

bool gui::option_range(const char* label, float value[2], float minimum, float maximum, const char* format, ImGuiSliderFlags)
{
    return range_slider(label, value, minimum, maximum, format);
}

bool gui::option_range(const char* label, int value[2], int minimum, int maximum, const char* format, ImGuiSliderFlags)
{
    return range_slider(label, value, minimum, maximum, format);
}

bool gui::option_combo(const char* label, int* current_item, const char* const items[], int item_count, int popup_max_height_in_items)
{
    if (!current_item || !items || item_count <= 0) return false;
    *current_item = std::clamp(*current_item, 0, item_count - 1);
    ImGui::PushID(label);
    const ImGuiID id = ImGui::GetID("##option_combo");
    animation_state& anim = animations[id];
    const ImVec2 start = ImGui::GetCursorScreenPos();
    const float width = std::max(120.f, ImGui::GetContentRegionAvail().x - option_right_gutter);
    ImFont* font = gui::ui_font ? gui::ui_font : ImGui::GetFont();
    const float value_size = 13.8f;
    const float value_gutter = 20.f;

    float longest_value = 0.f;
    for (int index = 0; index < item_count; ++index)
        longest_value = std::max(longest_value, font->CalcTextSizeA(value_size, FLT_MAX, 0.f, items[index]).x);

    const float control_right = start.x + width - option_inset;
    const float desired_width = std::max(118.f, longest_value + value_gutter * 2.f + 4.f);
    const float control_width = std::min(desired_width, width - 2.f * option_inset);
    const float label_width = font->CalcTextSizeA(14.5f, FLT_MAX, 0.f, label, visible_end(label)).x;
    const bool stacked = label_width + control_width + 2.f * option_inset + 10.f > width;
    const float row_height = stacked ? 62.f : 38.f;
    const float control_left = stacked ? start.x + option_inset : control_right - control_width;
    const ImVec2 control_min(control_left, start.y + (stacked ? 28.f : 4.f));
    const ImVec2 control_max(control_right, start.y + row_height - 4.f);

    ImGui::InvisibleButton("##option_combo", ImVec2(width, row_height));
    const bool hovered = ImGui::IsItemHovered();
    if (hovered) ImGui::SetMouseCursor(ImGuiMouseCursor_Hand);
    if (ImGui::IsItemClicked()) ImGui::OpenPopup("##option_choices");
    const bool open = ImGui::IsPopupOpen("##option_choices");
    anim.hover = gui::approach(anim.hover, hovered || open ? 1.f : 0.f, 16.f);

    const ImVec4 accent = ImGui::GetStyleColorVec4(ImGuiCol_CheckMark);
    ImDrawList* draw = ImGui::GetWindowDrawList();
    draw_option_row(draw, start, width, row_height, anim.hover);
    draw->AddRectFilled(control_min, control_max,
        open ? IM_COL32(24, 24, 32, 255) : IM_COL32(19, 19, 25, 255), 6.f);
    draw->AddRect(control_min, control_max,
        open ? with_alpha(accent, 0.60f) : (hovered ? IM_COL32(255, 255, 255, 34) : IM_COL32(255, 255, 255, 18)), 6.f);

    draw_label_clipped(draw, font, 14.5f,
        ImVec2(start.x + option_inset, start.y + (stacked ? 5.f : std::floor((row_height - 14.5f) * 0.5f))),
        stacked ? control_right : std::max(start.x + option_inset, control_left - 10.f),
        IM_COL32(226, 227, 236, 255), label);

    const float value_left = control_left + 10.f;
    const float value_right = control_right - 22.f;
    const char* selected = items[*current_item];
    const std::string fitted = fit_option_value(font, value_size, value_right - value_left, selected);
    gui::control_draw::centered_label(draw, font, value_size,
        ImVec2(value_left, control_min.y), ImVec2(value_right, control_max.y),
        IM_COL32(242, 243, 248, 255), fitted.c_str(), ImVec2(0.f, 2.f));

    const float arrow_x = std::floor(control_right - 12.f) + 0.5f;
    const float arrow_y = std::floor((control_min.y + control_max.y) * 0.5f) + 0.5f;
    const float direction = open ? -1.f : 1.f;
    const ImU32 arrow_color = open ? with_alpha(accent, 1.f) : IM_COL32(150, 152, 166, 255);
    draw->PathLineTo(ImVec2(arrow_x - 3.f, arrow_y - 1.5f * direction));
    draw->PathLineTo(ImVec2(arrow_x, arrow_y + 1.5f * direction));
    draw->PathLineTo(ImVec2(arrow_x + 3.f, arrow_y - 1.5f * direction));
    draw->PathStroke(arrow_color, 0, 1.4f);

    bool changed = false;
    if (open)
    {
        const int visible_items = std::min(item_count, popup_max_height_in_items > 0 ? popup_max_height_in_items : 8);
        const float popup_width = std::min(width - 12.f, std::max(control_right - control_left, longest_value + 54.f));
        const float popup_height = 2.f * typography::popup_padding + visible_items * typography::choice_height
            + std::max(0, visible_items - 1) * typography::popup_gap;
        const ImGuiViewport* viewport = ImGui::GetMainViewport();
        const float popup_x = std::clamp(control_right - popup_width, viewport->WorkPos.x,
            std::max(viewport->WorkPos.x, viewport->WorkPos.x + viewport->WorkSize.x - popup_width));
        const float popup_y = start.y + row_height + popup_height > viewport->WorkPos.y + viewport->WorkSize.y
            ? std::max(viewport->WorkPos.y, start.y - popup_height) : start.y + row_height + 2.f;
        ImGui::SetNextWindowPos(ImVec2(popup_x, popup_y));
        ImGui::SetNextWindowSizeConstraints(ImVec2(popup_width, 0.f), ImVec2(popup_width, popup_height));
        popup_controls::style popup_style(true);
        if (ImGui::BeginPopup("##option_choices", ImGuiWindowFlags_NoTitleBar | ImGuiWindowFlags_NoSavedSettings | ImGuiWindowFlags_NoScrollbar))
        {
            {
                typography::scoped_font popup_font(font);
                for (int index = 0; index < item_count; ++index)
                {
                    ImGui::PushID(index);
                    const bool item_selected = index == *current_item;
                    const bool clicked = popup_controls::choice("##choice", items[index], item_selected, font, accent);
                    if (clicked)
                    {
                        changed = *current_item != index;
                        *current_item = index;
                    }
                    ImGui::PopID();
                }
            }
            ImGui::EndPopup();
        }
    }
    ImGui::PopID();
    return changed;
}

bool gui::option_color(const char* label, float color[4], ImGuiColorEditFlags)
{
    if (!color) return false;
    ImGui::PushID(label);
    const ImGuiID id = ImGui::GetID("##option_color");
    animation_state& anim = animations[id];
    const ImVec2 start = ImGui::GetCursorScreenPos();
    const float width = std::max(150.0f, ImGui::GetContentRegionAvail().x - option_right_gutter);
    const float height = toggle_height;
    ImGui::InvisibleButton("##option_color", ImVec2(width, height));
    const bool hovered = ImGui::IsItemHovered();
    if (hovered) ImGui::SetMouseCursor(ImGuiMouseCursor_Hand);
    if (ImGui::IsItemClicked()) anim.color_open = !anim.color_open;
    anim.hover = gui::approach(anim.hover, hovered || anim.color_open ? 1.0f : 0.0f, 16.f);
    anim.color_popup = gui::approach(anim.color_popup, anim.color_open ? 1.0f : 0.0f, 18.0f);

    ImDrawList* draw = ImGui::GetWindowDrawList();
    ImFont* font = gui::ui_font ? gui::ui_font : ImGui::GetFont();
    draw_option_row(draw, start, width, height, anim.hover);
    draw_label_clipped(draw, font, 14.5f,
        ImVec2(start.x + option_inset, std::floor(start.y + (height - 14.5f) * 0.5f)),
        start.x + width - 54.f, IM_COL32(226, 227, 236, 255), label);

    const float sw_h = 18.f;
    const float sw_y = std::floor(start.y + (height - sw_h) * 0.5f);
    const ImVec2 swatch_min(start.x + width - option_inset - 34.f, sw_y);
    const ImVec2 swatch_max(start.x + width - option_inset, sw_y + sw_h);
    draw->AddRectFilled(swatch_min, swatch_max, ImGui::ColorConvertFloat4ToU32(ImVec4(color[0], color[1], color[2], color[3])), 5.0f);
    draw->AddRect(swatch_min, swatch_max, anim.color_open ? IM_COL32(255, 255, 255, 110) : IM_COL32(255, 255, 255, 38), 5.0f);

    const float eased = anim.color_popup * anim.color_popup * (3.0f - 2.0f * anim.color_popup);
    bool changed = false;
    if (eased > 0.01f)
    {
        const float panel_height = 186.0f * eased;
        const ImVec2 panel_min(start.x + 2.f, start.y + height + 4.0f);
        const ImVec2 panel_max(start.x + width - 2.f, panel_min.y + panel_height);
        draw->PushClipRect(panel_min, panel_max, true);
        draw->AddRectFilled(panel_min, panel_max, IM_COL32(12, 12, 16, static_cast<int>(250.0f * eased)), 8.0f);
        draw->AddRect(panel_min, panel_max, IM_COL32(255, 255, 255, static_cast<int>(22.0f * eased)), 8.0f);

        float hue = 0.0f, saturation = 0.0f, value = 0.0f;
        ImGui::ColorConvertRGBtoHSV(color[0], color[1], color[2], hue, saturation, value);
        if (saturation <= 0.0001f) hue = 0.58f;
        float hue_r = 1.0f, hue_g = 0.0f, hue_b = 0.0f;
        ImGui::ColorConvertHSVtoRGB(hue, 1.0f, 1.0f, hue_r, hue_g, hue_b);

        const ImVec2 sv_min(panel_min.x + 10.0f, panel_min.y + 10.0f);
        const ImVec2 sv_max(panel_max.x - 32.0f, panel_min.y + 126.0f);
        draw->AddRectFilledMultiColor(sv_min, sv_max, IM_COL32_WHITE,
            ImGui::ColorConvertFloat4ToU32(ImVec4(hue_r, hue_g, hue_b, 1.0f)), IM_COL32_BLACK, IM_COL32_BLACK);
        draw->AddRect(sv_min, sv_max, IM_COL32(255, 255, 255, 22), 2.f);
        ImGui::SetCursorScreenPos(sv_min);
        ImGui::InvisibleButton("##sv", ImVec2(sv_max.x - sv_min.x, sv_max.y - sv_min.y));
        if (ImGui::IsItemActive())
        {
            saturation = std::clamp((ImGui::GetIO().MousePos.x - sv_min.x) / std::max(1.f, sv_max.x - sv_min.x), 0.0f, 1.0f);
            value = 1.0f - std::clamp((ImGui::GetIO().MousePos.y - sv_min.y) / std::max(1.f, sv_max.y - sv_min.y), 0.0f, 1.0f);
            ImGui::ColorConvertHSVtoRGB(hue, saturation, value, color[0], color[1], color[2]);
            changed = true;
        }
        draw->AddCircle(ImVec2(sv_min.x + saturation * (sv_max.x - sv_min.x),
            sv_min.y + (1.0f - value) * (sv_max.y - sv_min.y)), 5.0f, IM_COL32_WHITE, 16, 1.5f);

        const ImVec2 hue_min(sv_max.x + 10.0f, sv_min.y);
        const ImVec2 hue_max(hue_min.x + 12.0f, sv_max.y);
        static constexpr ImU32 hue_colors[] = {
            IM_COL32(255,0,0,255), IM_COL32(255,255,0,255), IM_COL32(0,255,0,255),
            IM_COL32(0,255,255,255), IM_COL32(0,0,255,255), IM_COL32(255,0,255,255), IM_COL32(255,0,0,255)
        };
        for (int index = 0; index < 6; ++index)
        {
            const float y0 = hue_min.y + (hue_max.y - hue_min.y) * (static_cast<float>(index) / 6.0f);
            const float y1 = hue_min.y + (hue_max.y - hue_min.y) * (static_cast<float>(index + 1) / 6.0f);
            draw->AddRectFilledMultiColor(ImVec2(hue_min.x, y0), ImVec2(hue_max.x, y1),
                hue_colors[index], hue_colors[index], hue_colors[index + 1], hue_colors[index + 1]);
        }
        ImGui::SetCursorScreenPos(hue_min);
        ImGui::InvisibleButton("##hue", ImVec2(hue_max.x - hue_min.x, hue_max.y - hue_min.y));
        if (ImGui::IsItemActive())
        {
            hue = std::clamp((ImGui::GetIO().MousePos.y - hue_min.y) / std::max(1.f, hue_max.y - hue_min.y), 0.0f, 1.0f);
            ImGui::ColorConvertHSVtoRGB(hue, saturation, value, color[0], color[1], color[2]);
            changed = true;
        }
        const float hue_y = hue_min.y + hue * (hue_max.y - hue_min.y);
        draw->AddRect(ImVec2(hue_min.x - 2.0f, hue_y - 2.0f), ImVec2(hue_max.x + 2.0f, hue_y + 2.0f), IM_COL32_WHITE, 1.5f);

        const ImVec2 alpha_min(panel_min.x + 10.0f, panel_min.y + 138.0f);
        const ImVec2 alpha_max(panel_max.x - 10.0f, panel_min.y + 148.0f);
        const ImU32 transparent = ImGui::ColorConvertFloat4ToU32(ImVec4(color[0], color[1], color[2], 0.0f));
        const ImU32 opaque = ImGui::ColorConvertFloat4ToU32(ImVec4(color[0], color[1], color[2], 1.0f));
        draw->AddRectFilledMultiColor(alpha_min, alpha_max, transparent, opaque, opaque, transparent);
        draw->AddRect(alpha_min, alpha_max, IM_COL32(255, 255, 255, 22), 2.f);
        ImGui::SetCursorScreenPos(alpha_min);
        ImGui::InvisibleButton("##alpha", ImVec2(alpha_max.x - alpha_min.x, alpha_max.y - alpha_min.y));
        if (ImGui::IsItemActive())
        {
            color[3] = std::clamp((ImGui::GetIO().MousePos.x - alpha_min.x) / std::max(1.f, alpha_max.x - alpha_min.x), 0.0f, 1.0f);
            changed = true;
        }
        const float alpha_x = alpha_min.x + color[3] * (alpha_max.x - alpha_min.x);
        draw->AddCircleFilled(ImVec2(alpha_x, (alpha_min.y + alpha_max.y) * 0.5f), 4.5f, IM_COL32_WHITE, 16);

        char hex[20]{};
        std::snprintf(hex, sizeof(hex), "#%02X%02X%02X   %d%%",
            static_cast<int>(color[0] * 255.0f), static_cast<int>(color[1] * 255.0f),
            static_cast<int>(color[2] * 255.0f), static_cast<int>(color[3] * 100.0f));
        draw->AddText(font, 13.0f, ImVec2(panel_min.x + 10.0f, panel_min.y + 159.0f),
            IM_COL32(174, 176, 190, static_cast<int>(255.0f * eased)), hex);
        draw->PopClipRect();
        ImGui::SetCursorScreenPos(ImVec2(start.x, panel_max.y + 6.0f));
        ImGui::Dummy(ImVec2(0.f, 0.f));
    }
    ImGui::PopID();
    return changed;
}

void gui::option_section(const char* label)
{
    if (!label || !*label) return;
    ImGui::Dummy(ImVec2(0.0f, 8.0f));
    const ImVec2 position = ImGui::GetCursorScreenPos();
    const float avail = (std::max)(60.0f, ImGui::GetContentRegionAvail().x);
    ImFont* font = gui::ui_bold_font ? gui::ui_bold_font : ImGui::GetFont();
    const char* end = visible_end(label);
    const float text_size = 12.0f;
    const ImVec2 extent = font->CalcTextSizeA(text_size, FLT_MAX, 0.0f, label, end);
    ImDrawList* draw = ImGui::GetWindowDrawList();
    draw->AddText(font, text_size, ImVec2(position.x + option_inset, position.y),
        IM_COL32(128, 130, 146, 255), label, end);
    const float line_start = position.x + option_inset + extent.x + 10.f;
    const float line_end = position.x + avail - option_inset;
    if (line_end > line_start + 8.0f)
    {
        const float mid_y = std::floor(position.y + extent.y * 0.55f) + 0.5f;
        draw->AddLine(ImVec2(line_start, mid_y), ImVec2(line_end, mid_y),
            IM_COL32(255, 255, 255, 16), 1.0f);
    }
    ImGui::Dummy(ImVec2(0.0f, 18.0f));
}

void gui::option_tooltip(const char* text)
{
    if (!text || !*text) return;
    if (!ImGui::IsItemHovered(ImGuiHoveredFlags_DelayNormal | ImGuiHoveredFlags_NoSharedDelay)) return;
    ImGui::PushStyleVar(ImGuiStyleVar_WindowPadding, ImVec2(10.0f, 7.0f));
    ImGui::PushStyleVar(ImGuiStyleVar_WindowRounding, 7.0f);
    ImGui::PushStyleVar(ImGuiStyleVar_WindowBorderSize, 1.0f);
    ImGui::PushStyleColor(ImGuiCol_PopupBg, ImVec4(0.055f, 0.055f, 0.072f, 0.98f));
    ImGui::PushStyleColor(ImGuiCol_Border, ImVec4(1.0f, 1.0f, 1.0f, 0.14f));
    ImGui::PushStyleColor(ImGuiCol_Text, ImVec4(0.88f, 0.88f, 0.92f, 1.0f));
    if (ImGui::BeginTooltip())
    {
        ImGui::PushTextWrapPos(240.0f);
        ImGui::TextUnformatted(text);
        ImGui::PopTextWrapPos();
        ImGui::EndTooltip();
    }
    ImGui::PopStyleColor(3);
    ImGui::PopStyleVar(3);
}

void gui::conflict_banner(const char* title, const char* detail)
{
    if (!detail || !*detail) return;
    const float avail = (std::max)(120.0f, ImGui::GetContentRegionAvail().x);
    const float pad = 4.0f;
    const float width = (std::max)(100.0f, avail - pad * 2.0f);
    ImFont* bold = gui::ui_bold_font ? gui::ui_bold_font : ImGui::GetFont();
    ImFont* regular = gui::ui_font ? gui::ui_font : ImGui::GetFont();
    const float text_wrap = (std::max)(60.0f, width - 24.0f);
    const float title_h = (title && *title)
        ? bold->CalcTextSizeA(typography::caption, FLT_MAX, text_wrap, title).y
        : 0.0f;
    const float body_h = regular->CalcTextSizeA(13.5f, FLT_MAX, text_wrap, detail).y;
    const float total_h = std::ceil(16.0f + (title_h > 0.0f ? title_h + 3.0f : 0.0f) + body_h);

    const ImVec2 cursor = ImGui::GetCursorScreenPos();
    const ImVec2 min_p(cursor.x + pad, cursor.y + 2.0f);
    const ImVec2 max_p(min_p.x + width, min_p.y + total_h);
    ImDrawList* draw = ImGui::GetWindowDrawList();
    draw->AddRectFilled(min_p, max_p, IM_COL32(255, 178, 68, 18), 7.0f);
    draw->AddRect(min_p, max_p, IM_COL32(255, 178, 68, 72), 7.0f, 0, 1.0f);
    draw->AddRectFilled(ImVec2(min_p.x + 1.0f, min_p.y + 5.0f),
        ImVec2(min_p.x + 3.5f, max_p.y - 5.0f), IM_COL32(255, 186, 82, 230), 1.5f);

    float y = min_p.y + 8.0f;
    if (title && *title)
    {
        draw->AddText(bold, 13.5f, ImVec2(min_p.x + 12.0f, y),
            IM_COL32(255, 206, 126, 255), title);
        y += title_h + 3.0f;
    }
    draw->AddText(regular, 13.5f, ImVec2(min_p.x + 12.0f, y),
        IM_COL32(236, 224, 202, 235), detail, nullptr, text_wrap);
    ImGui::Dummy(ImVec2(avail, total_h + 8.0f));
}

bool ImGui::OneStepCheckbox(const char* label, bool* value) { return gui::option_toggle(label, value); }
bool ImGui::OneStepSliderFloat(const char* label, float* value, float minimum, float maximum, const char* format, ImGuiSliderFlags flags)
{ return gui::option_slider(label, value, minimum, maximum, format, flags); }
bool ImGui::OneStepSliderInt(const char* label, int* value, int minimum, int maximum, const char* format, ImGuiSliderFlags flags)
{ return gui::option_slider(label, value, minimum, maximum, format, flags); }
bool ImGui::OneStepSliderFloat2(const char* label, float value[2], float minimum, float maximum, const char* format, ImGuiSliderFlags flags)
{ return gui::option_range(label, value, minimum, maximum, format, flags); }
bool ImGui::OneStepSliderInt2(const char* label, int value[2], int minimum, int maximum, const char* format, ImGuiSliderFlags flags)
{ return gui::option_range(label, value, minimum, maximum, format, flags); }
bool ImGui::OneStepCombo(const char* label, int* current_item, const char* const items[], int item_count, int popup_max_height_in_items)
{ return gui::option_combo(label, current_item, items, item_count, popup_max_height_in_items); }
bool ImGui::OneStepColorEdit4(const char* label, float color[4], ImGuiColorEditFlags flags)
{ return gui::option_color(label, color, flags); }
void ImGui::OneStepSeparatorText(const char* label) { gui::option_section(label); }
void ImGui::OneStepStaticDescription(const char*, ...) {}
