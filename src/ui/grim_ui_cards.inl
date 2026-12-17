// Shared OneStep Console primitives: conflict notices and integrated
// keyboard-navigable module search field.

    const char* module_conflict_warning(const modules::module* module)
    {
        if (!module || !module->enabled.load(std::memory_order_acquire)) return nullptr;
        const char* id = module->get_id();
        if (!id) return nullptr;
        auto is_enabled = [](const char* other_id) -> bool {
            const auto* other = modules::find_module_by_id(other_id);
            return other && other->enabled.load(std::memory_order_acquire);
        };
        if (std::strcmp(id, "vape_aim_assist") == 0 && is_enabled("click_aim_assist"))
            return "Click Aim Assist is also enabled. Aim Assist yields rotation priority to prevent camera fighting.";
        if (std::strcmp(id, "click_aim_assist") == 0 && is_enabled("vape_aim_assist"))
            return "Aim Assist is also enabled. Disable one aim module for consistent rotation feel.";
        if (std::strcmp(id, "strafe") == 0 && is_enabled("fast_stop"))
            return "Fast Stop is also active. Strafe automatically yields Stop On Release so stops never double-fire.";
        if (std::strcmp(id, "fast_stop") == 0 && is_enabled("strafe"))
            return "Strafe is also active. Fast Stop takes ownership of release-braking while Strafe handles turning.";
        return nullptr;
    }

    void render_search(const ImVec2& position, float width, float height = 34.f)
    {
        const auto& results = search_results();
        state.search_selection = results.empty() ? 0 : std::clamp(state.search_selection, 0, static_cast<int>(results.size()) - 1);
        const std::string query_before = state.search;
        const bool completion_was_active = state.search_completion_active;
        modules::module* completion = results.empty() ? nullptr : results[static_cast<std::size_t>(state.search_selection)];

        auto* draw = ImGui::GetWindowDrawList();
        const ImVec2 end(position.x + width, position.y + height);
        const bool hovered = ImGui::IsWindowHovered(ImGuiHoveredFlags_ChildWindows) && ImGui::IsMouseHoveringRect(position, end);

        const ImU32 bg = state.search_active
            ? IM_COL32(20, 20, 27, 255)
            : (hovered ? IM_COL32(17, 17, 23, 255) : IM_COL32(13, 13, 17, 255));
        draw->AddRectFilled(position, end, bg, 7.f);
        draw->AddRect(position, end,
            state.search_active ? alpha(accent, 0.62f) : (hovered ? IM_COL32(255, 255, 255, 28) : IM_COL32(255, 255, 255, 16)), 7.f);

        // Clickable magnifying glass area to focus search
        ImGui::SetCursorScreenPos(position);
        if (ImGui::InvisibleButton("##focus_search", {32.f, height}))
            state.focus_search = true;

        const bool has_query = state.search[0] != '\0';
        char count_badge[24]{};
        float right_reserved = 30.f;
        if (has_query)
        {
            std::snprintf(count_badge, sizeof(count_badge), "%zu", results.size());
            ImFont* badge_font = gui::ui_bold_font ? gui::ui_bold_font : ImGui::GetFont();
            const float bw = badge_font->CalcTextSizeA(11.5f, FLT_MAX, 0.f, count_badge).x + 12.f;
            right_reserved = 30.f + bw + 6.f;
        }
        else if (!state.search_active && width >= 200.f)
        {
            right_reserved = 34.f;
        }

        ImGui::SetCursorScreenPos({position.x + 30.f, position.y});
        ImGui::PushFont(gui::ui_font ? gui::ui_font : ImGui::GetFont());
        ImGui::PushStyleVar(ImGuiStyleVar_FramePadding, ImVec2(2.f, std::max(0.f, (height - ImGui::GetFontSize()) * 0.5f)));
        ImGui::PushStyleVar(ImGuiStyleVar_FrameBorderSize, 0.f);
        ImGui::PushStyleColor(ImGuiCol_FrameBg, IM_COL32(0, 0, 0, 0));
        ImGui::PushStyleColor(ImGuiCol_Text, ImGui::ColorConvertU32ToFloat4(primary));
        ImGui::PushStyleColor(ImGuiCol_TextDisabled, ImGui::ColorConvertU32ToFloat4(muted));
        if (state.focus_search)
        {
            ImGui::SetKeyboardFocusHere();
            state.focus_search = false;
        }
        ImGui::SetNextItemWidth(std::max(40.f, width - 30.f - right_reserved));
        const bool submitted = ImGui::InputTextWithHint("##module_search", "Search modules...", state.search, IM_ARRAYSIZE(state.search),
            ImGuiInputTextFlags_EnterReturnsTrue | ImGuiInputTextFlags_CallbackCompletion | ImGuiInputTextFlags_CallbackAlways,
            search_completion_callback, completion);
        state.search_input_id = ImGui::GetItemID();
        state.search_active = ImGui::IsItemActive();
        if (!state.search_active)
        {
            state.search_completion_pending = false;
            state.search_completion_active = false;
        }
        ImGui::PopStyleColor(3);
        ImGui::PopStyleVar(2);
        ImGui::PopFont();

        // Crisp vector search icon
        const ImVec2 icon_c(position.x + 16.f, position.y + height * 0.5f - 0.5f);
        const ImU32 icon_col = state.search_active ? accent_hover : (hovered ? secondary : muted);
        draw->AddCircle(icon_c, 4.4f, icon_col, 16, 1.5f);
        draw->AddLine(ImVec2(icon_c.x + 3.1f, icon_c.y + 3.1f),
            ImVec2(icon_c.x + 6.4f, icon_c.y + 6.4f), icon_col, 1.5f);

        if (has_query)
        {
            ImFont* badge_font = gui::ui_bold_font ? gui::ui_bold_font : ImGui::GetFont();
            const ImVec2 bsz = badge_font->CalcTextSizeA(11.5f, FLT_MAX, 0.f, count_badge);
            const float bw = bsz.x + 12.f;
            const ImVec2 bmin(end.x - 28.f - bw - 4.f, position.y + (height - 18.f) * 0.5f);
            const ImVec2 bmax(bmin.x + bw, bmin.y + 18.f);
            draw->AddRectFilled(bmin, bmax, results.empty() ? IM_COL32(238, 96, 114, 34) : alpha(accent, 0.16f), 4.f);
            gui::control_draw::centered_label(draw, badge_font, 11.5f, bmin, bmax,
                results.empty() ? IM_COL32(240, 120, 134, 255) : accent_hover, count_badge, {3.f, 1.f});
        }
        else if (!state.search_active && width >= 200.f)
        {
            ImFont* key_font = gui::ui_bold_font ? gui::ui_bold_font : ImGui::GetFont();
            const ImVec2 kmin(end.x - 26.f, position.y + (height - 18.f) * 0.5f);
            const ImVec2 kmax(end.x - 8.f, kmin.y + 18.f);
            draw->AddRectFilled(kmin, kmax, IM_COL32(255, 255, 255, 9), 4.f);
            draw->AddRect(kmin, kmax, IM_COL32(255, 255, 255, 18), 4.f);
            gui::control_draw::centered_label(draw, key_font, 11.f, kmin, kmax, muted, "/", {2.f, 1.f});
        }

        // Clear button
        ImGui::SetCursorScreenPos({end.x - 28.f, position.y});
        if (ImGui::InvisibleButton("##clear_search", {28.f, height}))
        {
            if (has_query) clear_search();
            state.focus_search = true;
        }
        if (has_query)
        {
            const bool clear_hovered = ImGui::IsItemHovered();
            if (clear_hovered) ImGui::SetMouseCursor(ImGuiMouseCursor_Hand);
            const ImVec2 c(end.x - 14.f, position.y + height * 0.5f);
            const ImU32 color = clear_hovered ? primary : muted;
            draw->AddLine(ImVec2(c.x - 3.2f, c.y - 3.2f), ImVec2(c.x + 3.2f, c.y + 3.2f), color, 1.35f);
            draw->AddLine(ImVec2(c.x - 3.2f, c.y + 3.2f), ImVec2(c.x + 3.2f, c.y - 3.2f), color, 1.35f);
        }

        if (query_before != state.search)
        {
            state.search_selection = 0;
            search_results();
            state.search_completion_pending = false;
            if (!completion_was_active)
                state.search_completion_active = false;
        }

        if (!results.empty())
        {
            if (state.search_active && ImGui::IsKeyPressed(ImGuiKey_DownArrow))
            {
                state.search_selection = (state.search_selection + 1) % static_cast<int>(results.size());
                state.reveal = results[static_cast<std::size_t>(state.search_selection)];
            }
            if (state.search_active && ImGui::IsKeyPressed(ImGuiKey_UpArrow))
            {
                state.search_selection = (state.search_selection + static_cast<int>(results.size()) - 1) % static_cast<int>(results.size());
                state.reveal = results[static_cast<std::size_t>(state.search_selection)];
            }
            if (submitted)
                open_search_result(results[static_cast<std::size_t>(state.search_selection)]);
        }
    }
