#pragma once

#include "../modules/core/setting_schema.hpp"
#include "../modules/core/settings_store.hpp"
#include "../gui/widgets.hpp"
#include <cstring>
#include <vector>

namespace gui::settings
{
    template<class Config>
    void render(Config& candidate, std::span<const modules::settings::descriptor<Config>> schema)
    {
        using modules::settings::control;
        const char* pending_section = nullptr;
        for (const auto& d : schema)
        {
            if (d.section_header && *d.section_header)
                pending_section = d.section_header;
            if (!d.visible || (d.visible_if && !(candidate.*d.visible_if)) || (d.condition && !d.condition(candidate))) continue;
            if (pending_section)
            {
                gui::option_section(pending_section);
                pending_section = nullptr;
            }
            const char* title = d.title.english;
            const char* format = d.format;
            ImGui::PushID(d.key);
            switch (d.type)
            {
            case control::color: gui::option_color(title, candidate.*d.float_array); break;
            case control::string_list: break; // Custom pickers own list selection UI.
            case control::real_pair:
            {
                auto& raw = candidate.*d.float_pair;
                float values[]{raw[0] * d.display_scale, raw[1] * d.display_scale};
                if (gui::option_range(title, values, d.minimum * d.display_scale, d.maximum * d.display_scale, format)) {
                    raw[0] = values[0] / d.display_scale; raw[1] = values[1] / d.display_scale;
                }
                break;
            }
            case control::integer_pair:
                gui::option_range(title, candidate.*d.int_pair, d.integer_minimum, d.integer_maximum, format);
                break;
            case control::integer:
            {
                const int minimum = d.minimum_from
                    ? std::clamp(candidate.*d.minimum_from, d.integer_minimum, d.integer_maximum)
                    : d.integer_minimum;
                gui::option_slider(title, &(candidate.*d.integer_value), (std::max)(minimum, d.integer_display_minimum),
                    (std::max)(minimum, d.integer_display_maximum), format);
                break;
            }
            case control::toggle:
                gui::option_toggle(title, &(candidate.*d.boolean));
                break;
            case control::number:
                gui::option_slider(title, &(candidate.*d.scalar), d.number_display_minimum, d.number_display_maximum, format);
                break;
            case control::range:
            {
                float values[]{candidate.*d.scalar, candidate.*d.upper};
                gui::option_range(title, values, d.minimum, d.maximum, format);
                candidate.*d.scalar = values[0]; candidate.*d.upper = values[1];
                break;
            }
            case control::choice:
            {
                std::vector<const char*> names;
                names.reserve(d.choices.size());
                for (const auto& option : d.choices) names.push_back(option.english);
                int index = d.selected(candidate);
                if (!d.choice_values.empty()) {
                    const auto found = std::find(d.choice_values.begin(), d.choice_values.end(), index);
                    index = found == d.choice_values.end() ? 0 : static_cast<int>(found - d.choice_values.begin());
                }
                if (gui::option_combo(title, &index, names.data(), static_cast<int>(names.size())))
                    d.select(candidate, d.choice_values.empty() ? index : d.choice_values[index]);
                break;
            }
            }
            if (d.description && *d.description)
                gui::option_tooltip(d.description);
            ImGui::PopID();
        }
    }

    struct preset_option
    {
        const char* label = "";
        const char* tooltip = nullptr;
        bool active = false;
    };

    inline bool preset_row(const char* label, bool active = false, bool danger = false)
    {
        const ImVec2 at = ImGui::GetCursorScreenPos();
        const float width = (std::max)(1.f, ImGui::GetContentRegionAvail().x);
        const bool clicked = ImGui::InvisibleButton(label, {width, 30.f});
        const bool hovered = ImGui::IsItemHovered();
        if (hovered) ImGui::SetMouseCursor(ImGuiMouseCursor_Hand);
        if (!ImGui::IsItemVisible()) return clicked;

        auto* draw = ImGui::GetWindowDrawList();
        const ImVec2 end{at.x + width, at.y + 30.f};
        const auto accent = ImGui::GetStyleColorVec4(ImGuiCol_CheckMark);
        const auto ink = danger ? ImVec4(1.f,.43f,.45f,1.f) : accent;
        const auto fill = active || danger ? ink : ImVec4(1,1,1,1);
        const float opacity = active ? (hovered ? .19f : .12f) : (hovered ? .08f : .032f);
        draw->AddRectFilled(at,end,ImGui::GetColorU32(ImVec4(fill.x,fill.y,fill.z,opacity)),5.f);
        const ImU32 color = active || danger ? ImGui::GetColorU32(ink) : ImGui::GetColorU32(ImGuiCol_Text);
        const ImVec4 clip{at.x+8.f,at.y,end.x-24.f,end.y};
        draw->AddText(ImGui::GetFont(),15.f,{at.x+9.f,at.y+7.f},color,label,
            std::strstr(label, "##"),0.f,&clip);
        if (active) {
            const float x = end.x-15.f, y = at.y+15.f;
            draw->AddLine({x-4.f,y},{x-1.f,y+3.f},color,1.6f);
            draw->AddLine({x-1.f,y+3.f},{x+5.f,y-4.f},color,1.6f);
        }
        return clicked;
    }

    inline int render_presets(std::span<const preset_option> presets, const char* section_title = "Presets")
    {
        if (presets.empty()) return -1;
        if (section_title && *section_title) gui::option_section(section_title);
        int clicked = -1;
        for (int i = 0; i < static_cast<int>(presets.size()); ++i)
        {
            const auto& preset = presets[i];
            ImGui::PushID(i);
            if (preset_row(preset.label, preset.active)) clicked = i;
            if (preset.tooltip && *preset.tooltip) gui::option_tooltip(preset.tooltip);
            ImGui::PopID();
        }
        return clicked;
    }

    template<class Config>
    bool edit(modules::settings::store<Config>& settings,
        std::span<const modules::settings::descriptor<Config>> schema, auto&& panel)
    {
        return settings.update([&](Config& candidate) {
            panel(candidate);
            return modules::settings::normalize(candidate, schema);
        });
    }

    template<class Config>
    bool render(modules::settings::store<Config>& settings,
        std::span<const modules::settings::descriptor<Config>> schema)
    {
        return settings.update([&](Config& candidate) {
            render(candidate, schema);
            return modules::settings::normalize(candidate, schema);
        });
    }
}
