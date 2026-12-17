#include "macro.hpp"
#include "macro_engine.hpp"
#include "../../gui/gui.hpp"
#include "../../gui/ui_typography.hpp"
#include "../../platform/input/key_codes.hpp"
#include "../../platform/jni/jni_context.hpp"
#include "../../services/game/overlay_context.hpp"
#include "../../services/input/input_service.hpp"
#include "../../ui/settings_renderer.hpp"

#include <algorithm>
#include <cfloat>
#include <chrono>
#include <cstdio>
#include <cstring>
#include <string>
#include <vector>

namespace
{
    std::uint64_t monotonic_ms()
    {
        using namespace std::chrono;
        return static_cast<std::uint64_t>(duration_cast<milliseconds>(steady_clock::now().time_since_epoch()).count());
    }

    bool is_binding_pressed(int code)
    {
        if (code <= 0 || !platform::keys::binding_allowed(code))
            return false;
        if (const unsigned scan = platform::keys::scan_for(code); scan != 0)
            return services::input::physical_scan_down(scan);
        if (code >= 1 && code <= 6)
            return (GetAsyncKeyState(code) & 0x8000) != 0;
        return services::input::physical_key_down(static_cast<unsigned>(code)) ||
               ((GetAsyncKeyState(code) & 0x8000) != 0);
    }

    int poll_new_binding()
    {
        if ((GetAsyncKeyState(VK_ESCAPE) & 0x8000) != 0)
            return -1; // Signal: clear binding.
        for (const auto& item : platform::keys::keyboard)
        {
            if (!platform::keys::binding_allowed(item.code))
                continue;
            const bool down = item.scan
                ? services::input::physical_scan_down(item.scan)
                : ((GetAsyncKeyState(item.code) & 0x8000) != 0);
            if (down)
                return item.code;
        }
        for (int mouse_vk : {VK_MBUTTON, VK_XBUTTON1, VK_XBUTTON2})
        {
            if ((GetAsyncKeyState(mouse_vk) & 0x8000) != 0)
                return mouse_vk;
        }
        return 0;
    }

    bool compact_toggle(const char* id, bool* value, const ImVec4& accent)
    {
        const ImVec2 pos = ImGui::GetCursorScreenPos();
        constexpr float hit_w = 30.0f;
        constexpr float hit_h = 22.0f;
        constexpr float pill_w = 28.0f;
        constexpr float pill_h = 15.0f;
        const bool clicked = ImGui::InvisibleButton(id, ImVec2(hit_w, hit_h));
        if (clicked) *value = !*value;

        const bool hovered = ImGui::IsItemHovered();
        auto* draw = ImGui::GetWindowDrawList();
        const ImVec2 p0(pos.x + (hit_w - pill_w) * 0.5f, pos.y + (hit_h - pill_h) * 0.5f);
        const ImVec2 p1(p0.x + pill_w, p0.y + pill_h);
        const ImU32 track_col = *value
            ? ImGui::GetColorU32(ImVec4(accent.x, accent.y, accent.z, hovered ? 0.96f : 0.85f))
            : ImGui::GetColorU32(ImVec4(1.0f, 1.0f, 1.0f, hovered ? 0.20f : 0.13f));
        draw->AddRectFilled(p0, p1, track_col, pill_h * 0.5f);

        const float r = (pill_h - 4.0f) * 0.5f;
        const float cx = *value ? (p1.x - r - 2.0f) : (p0.x + r + 2.0f);
        draw->AddCircleFilled(ImVec2(cx, (p0.y + p1.y) * 0.5f), r, IM_COL32(248, 250, 255, 255));
        return clicked;
    }
}

struct modules::macro::runtime
{
    macro_logic::engine engine;
    services::game::overlay_session session;
    int listening_index = -1;
    bool wait_listen_release = false;
    char new_command[257] = "";

    void reset()
    {
        engine.reset();
        session.reset();
    }
};

modules::macro::macro() : module("macro", "Player", "macro"), runtime_(std::make_unique<runtime>()) {}
modules::macro::~macro() = default;

void modules::macro::on_disable(::cache&)
{
    reset_requested_.store(true, std::memory_order_release);
}

void modules::macro::render_overlay()
{
    if (!platform::jni_context::bind_current_thread())
    {
        reset_requested_.store(true, std::memory_order_release);
        return;
    }
    struct clear_on_exit
    {
        ~clear_on_exit() { platform::jni_context::clear_exception(); }
    } clear_exception;
    jni::frame frame{64};
    auto& state = *runtime_;
    if (reset_requested_.exchange(false, std::memory_order_acq_rel)) state.reset();

    if (!gui::draw && state.listening_index >= 0)
    {
        state.listening_index = -1;
        state.wait_listen_release = false;
        capturing_bind_.store(false, std::memory_order_release);
    }

    const HWND window = gui::get_window();
    const bool focused = window && GetForegroundWindow() == window;
    if (!enabled || !focused || gui::draw || gui::loader_visible || gui::should_unload)
    {
        state.engine.reset();
        return;
    }

    try
    {
        services::game::client_context context;
        if (!services::game::capture_client_context(context, true, false))
        {
            state.reset();
            return;
        }
        if (state.session.observe({context.world, context.player}))
            state.engine.reset();

        const auto settings_snapshot = settings_.read();
        const auto entries = macro_logic::decode_entries(settings_snapshot.entries);
        if (entries.empty())
            return;

        std::vector<bool> key_down(entries.size(), false);
        for (std::size_t i = 0; i < entries.size(); ++i)
            key_down[i] = is_binding_pressed(entries[i].key_code);

        macro_logic::frame_state frame_info;
        frame_info.active = enabled;
        frame_info.focused = focused;
        frame_info.screen_open = static_cast<bool>(context.screen);
        frame_info.capturing_bind = capturing_bind_.load(std::memory_order_acquire);
        frame_info.block_in_menus = settings_snapshot.block_in_menus;
        frame_info.cooldown_ms = settings_snapshot.cooldown_ms;
        frame_info.now_ms = monotonic_ms();

        const auto action = state.engine.update(frame_info, entries, key_down);
        if (!action)
            return;

        if (!context.instance.getNetworkHandler.is_valid())
            return;
        auto handler = context.instance.getNetworkHandler.call();
        if (!handler || platform::jni_context::clear_exception())
            return;

        auto java_text = maps::String::create(action->payload.c_str());
        if (!java_text || platform::jni_context::clear_exception())
            return;

        if (action->kind == macro_logic::dispatch_kind::chat_command)
        {
            if (handler.sendChatCommand.is_valid())
                handler.sendChatCommand.call(java_text);
        }
        else if (action->kind == macro_logic::dispatch_kind::chat_message)
        {
            if (handler.sendChatMessage.is_valid())
                handler.sendChatMessage.call(java_text);
        }
        platform::jni_context::clear_exception();
    }
    catch (...)
    {
        platform::jni_context::clear_exception();
        state.reset();
    }
}

void modules::macro::render_options()
{
    gui::settings::render(settings_, module_settings::macro::schema());

    auto& state = *runtime_;
    gui::settings::edit(settings_, module_settings::macro::schema(), [&](module_settings::macro& cfg) {
        auto entries = macro_logic::decode_entries(cfg.entries);
        bool modified = false;

        if (state.listening_index >= static_cast<int>(entries.size()) || ImGui::GetIO().WantTextInput)
        {
            state.listening_index = -1;
            state.wait_listen_release = false;
        }

        if (state.listening_index >= 0)
        {
            const bool mouse_down = (GetAsyncKeyState(VK_LBUTTON) & 0x8000) != 0;
            if (state.wait_listen_release)
            {
                if (!mouse_down) state.wait_listen_release = false;
            }
            else if (const int pressed = poll_new_binding(); pressed != 0)
            {
                entries[static_cast<std::size_t>(state.listening_index)].key_code = (pressed < 0) ? 0 : pressed;
                state.listening_index = -1;
                modified = true;
            }
        }
        capturing_bind_.store(state.listening_index >= 0, std::memory_order_release);

        gui::typography::scoped_font readable(gui::ui_font, 13.5f);
        const ImVec4 accent = ImGui::GetStyleColorVec4(ImGuiCol_CheckMark);
        constexpr float inset = 10.0f;
        const float content_w = std::max(140.0f, ImGui::GetContentRegionAvail().x - inset * 2.0f);

        ImGui::PushStyleVar(ImGuiStyleVar_ItemSpacing, ImVec2(6.0f, 6.0f));
        ImGui::PushStyleVar(ImGuiStyleVar_FramePadding, ImVec2(8.0f, 5.0f));
        ImGui::PushStyleVar(ImGuiStyleVar_FrameRounding, 6.0f);
        ImGui::PushStyleColor(ImGuiCol_FrameBg, ImVec4(1.0f, 1.0f, 1.0f, 0.055f));
        ImGui::PushStyleColor(ImGuiCol_FrameBgHovered, ImVec4(1.0f, 1.0f, 1.0f, 0.085f));
        ImGui::PushStyleColor(ImGuiCol_FrameBgActive, ImVec4(1.0f, 1.0f, 1.0f, 0.11f));
        ImGui::PushStyleColor(ImGuiCol_Button, ImVec4(1.0f, 1.0f, 1.0f, 0.06f));
        ImGui::PushStyleColor(ImGuiCol_ButtonHovered, ImVec4(1.0f, 1.0f, 1.0f, 0.12f));
        ImGui::PushStyleColor(ImGuiCol_ButtonActive, ImVec4(1.0f, 1.0f, 1.0f, 0.18f));

        // Section header
        ImGui::Dummy(ImVec2(0.0f, 2.0f));
        ImGui::SetCursorPosX(inset);
        ImGui::TextDisabled("Commands / Chat");
        char count_buf[16]{};
        std::snprintf(count_buf, sizeof(count_buf), "%zu", entries.size());
        const float count_w = ImGui::CalcTextSize(count_buf).x;
        ImGui::SameLine(inset + content_w - count_w);
        ImGui::TextDisabled("%s", count_buf);

        // Add macro row
        constexpr float add_w = 52.0f;
        const float input_h = ImGui::GetFrameHeight();
        ImGui::SetCursorPosX(inset);
        ImGui::SetNextItemWidth(std::max(60.0f, content_w - add_w - 6.0f));
        const bool submitted = ImGui::InputTextWithHint("##macro_new", "/spawn or message...",
            state.new_command, sizeof(state.new_command), ImGuiInputTextFlags_EnterReturnsTrue);
        ImGui::SameLine(0.0f, 6.0f);
        ImGui::PushStyleColor(ImGuiCol_Button, ImVec4(accent.x, accent.y, accent.z, 0.24f));
        ImGui::PushStyleColor(ImGuiCol_ButtonHovered, ImVec4(accent.x, accent.y, accent.z, 0.36f));
        ImGui::PushStyleColor(ImGuiCol_ButtonActive, ImVec4(accent.x, accent.y, accent.z, 0.48f));
        const bool add_clicked = ImGui::Button("Add", ImVec2(add_w, input_h));
        ImGui::PopStyleColor(3);
        if (add_clicked || submitted)
        {
            const std::string clean = macro_logic::sanitize_text(state.new_command);
            if (!clean.empty())
            {
                macro_logic::entry created;
                created.key_code = 0;
                created.enabled = true;
                created.text = clean;
                entries.push_back(std::move(created));
                state.new_command[0] = '\0';
                modified = true;
            }
        }

        if (entries.empty())
        {
            ImGui::SetCursorPosX(inset);
            ImGui::TextDisabled("No macros added yet.");
        }

        int remove_index = -1;
        int move_from = -1, move_to = -1;
        bool any_duplicate = false;
        constexpr float card_pad = 7.0f;
        constexpr float row_gap = 6.0f;
        constexpr float controls_h = 22.0f;
        constexpr float action_w = 22.0f;
        constexpr float action_gap = 4.0f;
        const float inner_w = std::max(100.0f, content_w - card_pad * 2.0f);
        const float card_h = card_pad * 2.0f + input_h + row_gap + controls_h;
        auto* draw = ImGui::GetWindowDrawList();

        for (std::size_t i = 0; i < entries.size(); ++i)
        {
            ImGui::PushID(static_cast<int>(i));
            auto& item = entries[i];

            ImGui::SetCursorPosX(inset);
            const ImVec2 card_min = ImGui::GetCursorScreenPos();
            const ImVec2 card_max(card_min.x + content_w, card_min.y + card_h);
            draw->AddRectFilled(card_min, card_max, IM_COL32(255, 255, 255, item.enabled ? 12 : 6), 7.0f);
            draw->AddRect(card_min, card_max, IM_COL32(255, 255, 255, item.enabled ? 24 : 14), 7.0f);
            if (item.enabled)
            {
                draw->AddRectFilled(ImVec2(card_min.x + 1.5f, card_min.y + 6.0f),
                    ImVec2(card_min.x + 3.5f, card_max.y - 6.0f),
                    ImGui::ColorConvertFloat4ToU32(ImVec4(accent.x, accent.y, accent.z, 0.85f)), 2.0f);
            }

            // Row 1: Type badge (CMD / CHAT) + Command / message text
            const bool is_cmd = !item.text.empty() && item.text.front() == '/';
            const char* kind_tag = is_cmd ? "CMD" : "MSG";
            constexpr float tag_w = 34.0f;
            const ImVec2 tag_min(card_min.x + card_pad + 2.0f, card_min.y + card_pad + 2.0f);
            const ImVec2 tag_max(tag_min.x + tag_w, card_min.y + card_pad + input_h - 2.0f);
            draw->AddRectFilled(tag_min, tag_max,
                is_cmd ? IM_COL32(106, 168, 255, 36) : IM_COL32(96, 224, 152, 34), 4.0f);
            ImFont* badge_font = gui::ui_bold_font ? gui::ui_bold_font : ImGui::GetFont();
            const ImVec2 tsz = badge_font->CalcTextSizeA(10.5f, FLT_MAX, 0.0f, kind_tag);
            draw->AddText(badge_font, 10.5f,
                ImVec2(tag_min.x + (tag_w - tsz.x) * 0.5f, tag_min.y + ((tag_max.y - tag_min.y) - tsz.y) * 0.5f),
                is_cmd ? IM_COL32(146, 198, 255, 245) : IM_COL32(126, 242, 178, 245), kind_tag);

            ImGui::SetCursorScreenPos(ImVec2(tag_max.x + 5.0f, card_min.y + card_pad));
            char buffer[257]{};
            std::snprintf(buffer, sizeof(buffer), "%s", item.text.c_str());
            ImGui::SetNextItemWidth(std::max(50.0f, inner_w - tag_w - 7.0f));
            if (ImGui::InputTextWithHint("##cmd", "/command or message...", buffer, sizeof(buffer)))
            {
                item.text = macro_logic::sanitize_text(buffer);
                modified = true;
            }

            // Row 2: Toggle, keybind selector, reorder and delete
            const float row2_y = card_min.y + card_pad + input_h + row_gap;
            ImGui::SetCursorScreenPos(ImVec2(card_min.x + card_pad, row2_y));
            if (compact_toggle("##en", &item.enabled, accent))
                modified = true;

            const bool listening = (state.listening_index == static_cast<int>(i));
            const bool duplicate = macro_logic::has_duplicate_key(entries, i);
            any_duplicate = any_duplicate || duplicate;
            const std::string key_label = (listening ? std::string("...") : platform::keys::label(item.key_code)) + "##bind";

            const float actions_total = action_w * 3.0f + action_gap * 2.0f;
            const float bind_x = card_min.x + card_pad + 30.0f + 6.0f;
            const float bind_w = std::max(44.0f, inner_w - 30.0f - 6.0f - actions_total - 6.0f);

            ImGui::PushStyleVar(ImGuiStyleVar_FramePadding, ImVec2(4.0f, 2.0f));
            ImGui::SetCursorScreenPos(ImVec2(bind_x, row2_y));
            if (listening)
                ImGui::PushStyleColor(ImGuiCol_Button, ImVec4(accent.x, accent.y, accent.z, 0.30f));
            else if (duplicate)
                ImGui::PushStyleColor(ImGuiCol_Button, ImVec4(0.82f, 0.45f, 0.12f, 0.65f));
            if (ImGui::Button(key_label.c_str(), ImVec2(bind_w, controls_h)))
            {
                state.listening_index = listening ? -1 : static_cast<int>(i);
                state.wait_listen_release = !listening;
                capturing_bind_.store(state.listening_index >= 0, std::memory_order_release);
            }
            if (listening || duplicate)
                ImGui::PopStyleColor();

            const float actions_x = card_max.x - card_pad - actions_total;
            ImGui::SetCursorScreenPos(ImVec2(actions_x, row2_y));
            ImGui::BeginDisabled(i == 0);
            if (ImGui::Button("^##up", ImVec2(action_w, controls_h)) && i > 0)
            {
                move_from = static_cast<int>(i);
                move_to = static_cast<int>(i - 1);
            }
            ImGui::EndDisabled();

            ImGui::SetCursorScreenPos(ImVec2(actions_x + action_w + action_gap, row2_y));
            ImGui::BeginDisabled(i + 1 >= entries.size());
            if (ImGui::Button("v##dn", ImVec2(action_w, controls_h)) && i + 1 < entries.size())
            {
                move_from = static_cast<int>(i);
                move_to = static_cast<int>(i + 1);
            }
            ImGui::EndDisabled();

            ImGui::SetCursorScreenPos(ImVec2(actions_x + (action_w + action_gap) * 2.0f, row2_y));
            ImGui::PushStyleColor(ImGuiCol_ButtonHovered, ImVec4(0.86f, 0.24f, 0.24f, 0.45f));
            ImGui::PushStyleColor(ImGuiCol_ButtonActive, ImVec4(0.86f, 0.24f, 0.24f, 0.65f));
            if (ImGui::Button("X##del", ImVec2(action_w, controls_h)))
                remove_index = static_cast<int>(i);
            ImGui::PopStyleColor(2);
            ImGui::PopStyleVar();

            ImGui::SetCursorScreenPos(ImVec2(card_min.x, card_max.y));
            ImGui::Dummy(ImVec2(content_w, 0.0f));
            ImGui::PopID();
        }

        if (any_duplicate)
        {
            ImGui::SetCursorPosX(inset);
            ImGui::PushTextWrapPos(ImGui::GetCursorPosX() + content_w);
            ImGui::TextColored(ImVec4(0.95f, 0.65f, 0.25f, 1.0f), "Duplicate keybind detected; top entry runs first.");
            ImGui::PopTextWrapPos();
        }

        ImGui::PopStyleColor(6);
        ImGui::PopStyleVar(3);

        if (move_from >= 0 && move_to >= 0 &&
            macro_logic::move_entry(entries, static_cast<std::size_t>(move_from), static_cast<std::size_t>(move_to)))
        {
            if (state.listening_index == move_from) state.listening_index = move_to;
            else if (state.listening_index == move_to) state.listening_index = move_from;
            modified = true;
        }

        if (remove_index >= 0)
        {
            entries.erase(entries.begin() + remove_index);
            if (state.listening_index == remove_index) state.listening_index = -1;
            else if (state.listening_index > remove_index) --state.listening_index;
            capturing_bind_.store(state.listening_index >= 0, std::memory_order_release);
            modified = true;
        }

        if (modified)
            cfg.entries = macro_logic::encode_entries(entries);
    });
}
