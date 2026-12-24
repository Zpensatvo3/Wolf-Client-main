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

    bool render_search(const ImVec2& position, float width, float height = 34.f)
    {
        // Copy the completion before entering ImGui. A keystroke can change
        // the query and invalidate the previous selection in this very frame.
        std::string completion;
        if (state.search_cached && state.cached_search == state.search &&
            static_cast<size_t>(state.search_selection) < state.search_modules.size()){
            auto* m=state.search_modules[state.search_selection];
            if(m && m->get_name()) completion=m->get_name();
        }

        auto* draw = ImGui::GetWindowDrawList();
        const ImVec2 end(position.x + width, position.y + height);
        const bool hovered = ImGui::IsWindowHovered(ImGuiHoveredFlags_ChildWindows) && ImGui::IsMouseHoveringRect(position, end);

        const bool clear_hovered = hovered && state.search[0] && ImGui::GetIO().MousePos.x >= end.x - 28.f;
        if (clear_hovered && ImGui::IsMouseClicked(ImGuiMouseButton_Left))
        {
            clear_search();
            completion.clear();
            state.focus_search=true;
        }
        auto& fx=state.search_fx;
        const double now=ImGui::GetTime();
        const bool instant=gui::ui_state::get_preferences().reduce_motion;
        const auto progress=[&](double start,float duration){
            if(instant || start<0) return 1.f;
            return std::clamp(float(now-start)/duration,0.f,1.f);
        };
        fx.focus=gui::approach(fx.focus,state.search_active || state.focus_search ? 1.f : hovered ? .45f : 0.f,19.f);
        const std::string before=state.search;
        ImGui::SetCursorScreenPos(position);
        ImGui::PushFont(gui::ui_font ? gui::ui_font : ImGui::GetFont());
        ImGui::PushStyleVar(ImGuiStyleVar_FramePadding, ImVec2(30.f, std::max(0.f, (height - ImGui::GetFontSize()) * 0.5f)));
        ImGui::PushStyleVar(ImGuiStyleVar_FrameBorderSize, 0.f);
        ImGui::PushStyleColor(ImGuiCol_FrameBg, IM_COL32(0, 0, 0, 0));
        ImGui::PushStyleColor(ImGuiCol_Text, ImGui::ColorConvertU32ToFloat4(primary));
        ImGui::PushStyleColor(ImGuiCol_TextDisabled, ImGui::ColorConvertU32ToFloat4(muted));
        if (state.focus_search)
        {
            ImGui::SetKeyboardFocusHere();
            state.focus_search = false;
        }
        ImGui::SetNextItemWidth(width);
        const float size=ImGui::GetFontSize();
        auto* font=ImGui::GetFont();
        ImGui::PushID(state.search_revision);
        const bool submitted = ImGui::InputTextWithHint("##module_search", "Search modules...", state.search, IM_ARRAYSIZE(state.search),
            ImGuiInputTextFlags_EnterReturnsTrue | ImGuiInputTextFlags_CallbackCompletion,
            search_completion_callback, completion.data());
        ImGui::PopID();
        state.search_active = ImGui::IsItemActive();
        ImGui::PopStyleColor(3);
        ImGui::PopStyleVar(2);
        ImGui::PopFont();

        const size_t typed=std::strlen(state.search);
        if(before!=state.search){
            fx.edit=now;
            fx.accepted=fx.completion_frame==ImGui::GetFrameCount() && typed>before.size();
            // Only highlight appended text. Leave cursor movement and selection
            // rendering entirely to InputText, including multibyte characters.
            fx.prefix=typed>before.size() && (fx.accepted ||
                std::memcmp(before.data(),state.search,before.size())==0) ? before.size() : typed;
        }
        const float edit=progress(fx.edit,fx.accepted ? .32f : .18f);
        const float pulse=(1-edit)*(1-edit);
        const ImVec2 lens(position.x+16,position.y+height*.5f-1);
        const auto lens_color=blend(hovered?secondary:muted,primary,fx.focus);
        const float radius=4.6f+fx.focus+1.1f*pulse;
        draw->AddCircle(lens,radius,lens_color,20,1.5f);
        draw->AddLine({lens.x+radius*.7f,lens.y+radius*.7f},{lens.x+radius+2,lens.y+radius+2},lens_color,1.5f);

        const float left=position.x+30;
        const float baseline=position.y+std::floor((height-size)*.5f);
        const float x=left+font->CalcTextSizeA(size,FLT_MAX,0,state.search).x;
        if(state.search_active && pulse>0 && fx.prefix<typed && x<end.x-30){
            const float start=left+font->CalcTextSizeA(size,FLT_MAX,0,state.search,state.search+fx.prefix).x;
            const float stop=fx.accepted ? start+(x-start)*(1-pulse) : x;
            const ImVec4 clip(start,position.y,stop,end.y);
            if(stop>start)
                draw->AddText(font,size,{left,baseline},alpha(primary,1-edit*edit),
                    state.search,nullptr,0,&clip);
        }

        const bool suggest=state.search_active && typed && typed<completion.size() &&
            search_key(completion.c_str()).starts_with(search_key(state.search));
        if(!suggest) fx.suggestion.clear();
        else if(fx.suggestion!=completion || before!=state.search){
            fx.suggestion=completion;
            fx.hint=now;
        }
        if(suggest && x<end.x-30){
            const float t=progress(fx.hint,.16f);
            const float fade=1-(1-t)*(1-t);
            const ImVec4 clip(position.x,position.y,end.x-30,end.y);
            draw->AddText(font,size,{x+std::round(6*(1-fade)),baseline},
                alpha(IM_COL32(215,206,243,155),fade),completion.c_str()+typed,nullptr,0,&clip);
        }

        if (state.search[0])
        {
            if (clear_hovered) ImGui::SetMouseCursor(ImGuiMouseCursor_Hand);
            const ImVec2 c(end.x - 14.f, position.y + height * 0.5f);
            const ImU32 color = clear_hovered ? primary : muted;
            draw->AddLine(ImVec2(c.x - 3.2f, c.y - 3.2f), ImVec2(c.x + 3.2f, c.y + 3.2f), color, 1.35f);
            draw->AddLine(ImVec2(c.x - 3.2f, c.y + 3.2f), ImVec2(c.x + 3.2f, c.y - 3.2f), color, 1.35f);
        }

        return submitted;
    }
