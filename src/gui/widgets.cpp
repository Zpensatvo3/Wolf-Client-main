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
#include "../ui/themes_page.hpp"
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
        ImVec2 slider_display{}, slider_velocity{};
        int range_handle = 0;
        int slider_frame = -2;
        float check_row = 0.f, check_velocity = 0.f;
        int check_frame = -2;
    };

    std::unordered_map<ImGuiID, animation_state> animations;

    using gui::option_inset;
    constexpr float option_right_gutter = 0.0f;
    constexpr float toggle_height = 36.0f;
    constexpr float slider_height = 51.0f;

    void draw_option_row(ImDrawList* draw, const ImVec2& start, float width, float height, float hover)
    {
        const ImVec2 end(start.x + width, start.y + height);
        if (hover > 0.01f)
        {
            draw->AddRectFilled(start, end,
                ImGui::GetColorU32(ImVec4(1.0f, 1.0f, 1.0f, 0.036f * hover)), 6.0f);
        }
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

    // Exact critically damped motion. Keep momentum on repeated clicks, but
    // discard velocity pointing away from a new target or able to overshoot it.
    void advance_spring(float& position, float& velocity, float target, float omega, float dt)
    {
        const float decay = std::exp(-omega * dt);
        const float distance = target - position;
        if (std::abs(distance) < .00025f)
        {
            position = target;
            velocity = 0.f;
            return;
        }
        const float limit = omega * distance;
        velocity = std::clamp(velocity, std::min(0.f, limit), std::max(0.f, limit));
        const float step = (velocity - limit) * dt;
        position = target + (step - distance) * decay;
        velocity = (velocity - omega * step) * decay;
    }

    void render_precision_slider(ImDrawList* draw, ImVec2 start, float width, float height, const char* label,
        const char* value, animation_state& anim, float low, float high, bool range)
    {
        const int frame = ImGui::GetFrameCount();
        const float dt = ImGui::GetIO().DeltaTime;
        const bool dragging = ImGui::IsItemActive() && ImGui::IsMouseDragging(ImGuiMouseButton_Left, 2.f);
        // Integer settings still move continuously under the pointer. On release the
        // thumb settles onto the actual step without delaying the stored value.
        if (dragging)
        {
            const float pointer = std::clamp((ImGui::GetIO().MousePos.x - start.x - option_inset)
                / std::max(1.f, width - 2.f * option_inset), 0.f, 1.f);
            if (range && anim.range_handle == 0) low = std::min(pointer, high);
            else high = std::max(pointer, low);
        }
        if (anim.slider_frame != frame - 1 || dt > .2f || gui::ui_state::get_preferences().reduce_motion)
        {
            anim.slider_display = {low, high};
            anim.slider_velocity = {};
        }
        else
        {
            // A shorter response during a drag keeps the thumb close to the cursor.
            const float omega = dragging ? 96.f : 36.f;
            if (range) advance_spring(anim.slider_display.x, anim.slider_velocity.x, low, omega, dt);
            advance_spring(anim.slider_display.y, anim.slider_velocity.y, high, omega, dt);
            low = std::min(anim.slider_display.x, anim.slider_display.y);
            high = anim.slider_display.y;
        }
        anim.slider_frame = frame;
        const float hover = anim.hover;
        const float left = start.x + option_inset;
        const float right = start.x + width - option_inset;
        const float y = start.y + height - 11.f;
        const auto accent = ImGui::GetStyleColorVec4(ImGuiCol_SliderGrabActive);
        auto* font = gui::ui_font ? gui::ui_font : ImGui::GetFont();
        auto* bold = gui::ui_bold_font ? gui::ui_bold_font : font;
        const float val_size = 15.f;
        const auto fitted = fit_option_value(bold, val_size, right - left, value);
        const float value_width = bold->CalcTextSizeA(val_size, FLT_MAX, 0.f, fitted.c_str()).x;

        draw_option_row(draw, start, width, height, hover);
        draw_label_clipped(draw, font, 15.f, {left, start.y + 6.f},
            right - value_width - 14.f,
            IM_COL32(226, 227, 236, 255), label);

        draw_text_right(draw, bold, val_size, {right, start.y+7.f},
            IM_COL32(222,222,226,230), fitted.c_str());

        // Track
        const float a = left + (right - left) * low;
        const float b = left + (right - left) * high;
        draw->AddRectFilled({left, y - 1.5f}, {right, y + 1.5f}, IM_COL32(38, 39, 48, 255), 1.5f);
        if (b > a)
            draw->AddRectFilled({a, y - 1.5f}, {b, y + 1.5f}, with_alpha(accent, 0.94f), 1.5f);

        auto knob = [&](float x, float velocity) {
            const float motion = std::min(1.f, std::abs(velocity) * .12f);
            const float radius = 6.f + hover * .5f + motion * .55f;
            if (hover + motion > .01f)
            {
                draw->AddCircleFilled({x, y}, radius + 4.f, with_alpha(accent, .05f * hover + .08f * motion), 32);
                draw->AddCircleFilled({x, y}, radius + 1.75f, with_alpha(accent, .15f * hover + .15f * motion), 28);
            }
            draw->AddCircleFilled({x, y}, radius, IM_COL32(255,255,255,255), 28);
        };
        if (range) knob(a, anim.slider_velocity.x);
        knob(b, anim.slider_velocity.y);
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
            if (mouse.y >= start.y + 20.f || ImGui::IsMouseDragging(ImGuiMouseButton_Left, 2.f))
            {
                const float ratio = std::clamp((mouse.x - track_left) / std::max(1.f, track_right - track_left), 0.f, 1.f);
                const double raw = minimum + static_cast<double>(maximum - minimum) * ratio;
                const T next = std::is_integral_v<T> ? T(std::lround(raw)) : T(raw);
                changed = next != *value;
                *value = next;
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
        render_precision_slider(draw, start, width, height, label, value_text, anim, 0.f, t, false);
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
            if (ImGui::IsItemActivated())
                anim.range_handle = low_ratio == high_ratio ? int(ratio > low_ratio)
                    : int(std::abs(ratio - low_ratio) > std::abs(ratio - high_ratio));
            const int selected = anim.range_handle;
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
            anim, ratio_of(value[0]), ratio_of(value[1]), true);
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
        draw->AddText(ImGui::GetFont(), typography::caption, ImVec2(start.x + 12.0f, start.y + 23.0f),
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
    const float text_size = icon_font ? 14.0f : typography::caption;
    const ImVec2 extent = font->CalcTextSizeA(text_size, FLT_MAX, 0.0f, text);
    const ImU32 color = danger
        ? (hovered ? IM_COL32(248, 96, 112, 255) : IM_COL32(152, 154, 168, 255))
        : (hovered || accent ? with_alpha(accent_color, 1.0f) : IM_COL32(158, 160, 174, 255));
    draw->AddText(font, text_size,
        ImVec2(position.x + std::floor((size.x - extent.x) * 0.5f),
            position.y + std::floor((size.y - extent.y) * 0.5f)), color, text);
    if (hovered && tooltip && *tooltip)
    {
        typography::tooltip(tooltip, ui_font);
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
    const auto snapshot = services::notifications::collect();
    if (snapshot.entries.empty()) { notification_renderer.clear(); return; }
    gui::notification_ui::appearance style;
    style.font = gui::ui_font;
    style.bold_font = gui::ui_bold_font;
    style.check_icon = gui::get_icon_texture(gui::icon_asset::check);
    style.cross_icon = gui::get_icon_texture(gui::icon_asset::cross);
    style.accent = gui::themes_page::ui_accent().Value;
    style.reduce_motion = gui::ui_state::get_preferences().reduce_motion;
    notification_renderer.render(snapshot, *ImGui::GetMainViewport(), style);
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

    const float track_h = 16.f;
    const float track_w = 30.f;
    const float travel = track_w - track_h;
    const float right = start.x + width - option_inset;
    const float top = std::floor(start.y + (height - track_h) * 0.5f);

    draw_label_clipped(draw, font, 15.f,
        ImVec2(start.x + option_inset, std::floor(start.y + (height - 15.f) * 0.5f)),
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

    const float knob_r = track_h * 0.5f - 2.0f;
    const float knob_x = track_min.x + radius + eased * travel;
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

int gui::option_list(const char* label, std::span<const list_choice> choices)
{
    if (choices.empty()) return -1;
    ImGui::PushID(label);
    const auto start = ImGui::GetCursorScreenPos();
    const float width = std::max(120.f, ImGui::GetContentRegionAvail().x - option_right_gutter);
    auto* font = ui_font ? ui_font : ImGui::GetFont();
    auto* draw = ImGui::GetWindowDrawList();
    draw_label_clipped(draw, font, 15.f, {start.x + option_inset, start.y + 6},
        start.x + width - option_inset, IM_COL32(255,255,255,204), label);
    constexpr float row = 25.f, padding = 7.f;
    const float y = start.y + 32.f;
    const float bottom = y + row * static_cast<float>(choices.size()) + 2 * padding;
    draw->AddRectFilled({start.x, y}, {start.x + width, bottom}, IM_COL32(10,10,13,86), 14);
    int clicked = -1, selected = -1;
    for (int i = 0; i < static_cast<int>(choices.size()); ++i)
    {
        const auto& choice = choices[i];
        ImGui::PushID(i);
        const ImVec2 at{start.x + 4, y + padding + i * row};
        ImGui::SetCursorScreenPos(at);
        if (ImGui::InvisibleButton("##choice", {width - 8, row})) clicked = i;
        const bool hover = ImGui::IsItemHovered();
        if (hover)
        {
            ImGui::SetMouseCursor(ImGuiMouseCursor_Hand);
            if (choice.tooltip) typography::tooltip(choice.tooltip, font);
        }
        if (choice.active) selected = i;
        const ImU32 color = choice.danger ? IM_COL32(245,104,119,255)
            : (hover || choice.active ? IM_COL32_WHITE : IM_COL32(255,255,255,207));
        draw_label_clipped(draw, font, 15, {at.x+31,at.y+5}, start.x+width-10, color, choice.label);
        ImGui::PopID();
    }
    // Animate in row coordinates so scrolling and panel movement carry the check with them.
    if (clicked >= 0) selected = choices[clicked].danger ? -1 : clicked;
    if (selected >= 0)
    {
        auto& motion = animations[ImGui::GetID("##list_check")];
        const int frame = ImGui::GetFrameCount();
        const float dt = ImGui::GetIO().DeltaTime;
        const float target = static_cast<float>(selected);
        if (motion.check_frame != frame - 1 || dt > .2f || ui_state::get_preferences().reduce_motion)
        {
            motion.check_row = target;
            motion.check_velocity = 0.f;
        }
        else
            advance_spring(motion.check_row, motion.check_velocity, target, 34.f, dt);
        motion.check_frame = frame;
        const float x = start.x + 14.f;
        const float cy = y + padding + motion.check_row * row + 13.f;
        const ImVec2 check[]{{x,cy},{x+3,cy+3},{x+9,cy-3}};
        draw->AddPolyline(check, 3, IM_COL32_WHITE, 0, 1.3f);
    }
    ImGui::SetCursorScreenPos({start.x, bottom});
    ImGui::Dummy({0, 4});
    ImGui::PopID();
    return clicked;
}

bool gui::option_combo(const char* label, int* current_item, const char* const items[], int item_count, int popup_max_height_in_items)
{
    if (!current_item || !items || item_count <= 0) return false;
    *current_item = std::clamp(*current_item, 0, item_count - 1);
    constexpr int inline_limit = 10;
    if (item_count <= inline_limit && ImGui::GetContentRegionAvail().x <= 300.f)
    {
        list_choice choices[inline_limit]{};
        for (int i = 0; i < item_count; ++i)
            choices[i] = {items[i], items[i], i == *current_item};
        const int clicked = option_list(label, {choices, static_cast<std::size_t>(item_count)});
        if (clicked < 0 || clicked == *current_item) return false;
        *current_item = clicked;
        return true;
    }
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

    draw_label_clipped(draw, font, 15.f,
        ImVec2(start.x + option_inset, start.y + (stacked ? 5.f : std::floor((row_height - 15.f) * 0.5f))),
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
    const bool open = ImGui::IsItemClicked();
    const bool active = open || ImGui::IsPopupOpen("##color_picker");
    anim.hover = gui::approach(anim.hover, hovered || active ? 1.0f : 0.0f, 16.f);

    ImDrawList* draw = ImGui::GetWindowDrawList();
    ImFont* font = gui::ui_font ? gui::ui_font : ImGui::GetFont();
    draw_option_row(draw, start, width, height, anim.hover);
    draw_label_clipped(draw, font, 15.f,
        ImVec2(start.x + option_inset, std::floor(start.y + (height - 15.f) * 0.5f)),
        start.x + width - 54.f, IM_COL32(226, 227, 236, 255), label);

    const float sw_h = 18.f;
    const float sw_y = std::floor(start.y + (height - sw_h) * 0.5f);
    const ImVec2 swatch_min(start.x + width - option_inset - 34.f, sw_y);
    const ImVec2 swatch_max(start.x + width - option_inset, sw_y + sw_h);
    draw->AddRectFilled(swatch_min, swatch_max, ImGui::ColorConvertFloat4ToU32(ImVec4(color[0], color[1], color[2], color[3])), 5.0f);
    draw->AddRect(swatch_min, swatch_max, active ? IM_COL32(255, 255, 255, 110) : IM_COL32(255, 255, 255, 38), 5.0f);

    ImVec4 current(color[0], color[1], color[2], color[3]);
    const bool changed = themes_page::color_popup(start, {start.x + width, start.y}, open, current, current);
    if (changed) {
        color[0] = current.x;
        color[1] = current.y;
        color[2] = current.z;
        color[3] = current.w;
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
    const float text_size = typography::caption;
    const ImVec2 extent = font->CalcTextSizeA(text_size, FLT_MAX, 0.0f, label, end);
    ImDrawList* draw = ImGui::GetWindowDrawList();
    draw->AddText(font, text_size, ImVec2(position.x + option_inset, position.y),
        IM_COL32(173, 176, 194, 255), label, end);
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
    typography::tooltip(text, ui_font);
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
    const float body_h = regular->CalcTextSizeA(typography::caption, FLT_MAX, text_wrap, detail).y;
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
        draw->AddText(bold, typography::caption, ImVec2(min_p.x + 12.0f, y),
            IM_COL32(255, 206, 126, 255), title);
        y += title_h + 3.0f;
    }
    draw->AddText(regular, typography::caption, ImVec2(min_p.x + 12.0f, y),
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
