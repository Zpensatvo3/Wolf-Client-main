#include "notification_renderer.hpp"
#include <algorithm>
#include <cfloat>
#include <cmath>
#include <string>
#include <unordered_set>

namespace
{
    constexpr float card_rounding = 10.f;

    ImU32 alpha(ImVec4 color, float amount)
    {
        color.w *= std::clamp(amount, 0.f, 1.f);
        return ImGui::ColorConvertFloat4ToU32(color);
    }

    ImVec4 tint(ImVec4 a, ImVec4 b, float amount)
    {
        return {
            a.x + (b.x - a.x) * amount,
            a.y + (b.y - a.y) * amount,
            a.z + (b.z - a.z) * amount,
            a.w
        };
    }

    std::string fit_text(ImFont* font, float size, float width, std::string value)
    {
        for (char& c : value)
            if (c == '\n' || c == '\r' || c == '\t') c = ' ';
        if (width <= 0.f) return {};
        if (font->CalcTextSizeA(size, FLT_MAX, 0.f, value.c_str()).x <= width) return value;
        const float dots = font->CalcTextSizeA(size, FLT_MAX, 0.f, "...").x;
        if (width <= dots) return {};
        const char* remaining = value.c_str();
        font->CalcTextSizeA(size, width - dots, 0.f, value.c_str(), nullptr, &remaining);
        value.resize(static_cast<std::size_t>(remaining - value.c_str()));
        return value + "...";
    }

    std::string fit_body(ImFont* font, float size, float width, const std::string& value)
    {
        if (value.empty() || width <= 0.f) return {};
        const char* begin = value.c_str();
        const char* end = begin + value.size();
        const char* split = font->CalcWordWrapPositionA(size / font->FontSize, begin, end, width);
        const auto newline = value.find('\n');
        if (newline != std::string::npos) split = std::min(split, begin + newline);
        if (split >= end) return fit_text(font, size, width, value);
        std::string first(begin, split);
        while (split < end && (*split == ' ' || *split == '\t' || *split == '\r' || *split == '\n')) ++split;
        if (split == end) return first;
        return first + '\n' + fit_text(font, size, width, std::string(split, end));
    }

    void grim_card_surface(ImDrawList* draw, ImVec2 minimum, ImVec2 maximum,
        ImVec4 top_color, ImVec4 bottom_color, float opacity)
    {
        const int first = draw->VtxBuffer.Size;
        draw->AddRectFilled(minimum, maximum, alpha(bottom_color, opacity), card_rounding);
        const float span = std::max(1.f, maximum.y - minimum.y);
        for (int index = first; index < draw->VtxBuffer.Size; ++index)
        {
            auto& vertex = draw->VtxBuffer[index];
            const float t = std::clamp((vertex.pos.y - minimum.y) / span, 0.f, 1.f);
            const ImU32 rgb = ImGui::ColorConvertFloat4ToU32(tint(top_color, bottom_color, t));
            // Retain the rounded mesh's antialiasing instead of covering its corners.
            vertex.col = (vertex.col & IM_COL32_A_MASK) | (rgb & ~IM_COL32_A_MASK);
        }
    }

    void draw_progress_rail(ImDrawList* draw, ImVec2 minimum, ImVec2 maximum,
        ImVec4 left_col, ImVec4 right_col, float remaining, float opacity)
    {
        const float rail_h = 3.5f;
        const float rail_left = minimum.x + 10.f;
        const float rail_right = maximum.x - 10.f;
        const float rail_y = maximum.y - 8.f;
        const float rail_w = rail_right - rail_left;
        if (rail_w <= 6.f) return;

        draw->AddRectFilled(ImVec2(rail_left, rail_y), ImVec2(rail_right, rail_y + rail_h),
            IM_COL32(255, 255, 255, static_cast<int>(32.f * opacity)), 1.75f);

        const float fill_w = rail_w * std::clamp(remaining, 0.f, 1.f);
        if (fill_w <= 1.5f) return;

        const float fill_right = rail_left + fill_w;
        const int first = draw->VtxBuffer.Size;
        draw->AddRectFilled(ImVec2(rail_left, rail_y), ImVec2(fill_right, rail_y + rail_h),
            alpha(left_col, opacity), 1.75f);
        for (int index = first; index < draw->VtxBuffer.Size; ++index)
        {
            auto& vertex = draw->VtxBuffer[index];
            const float t = std::clamp((vertex.pos.x - rail_left) / std::max(1.f, fill_w), 0.f, 1.f);
            const ImU32 rgb = ImGui::ColorConvertFloat4ToU32(tint(left_col, right_col, t));
            vertex.col = (vertex.col & IM_COL32_A_MASK) | (rgb & ~IM_COL32_A_MASK);
        }
    }

    void draw_rounded_segment(ImDrawList* draw, ImVec2 a, ImVec2 b, ImU32 color, float thickness)
    {
        draw->AddLine(a, b, color, thickness);
        const float cap = thickness * 0.5f;
        draw->AddCircleFilled(a, cap, color, 12);
        draw->AddCircleFilled(b, cap, color, 12);
    }

    void draw_status_symbol(ImDrawList* draw, ImVec2 center, ImU32 color,
        bool is_error_or_off, bool is_info, ImTextureID check_icon, ImTextureID cross_icon)
    {
        center.x = std::round(center.x);
        center.y = std::round(center.y);

        if (is_info)
        {
            draw->AddCircleFilled(ImVec2(center.x, center.y - 4.4f), 1.45f, color, 14);
            draw_rounded_segment(draw, ImVec2(center.x, center.y - 0.6f), ImVec2(center.x, center.y + 5.0f), color, 2.2f);
            return;
        }

        const ImTextureID texture = is_error_or_off ? cross_icon : check_icon;
        if (texture)
        {
            constexpr float half = 10.f;
            draw->AddImage(
                texture,
                ImVec2(center.x - half, center.y - half),
                ImVec2(center.x + half, center.y + half),
                ImVec2(0.f, 0.f),
                ImVec2(1.f, 1.f),
                color);
            return;
        }

        if (is_error_or_off)
        {
            constexpr float arm = 6.2f, half_stroke = 1.05f, rotation = .70710678f;
            const ImVec2 outline[] = {
                {-half_stroke, -arm}, {half_stroke, -arm}, {half_stroke, -half_stroke},
                {arm, -half_stroke}, {arm, half_stroke}, {half_stroke, half_stroke},
                {half_stroke, arm}, {-half_stroke, arm}, {-half_stroke, half_stroke},
                {-arm, half_stroke}, {-arm, -half_stroke}, {-half_stroke, -half_stroke}
            };
            ImVec2 points[12];
            for (int i = 0; i < 12; ++i)
                points[i] = ImVec2(center.x + (outline[i].x - outline[i].y) * rotation,
                    center.y + (outline[i].x + outline[i].y) * rotation);
            draw->AddConcavePolyFilled(points, 12, color);
            return;
        }

        constexpr float stroke = 2.5f;
        const ImVec2 p0(center.x - 5.6f, center.y + 0.5f);
        const ImVec2 p1(center.x - 1.4f, center.y + 4.7f);
        const ImVec2 p2(center.x + 6.2f, center.y - 4.5f);
        draw->PathClear();
        draw->PathLineTo(p0);
        draw->PathLineTo(p1);
        draw->PathLineTo(p2);
        draw->PathStroke(color, ImDrawFlags_None, stroke);
        const float cap = stroke * 0.5f;
        draw->AddCircleFilled(p0, cap, color, 12);
        draw->AddCircleFilled(p1, cap, color, 12);
        draw->AddCircleFilled(p2, cap, color, 12);
    }
}

void gui::notification_ui::renderer::render(const services::notifications::snapshot& snapshot,
    const ImGuiViewport& viewport, const appearance& style)
{
    namespace model = services::notifications;
    if (snapshot.entries.empty()) { clear(); return; }
    constexpr float margin = 16.f, title_size = 15.f, body_size = 12.5f;
    const float compact_width = std::min(218.f, viewport.Size.x - margin * 2.f);
    const float full_width = std::min(258.f, viewport.Size.x - margin * 2.f);
    if (compact_width < 120.f || viewport.Size.y < 64.f || !std::isfinite(compact_width)) { clear(); return; }
    const int position = std::clamp(snapshot.settings.position, 0, 3);
    if (position_ != position) { animations_.clear(); position_ = position; }
    const bool left = position >= 2, top = position == 1 || position == 3;
    ImFont* font = style.font ? style.font : ImGui::GetFont();
    ImFont* bold_font = style.bold_font ? style.bold_font : font;
    ImDrawList* draw = ImGui::GetForegroundDrawList();

    // Pure dark/black card surface without colored ambient background glow.
    const ImVec4 surface_base(0.015f, 0.015f, 0.018f, 0.95f);
    const ImVec4 surface_top_base(0.032f, 0.032f, 0.036f, 0.95f);
    const ImVec4 text_primary(0.957f, 0.945f, 0.969f, 1.f);
    const ImVec4 text_muted(0.694f, 0.675f, 0.737f, 1.f);
    const ImVec4 active_green(0.18f, 0.92f, 0.48f, 1.f);
    const ImVec4 disabled_red(0.98f, 0.28f, 0.36f, 1.f);

    const float dt = ImGui::GetIO().DeltaTime;
    std::unordered_set<std::uint64_t> alive;
    float offset = 0.f;
    draw->PushClipRect(viewport.Pos, ImVec2(viewport.Pos.x + viewport.Size.x, viewport.Pos.y + viewport.Size.y), true);
    for (const auto& item : snapshot.entries)
    {
        const auto motion = model::animation(item, snapshot.now, snapshot.settings.duration, style.reduce_motion);
        if (motion.remaining <= 0.f) continue;

        const bool is_module = item.type == model::kind::module_on || item.type == model::kind::module_off;
        const bool is_error = item.type == model::kind::error;
        const bool is_off = item.type == model::kind::module_off;
        const bool is_info = item.type == model::kind::info;
        const char* title = item.title.empty()
            ? (is_error ? "Failed" : is_info ? "Notification" : "Completed") : item.title.c_str();
        const float width = (is_module || item.body.empty()) ? compact_width : full_width;
        constexpr float text_left_pad = 15.f;
        constexpr float right_icon_zone = 42.f;
        const float wrap = std::max(40.f, width - text_left_pad - right_icon_zone);
        const std::string heading = fit_text(bold_font, title_size, wrap, title);
        const std::string body = is_module ? std::string{} : fit_body(font, body_size, width - text_left_pad * 2.f, item.body);
        const float body_height = body.empty() ? 0.f : font->CalcTextSizeA(body_size, FLT_MAX, 0.f, body.c_str()).y;
        const float height = body.empty() ? 62.f : 50.f + body_height;
        if (offset + height > viewport.Size.y - margin * 2.f) break;

        alive.insert(item.id);
        auto [it, inserted] = animations_.try_emplace(item.id, state{offset, 0.f});
        auto& anim = it->second;
        anim.offset = model::approach(anim.offset, offset, dt, style.reduce_motion);
        // A refreshed duplicate may revive a fading card. Ease that increase,
        // but keep exit opacity analytic so removal never cuts a visible tail.
        anim.alpha = motion.alpha < anim.alpha ? motion.alpha :
            model::approach(anim.alpha, motion.alpha, dt, style.reduce_motion);
        const float opacity = anim.alpha;
        const float slide = style.reduce_motion ? 0.f : motion.slide * 20.f;
        const float x = std::round(viewport.Pos.x + (left ? margin - slide : viewport.Size.x - width - margin + slide));
        const float y = std::round(viewport.Pos.y + (top ? margin + anim.offset : viewport.Size.y - margin - height - anim.offset));
        offset += height + 8.f;
        if (opacity <= .001f) continue;

        const ImVec2 minimum(x, y), maximum(x + width, y + height);
        const ImVec4 semantic = (is_off || is_error) ? disabled_red : (is_info ? style.accent : active_green);

        // Pure black rounded card surface without background glow or shadow bleed
        grim_card_surface(draw, minimum, maximum, surface_top_base, surface_base, opacity);

        // Prominent status-colored border around the pure black rounded card
        const ImVec4 border_tint = tint(ImVec4(1.f, 1.f, 1.f, 1.f), semantic, .92f);
        draw->AddRect(minimum, maximum, alpha(border_tint, .82f * opacity), card_rounding, 0, 1.6f);
        draw->AddLine(
            ImVec2(minimum.x + card_rounding, minimum.y + 1.5f),
            ImVec2(maximum.x - card_rounding, minimum.y + 1.5f),
            alpha(border_tint, .45f * opacity), 1.f);

        const float content_center_y = y + (height - 8.f) * 0.5f;

        // Title and optional body copy on the left
        const ImVec4 clip(x + text_left_pad, y + 6.f, maximum.x - right_icon_zone, maximum.y - 12.f);
        const float title_y = body.empty() ? std::round(content_center_y - title_size * 0.5f) : y + 11.f;
        draw->AddText(bold_font, title_size, ImVec2(x + text_left_pad, title_y),
            alpha(text_primary, opacity), heading.c_str(), nullptr, 0.f, &clip);
        if (!body.empty())
        {
            const ImVec4 body_clip(x + text_left_pad, y + 28.f, maximum.x - text_left_pad, maximum.y - 12.f);
            draw->AddText(font, body_size, ImVec2(x + text_left_pad, y + 30.f),
                alpha(text_muted, opacity), body.c_str(), nullptr, 0.f, &body_clip);
        }

        // Right-side smooth status symbol: crisp PNG icon (with vector fallback)
        const ImVec2 icon_center(maximum.x - 24.f, body.empty() ? content_center_y : y + 20.f);
        draw_status_symbol(draw, icon_center, alpha(semantic, opacity),
            is_off || is_error, is_info, style.check_icon, style.cross_icon);

        // Theme-colored duration progress bar along the bottom edge
        draw_progress_rail(draw, minimum, maximum, style.accent, style.secondary, motion.remaining, opacity);
    }
    draw->PopClipRect();
    std::erase_if(animations_, [&](const auto& pair) { return !alive.contains(pair.first); });
}
