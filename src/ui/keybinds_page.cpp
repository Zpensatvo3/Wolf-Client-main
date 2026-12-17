#ifndef NOMINMAX
#define NOMINMAX
#endif
#include "keybinds_page.hpp"
#include "keybinds_model.hpp"
#include "keyboard_layout.hpp"
#include "workspace_style.hpp"
#include "../configs/keybind_profile.hpp"
#include "../gui/gui.hpp"
#include "../gui/ui_state.hpp"
#include "../gui/widgets.hpp"
#include "../gui/control_draw.hpp"
#include "../gui/popup_controls.hpp"
#include <algorithm>
#include <array>
#include <cctype>
#include <cmath>
#include <cstdio>

namespace
{
    namespace ws = gui::workspace_style;

    struct runtime
    {
        int selected = 0;
        char search[96]{};
        bool focus_search = false;
        std::string category;
        std::array<float, 104> hover{}, selection{};
        float reveal = 0.f;
        float save_toggle = -1.f;
        int scroll_selected = 0;
        std::string scroll_search;
        std::string scroll_category;
    } state;

    ImFont* regular() { return gui::ui_font ? gui::ui_font : ImGui::GetFont(); }
    ImFont* bold() { return gui::ui_bold_font ? gui::ui_bold_font : ImGui::GetFont(); }

    ImU32 accent_u32() { return gui::get_dynamic_color(); }
    ImU32 tint(float alpha) { return ws::with_alpha(accent_u32(), alpha); }

    std::string title(std::string value)
    {
        bool next = true;
        for (char& c : value)
        {
            if (next) c = static_cast<char>(std::toupper(static_cast<unsigned char>(c)));
            next = c == ' ';
        }
        return value;
    }

    void save_feedback()
    {
        if (!configs::keybind_profile::flush(true))
            gui::push_workspace_toast(configs::keybind_profile::status(), false);
    }

    void keyboard_deck(float width)
    {
        const auto layout = gui::keyboard_layout::measure(width - 20.f);
        const float unit = layout.unit;
        const float gap = gui::keyboard_layout::gap(unit);
        const float deck_h = layout.height + 20.f + (layout.scroll ? 10.f : 0.f);

        const ImVec2 deck_pos = ImGui::GetCursorScreenPos();
        const ImVec2 deck_max(deck_pos.x + width, deck_pos.y + deck_h);
        ws::surface_card(ImGui::GetWindowDrawList(), deck_pos, deck_max, 9.f, true);

        ImGui::SetCursorScreenPos(ImVec2(deck_pos.x + 10.f, deck_pos.y + 10.f));
        ImGui::PushStyleVar(ImGuiStyleVar_WindowPadding, ImVec2(0.f, 0.f));
        ImGui::PushStyleVar(ImGuiStyleVar_ScrollbarSize, 6.f);
        ImGui::PushStyleColor(ImGuiCol_ChildBg, IM_COL32(0, 0, 0, 0));
        ImGui::SetNextWindowContentSize({layout.width, 0.f});
        if (ImGui::BeginChild("##keyboard_layout", {width - 20.f, layout.height + (layout.scroll ? 10.f : 0.f)}, ImGuiChildFlags_None,
            ImGuiWindowFlags_HorizontalScrollbar | ImGuiWindowFlags_NoScrollWithMouse))
        {
            const auto top = ImGui::GetCursorScreenPos();
            const auto assigned = gui::keybinds_model::counts();
            auto* draw = ImGui::GetWindowDrawList();

            for (std::size_t i = 0; i < std::size(platform::keys::keyboard); ++i)
            {
                const auto& key = platform::keys::keyboard[i];
                const ImVec2 minimum(std::floor(top.x + key.x * unit), std::floor(top.y + key.y * unit));
                const ImVec2 size(std::floor(key.w * unit - gap), std::floor(key.h * unit - gap));
                const ImVec2 maximum(minimum.x + size.x, minimum.y + size.y);

                ImGui::PushID(key.code);
                ImGui::SetCursorScreenPos(minimum);
                if (ImGui::InvisibleButton("##key", size))
                    state.selected = key.code;
                const bool hovered = ImGui::IsItemHovered();
                const bool selected = state.selected == key.code;
                const bool reserved = platform::keys::reserved_reason(key.code) != nullptr;
                const bool bound = assigned[key.code] > 0;
                if (hovered) ImGui::SetMouseCursor(ImGuiMouseCursor_Hand);

                state.hover[i] = gui::approach(state.hover[i], hovered ? 1.f : 0.f, 18.f);
                state.selection[i] = gui::approach(state.selection[i], selected ? 1.f : 0.f, 18.f);
                const float highlight = std::max(state.selection[i], state.hover[i] * 0.45f);

                const ImU32 base_fill = reserved ? IM_COL32(15, 15, 19, 255) : IM_COL32(21, 21, 27, 255);
                draw->AddRectFilled(minimum, maximum, base_fill, 5.f);
                if (bound || highlight > 0.005f)
                {
                    const float fill_a = (bound ? 0.10f : 0.f) + 0.16f * highlight;
                    draw->AddRectFilled(minimum, maximum, tint(fill_a), 5.f);
                }
                const ImU32 border = highlight > 0.02f
                    ? tint(0.35f + highlight * 0.50f)
                    : (bound ? tint(0.36f) : (reserved ? ws::hairline_soft : ws::hairline_strong));
                draw->AddRect(minimum, maximum, border, 5.f, 0, selected ? 1.5f : 1.f);

                const ImU32 legend_col = selected ? ws::text_primary
                    : (reserved ? ws::text_muted : (bound ? ws::text_primary : ws::text_secondary));
                gui::control_draw::centered_label(draw,
                    gui::keyboard_layout::single_character(key) ? bold() : regular(),
                    gui::keyboard_layout::font_size(key) - 0.5f, minimum, maximum, legend_col,
                    gui::keyboard_layout::legend(key), {2.f, 2.f});

                if (bound)
                    draw->AddCircleFilled({maximum.x - 4.5f, minimum.y + 4.5f}, 2.0f, accent_u32(), 10);

                if (hovered)
                {
                    ImGui::PushStyleVar(ImGuiStyleVar_WindowPadding, ImVec2(11.f, 8.f));
                    ImGui::PushStyleVar(ImGuiStyleVar_WindowRounding, 7.f);
                    ImGui::PushStyleColor(ImGuiCol_PopupBg, ImVec4(0.05f, 0.05f, 0.07f, 0.98f));
                    ImGui::PushStyleColor(ImGuiCol_Border, ImVec4(1.f, 1.f, 1.f, 0.14f));
                    ImGui::BeginTooltip();
                    {
                        gui::typography::scoped_font tooltip_font(regular(), 13.5f);
                        ImGui::PushTextWrapPos(ImGui::GetCursorPosX() + 220.f);
                        ImGui::PushFont(bold());
                        ImGui::TextUnformatted(platform::keys::label(key.code).c_str());
                        ImGui::PopFont();
                        if (reserved) ImGui::TextDisabled("Reserved key");
                        for (const auto* entry : modules::get_modules())
                            if (gui::keybinds_model::visible(entry) && entry->get_keybind() == key.code)
                                ImGui::TextUnformatted(title(entry->get_name()).c_str());
                        ImGui::PopTextWrapPos();
                    }
                    ImGui::EndTooltip();
                    ImGui::PopStyleColor(2);
                    ImGui::PopStyleVar(2);
                }
                ImGui::PopID();
            }
            ImGui::SetCursorScreenPos(top);
            ImGui::Dummy({layout.width, layout.height});
        }
        ImGui::EndChild();
        ImGui::PopStyleColor();
        ImGui::PopStyleVar(2);

        ImGui::SetCursorScreenPos(ImVec2(deck_pos.x, deck_max.y + 12.f));
    }

    void search_field(float width)
    {
        const auto minimum = ImGui::GetCursorScreenPos();
        const float height = ImGui::GetFrameHeight();
        const float icon_width = 30.f;
        const ImVec2 maximum(minimum.x + width, minimum.y + height);
        auto* draw = ImGui::GetWindowDrawList();
        const bool hovered = ImGui::IsWindowHovered(ImGuiHoveredFlags_AllowWhenBlockedByActiveItem) &&
            ImGui::IsMouseHoveringRect(minimum, maximum);
        draw->AddRectFilled(minimum, maximum,
            ImGui::GetColorU32(hovered ? ImGuiCol_FrameBgHovered : ImGuiCol_FrameBg), ImGui::GetStyle().FrameRounding);
        draw->AddRect(minimum, maximum, ws::hairline, ImGui::GetStyle().FrameRounding);

        ImGui::BeginGroup();
        if (state.focus_search) { ImGui::SetKeyboardFocusHere(); state.focus_search = false; }
        const bool icon_clicked = hovered && ImGui::GetMousePos().x >= maximum.x - icon_width &&
            ImGui::IsMouseClicked(ImGuiMouseButton_Left);
        ImGui::PushStyleVar(ImGuiStyleVar_FrameBorderSize, 0.f);
        ImGui::PushStyleColor(ImGuiCol_FrameBg, ImVec4(0.f, 0.f, 0.f, 0.f));
        ImGui::SetNextItemWidth(std::max(40.f, width - icon_width));
        ImGui::InputTextWithHint("##module_search", "Filter modules to bind...", state.search, IM_ARRAYSIZE(state.search));
        const bool active = ImGui::IsItemActive();
        ImGui::PopStyleColor();
        ImGui::PopStyleVar();
        if (icon_clicked) state.focus_search = true;

        const ImU32 color = active ? accent_u32() : ws::text_muted;
        const ImVec2 center(maximum.x - icon_width * 0.5f - 1.f, minimum.y + height * 0.5f - 1.f);
        draw->AddCircle(center, 4.3f, color, 16, 1.4f);
        draw->AddLine({center.x + 3.f, center.y + 3.f}, {center.x + 6.5f, center.y + 6.5f}, color, 1.4f);
        if (active) draw->AddRect(minimum, maximum, tint(0.55f), ImGui::GetStyle().FrameRounding);
        ImGui::SameLine(0.f, 0.f);
        ImGui::Dummy({icon_width, height});
        ImGui::EndGroup();
    }

    void assignment_panel(float width, float height)
    {
        const ImVec2 pos = ImGui::GetCursorScreenPos();
        const ImVec2 max_p(pos.x + width, pos.y + height);
        ws::surface_card(ImGui::GetWindowDrawList(), pos, max_p, 9.f, false);

        ImGui::SetCursorScreenPos(ImVec2(pos.x + 14.f, pos.y + 14.f));
        const float inner_w = std::max(1.f, width - 28.f);
        const float inner_h = std::max(1.f, height - 28.f);

        ImGui::PushStyleColor(ImGuiCol_ChildBg, IM_COL32(0, 0, 0, 0));
        if (ImGui::BeginChild("##keybind_picker", {inner_w, inner_h}, ImGuiChildFlags_None,
            ImGuiWindowFlags_NoScrollbar | ImGuiWindowFlags_NoScrollWithMouse))
        {
            if (!state.selected)
            {
                auto* draw = ImGui::GetWindowDrawList();
                const ImVec2 p = ImGui::GetCursorScreenPos();
                const float cy = p.y + std::max(18.f, inner_h * 0.34f);
                const char* headline = "Select a key above to manage its bindings";
                const char* sub = "Accent-lit keys have assignments. Esc, Insert, End and Windows keys are reserved.";
                const ImVec2 hsz = bold()->CalcTextSizeA(14.5f, FLT_MAX, 0.f, headline);
                const ImVec2 ssz = regular()->CalcTextSizeA(12.5f, FLT_MAX, inner_w - 24.f, sub);
                draw->AddText(bold(), 14.5f, ImVec2(p.x + std::max(0.f, (inner_w - hsz.x) * 0.5f), cy), ws::text_primary, headline);
                draw->AddText(regular(), 12.5f, ImVec2(p.x + std::max(0.f, (inner_w - ssz.x) * 0.5f), cy + 24.f),
                    ws::text_muted, sub, nullptr, inner_w - 24.f);
            }
            else
            {
                ImGui::PushStyleVar(ImGuiStyleVar_Alpha, ImGui::GetStyle().Alpha * std::max(0.15f, state.reveal));
                auto* draw = ImGui::GetWindowDrawList();
                const ImVec2 top = ImGui::GetCursorScreenPos();

                // Selected key badge + assigned summary
                const auto selected_label = platform::keys::label(state.selected);
                const float badge_w = std::max(44.f, bold()->CalcTextSizeA(13.f, FLT_MAX, 0.f, selected_label.c_str()).x + 18.f);
                const ImVec2 bmin(top.x, top.y);
                const ImVec2 bmax(top.x + badge_w, top.y + 24.f);
                draw->AddRectFilled(bmin, bmax, tint(0.16f), 5.f);
                draw->AddRect(bmin, bmax, tint(0.48f), 5.f);
                gui::control_draw::centered_label(draw, bold(), 13.f, bmin, bmax, ws::text_primary, selected_label.c_str(), {4.f, 2.f});

                std::string assignments;
                for (const auto* entry : modules::get_modules())
                {
                    if (!gui::keybinds_model::visible(entry) || entry->get_keybind() != state.selected) continue;
                    if (!assignments.empty()) assignments += ", ";
                    assignments += title(entry->get_name());
                }

                const char* reason = platform::keys::reserved_reason(state.selected);
                const ImVec4 clip(top.x + badge_w + 10.f, top.y, top.x + inner_w, top.y + 24.f);
                draw->AddText(regular(), 13.f, ImVec2(top.x + badge_w + 10.f, top.y + 4.f),
                    reason ? ws::danger_col : (assignments.empty() ? ws::text_muted : ws::text_secondary),
                    reason ? reason : (assignments.empty() ? "Unassigned key" : assignments.c_str()),
                    nullptr, 0.f, &clip);
                ImGui::Dummy({inner_w, 28.f});
                if (ImGui::IsItemHovered() && !assignments.empty())
                    ImGui::SetTooltip("%s", assignments.c_str());

                const bool narrow = inner_w < 360.f;
                const float category_w = narrow ? inner_w : 168.f;
                search_field(narrow ? inner_w : inner_w - category_w - 8.f);
                if (!narrow) ImGui::SameLine(0.f, 8.f);
                ImGui::SetNextItemWidth(category_w);
                const auto cat_min = ImGui::GetCursorScreenPos();
                const bool cat_hov = ImGui::IsWindowHovered() && ImGui::IsMouseHoveringRect(cat_min,
                    {cat_min.x + category_w, cat_min.y + ImGui::GetFrameHeight()});
                const auto cat_bg = ImGui::GetStyleColorVec4(cat_hov ? ImGuiCol_FrameBgHovered : ImGuiCol_FrameBg);
                {
                    gui::popup_controls::style category_popup_style(true);
                    ImGui::PushStyleColor(ImGuiCol_Button, cat_bg);
                    ImGui::PushStyleColor(ImGuiCol_ButtonHovered, cat_bg);
                    const bool category_open = ImGui::BeginCombo("##category",
                        state.category.empty() ? "All categories" : state.category.c_str());
                    ImGui::PopStyleColor(2);
                    if (category_open)
                    {
                        if (gui::popup_controls::choice("##all_categories", "All categories", state.category.empty(),
                            regular(), gui::get_dynamic_color().Value))
                            state.category.clear();
                        for (const auto& category : gui::keybinds_model::categories())
                            if (gui::popup_controls::choice(category.c_str(), category.c_str(), state.category == category,
                                regular(), gui::get_dynamic_color().Value))
                                state.category = category;
                        ImGui::EndCombo();
                    }
                }

                ImGui::Dummy({0.f, 4.f});
                const auto list = gui::keybinds_model::filtered(state.search, state.category);
                const float error_h = configs::keybind_profile::healthy() ? 0.f : 22.f;
                const float list_h = std::max(40.f, ImGui::GetContentRegionAvail().y - error_h);

                ImGui::PushStyleVar(ImGuiStyleVar_WindowPadding, ImVec2(0.f, 0.f));
                if (ImGui::BeginChild("##module_selection", {inner_w, list_h}, ImGuiChildFlags_None,
                    ImGuiWindowFlags_NoScrollbar | ImGuiWindowFlags_NoScrollWithMouse))
                {
                    const bool reset_scroll = state.scroll_selected != state.selected ||
                        state.scroll_search != state.search ||
                        state.scroll_category != state.category;
                    if (reset_scroll)
                    {
                        state.scroll_selected = state.selected;
                        state.scroll_search = state.search;
                        state.scroll_category = state.category;
                    }
                    ws::smooth_scroll(gui::ui_state::get_preferences().reduce_motion, false, reset_scroll);
                    std::string current_cat;
                    for (auto* entry : list)
                    {
                        const auto cat = gui::keybinds_model::category(*entry);
                        if (current_cat != cat)
                        {
                            if (!current_cat.empty()) ImGui::Dummy({0.f, 4.f});
                            current_cat = std::string(cat);
                            ImGui::GetWindowDrawList()->AddText(bold(), 11.5f, ImGui::GetCursorScreenPos(), ws::text_muted, current_cat.c_str());
                            ImGui::Dummy({inner_w, 18.f});
                        }
                        ImGui::PushID(entry->get_id());
                        const ImVec2 p = ImGui::GetCursorScreenPos();
                        const float row_w = ImGui::GetContentRegionAvail().x;
                        constexpr float row_h = 36.f;
                        const bool is_assigned = entry->get_keybind() == state.selected;

                        ImGui::BeginDisabled(reason != nullptr && !is_assigned);
                        const bool clicked = ImGui::InvisibleButton("##assign", {std::max(1.f, row_w - 36.f), row_h});
                        const bool hov = ImGui::IsItemHovered();
                        if (hov) ImGui::SetMouseCursor(ImGuiMouseCursor_Hand);

                        auto* rdraw = ImGui::GetWindowDrawList();
                        gui::list_row_background(p, {p.x + row_w, p.y + row_h}, hov, is_assigned);

                        const auto mod_name = title(entry->get_name());
                        const ImVec4 nclip(p.x + 12.f, p.y, p.x + std::max(24.f, row_w - 190.f), p.y + row_h);
                        rdraw->AddText(bold(), 13.5f, {p.x + 12.f, p.y + 10.f}, ws::text_primary, mod_name.c_str(), nullptr, 0.f, &nclip);

                        const auto binding = platform::keys::label(entry->get_keybind());
                        gui::control_draw::centered_label(rdraw, regular(), 12.5f,
                            {p.x + row_w - 186.f, p.y}, {p.x + row_w - 104.f, p.y + row_h},
                            entry->get_keybind() ? ws::text_secondary : ws::text_muted, binding.c_str(), {3.f, 2.f});

                        const ImVec2 act_min(p.x + row_w - 100.f, p.y + 5.f);
                        const ImVec2 act_max(p.x + row_w - 38.f, p.y + row_h - 5.f);
                        rdraw->AddRectFilled(act_min, act_max,
                            is_assigned ? tint(0.18f) : IM_COL32(255, 255, 255, hov ? 16 : 9), 5.f);
                        gui::control_draw::centered_label(rdraw, bold(), 12.f, act_min, act_max,
                            is_assigned ? accent_u32() : ws::text_primary, is_assigned ? "Unbind" : "Bind", {2.f, 1.f});

                        if (clicked)
                        {
                            const bool changed = is_assigned
                                ? gui::keybinds_model::clear(*entry)
                                : gui::keybinds_model::assign(*entry, state.selected);
                            if (changed) save_feedback();
                        }
                        ImGui::EndDisabled();

                        ImGui::SetCursorScreenPos({p.x + row_w - 33.f, p.y + 3.f});
                        ImGui::BeginDisabled(entry->get_keybind() == 0);
                        if (gui::icon_action("##clear_binding", "\xEF\x80\x8D", "x", "Remove binding", true))
                        {
                            if (gui::keybinds_model::clear(*entry)) save_feedback();
                        }
                        ImGui::EndDisabled();
                        ImGui::SetCursorScreenPos({p.x, p.y + row_h + 4.f});
                        ImGui::PopID();
                    }
                    if (!list.empty()) ImGui::Dummy({0.f, 0.f});
                    if (list.empty())
                    {
                        ImGui::Dummy({0.f, 10.f});
                        ImGui::TextDisabled("No matching modules.");
                    }
                }
                ImGui::EndChild();
                ImGui::PopStyleVar();

                if (!configs::keybind_profile::healthy())
                    ImGui::TextColored({0.95f, 0.42f, 0.48f, 1.f}, "%s", configs::keybind_profile::status().c_str());

                ImGui::PopStyleVar();
            }
        }
        ImGui::EndChild();
        ImGui::PopStyleColor();
    }
}

void gui::keybinds_page::reset() { state = {}; }

void gui::keybinds_page::render_storage_consent()
{
    using namespace configs::keybind_profile;
    if (storage_consent() == consent::pending && !ImGui::IsPopupOpen("Save keybinds locally?"))
        ImGui::OpenPopup("Save keybinds locally?");

    ImGui::SetNextWindowPos(ImGui::GetMainViewport()->GetCenter(), ImGuiCond_Appearing, {.5f, .5f});
    ImGui::SetNextWindowSize({(std::min)(420.f, (std::max)(220.f, ImGui::GetMainViewport()->WorkSize.x - 32.f)), 0.f}, ImGuiCond_Always);
    ImGui::PushStyleVar(ImGuiStyleVar_WindowPadding, ImVec2(22.f, 20.f));
    ImGui::PushStyleVar(ImGuiStyleVar_WindowRounding, 10.f);
    ImGui::PushStyleVar(ImGuiStyleVar_PopupRounding, 10.f);
    ImGui::PushStyleVar(ImGuiStyleVar_WindowBorderSize, 1.f);
    ImGui::PushStyleVar(ImGuiStyleVar_ItemSpacing, ImVec2(8.f, 10.f));
    ImGui::PushStyleColor(ImGuiCol_PopupBg, ImVec4(.047f, .047f, .060f, 1.f));
    ImGui::PushStyleColor(ImGuiCol_Border, ImVec4(1.f, 1.f, 1.f, .12f));

    if (ImGui::BeginPopupModal("Save keybinds locally?", nullptr,
        ImGuiWindowFlags_NoTitleBar | ImGuiWindowFlags_AlwaysAutoResize | ImGuiWindowFlags_NoScrollbar))
    {
        {
            gui::typography::scoped_font body_font(regular(), 14.f);
            {
                gui::typography::scoped_font title_font(bold(), 17.5f);
                ImGui::TextUnformatted("Save keybinds locally?");
            }
            ImGui::PushStyleColor(ImGuiCol_Text, ws::text_secondary);
            ImGui::PushTextWrapPos(ImGui::GetCursorPosX() + ImGui::GetContentRegionAvail().x);
            ImGui::TextUnformatted("Allow OneStep to store your keybinds on this computer and restore them automatically next session?");
            ImGui::TextUnformatted("If declined, bindings remain session-only and previously saved bindings are cleared. You can change this anytime in Keybinds.");
            ImGui::PopTextWrapPos();
            ImGui::PopStyleColor();
            ImGui::Dummy({0.f, 4.f});

            const float half = (ImGui::GetContentRegionAvail().x - 8.f) * 0.5f;
            if (gui::action_button("Decline", {half, 36.f}, gui::action_tone::neutral))
            {
                if (!set_storage_consent(false)) gui::push_workspace_toast(status(), false);
                ImGui::CloseCurrentPopup();
            }
            ImGui::SameLine(0.f, 8.f);
            if (gui::action_button("Accept", {half, 36.f}, gui::action_tone::accent))
            {
                if (!set_storage_consent(true)) gui::push_workspace_toast(status(), false);
                ImGui::CloseCurrentPopup();
            }
        }
        ImGui::EndPopup();
    }
    ImGui::PopStyleColor(2);
    ImGui::PopStyleVar(5);
}

void gui::keybinds_page::render()
{
    typography::scoped_font workspace_font(regular(), 14.f);
    ImGui::PushID("keybinds_workspace");
    ImGui::PushStyleVar(ImGuiStyleVar_FramePadding, ImVec2(10.f, 7.f));
    ImGui::PushStyleVar(ImGuiStyleVar_FrameRounding, 7.f);
    ImGui::PushStyleVar(ImGuiStyleVar_ItemSpacing, ImVec2(8.f, 6.f));
    ImGui::PushStyleColor(ImGuiCol_ChildBg, IM_COL32(0, 0, 0, 0));
    ImGui::PushStyleColor(ImGuiCol_FrameBg, ImVec4(.052f, .052f, .068f, 1.f));
    ImGui::PushStyleColor(ImGuiCol_FrameBgHovered, ImVec4(.078f, .078f, .102f, 1.f));
    ImGui::PushStyleColor(ImGuiCol_FrameBgActive, ImVec4(.095f, .095f, .125f, 1.f));
    ImGui::PushStyleColor(ImGuiCol_CheckMark, gui::get_dynamic_color().Value);

    const ImVec2 avail = ImGui::GetContentRegionAvail();
    const ImVec2 top = ImGui::GetCursorScreenPos();
    auto* draw = ImGui::GetWindowDrawList();

    // Top control strip: Keyboard heading + bound count + Save locally toggle switch
    int bound_total = 0;
    for (int c : gui::keybinds_model::counts()) bound_total += c;
    char stat_buf[32]{};
    std::snprintf(stat_buf, sizeof(stat_buf), "%d bound", bound_total);

    draw->AddText(bold(), 13.f, ImVec2(top.x + 2.f, top.y + 6.f), ws::text_primary, "KEYBOARD LAYOUT");
    const float lbl_w = bold()->CalcTextSizeA(13.f, FLT_MAX, 0.f, "KEYBOARD LAYOUT").x;
    ws::badge(draw, bold(), 11.f, ImVec2(top.x + lbl_w + 12.f, top.y + 13.f),
        stat_buf, bound_total > 0 ? accent_u32() : ws::text_muted,
        bound_total > 0 ? tint(0.14f) : IM_COL32(255, 255, 255, 9),
        bound_total > 0 ? tint(0.35f) : ws::hairline);

    bool save_locally = configs::keybind_profile::storage_consent() == configs::keybind_profile::consent::accepted;
    const float toggle_row_w = 212.f;
    if (avail.x >= 380.f)
    {
        const ImVec2 tpos(top.x + avail.x - toggle_row_w, top.y);
        ImGui::SetCursorScreenPos(tpos);
        if (ImGui::InvisibleButton("##save_keybinds_toggle", {toggle_row_w, 26.f}))
        {
            save_locally = !save_locally;
            if (!configs::keybind_profile::set_storage_consent(save_locally))
                gui::push_workspace_toast(configs::keybind_profile::status(), false);
        }
        if (ImGui::IsItemHovered()) ImGui::SetMouseCursor(ImGuiMouseCursor_Hand);
        const float target = save_locally ? 1.f : 0.f;
        if (state.save_toggle < 0.f) state.save_toggle = target;
        else state.save_toggle = gui::approach(state.save_toggle, target, 18.f);
        const float eased = state.save_toggle * state.save_toggle * (3.f - 2.f * state.save_toggle);

        draw->AddText(regular(), 12.5f, ImVec2(tpos.x, tpos.y + 6.f), ws::text_secondary, "Save keybinds locally");
        const ImVec2 pill_min(tpos.x + toggle_row_w - 32.f, tpos.y + 4.f);
        const ImVec2 pill_max(tpos.x + toggle_row_w, tpos.y + 22.f);
        draw->AddRectFilled(pill_min, pill_max, ws::blend_u32(IM_COL32(34, 35, 44, 255), accent_u32(), eased), 9.f);
        draw->AddRect(pill_min, pill_max, eased > 0.2f ? tint(0.5f) : ws::hairline_strong, 9.f);
        draw->AddCircleFilled(ImVec2(pill_min.x + 9.f + eased * 14.f, pill_min.y + 9.f), 6.f,
            eased > 0.25f ? ws::text_primary : ws::text_secondary, 16);
    }

    ImGui::SetCursorScreenPos(ImVec2(top.x, top.y + 34.f));
    keyboard_deck(avail.x);

    state.reveal = gui::approach(state.reveal, state.selected ? 1.f : 0.f, 18.f);
    const float remaining_h = std::max(120.f, avail.y - (ImGui::GetCursorScreenPos().y - top.y));
    assignment_panel(avail.x, remaining_h);

    ImGui::PopStyleColor(5);
    ImGui::PopStyleVar(3);
    ImGui::PopID();
}
