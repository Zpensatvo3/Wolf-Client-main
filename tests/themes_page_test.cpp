#include "../src/gui/ui_state.hpp"
#include "../src/gui/gui.hpp"
#include "../src/ui/themes_page.hpp"
#include <cassert>
#include <cstdint>
#include <iostream>

namespace
{
    gui::ui_state::preferences preferences;
    int dirty_count = 0;
}
namespace gui::ui_state
{
    preferences& get_preferences() { return ::preferences; }
    void mark_preferences_dirty() { ++dirty_count; }
}
namespace gui
{
    ImColor get_dynamic_color(int) { return ImColor(155, 69, 255); }
    float approach(float, float target, float) { return target; }
}

int main()
{
    ImGui::CreateContext();
    auto& io = ImGui::GetIO();
    io.IniFilename = nullptr;
    io.LogFilename = nullptr;
    io.DisplaySize = {1000, 700};
    io.DeltaTime = 1.f / 60.f;
    unsigned char* pixels = nullptr;
    int width = 0, height = 0;
    io.Fonts->GetTexDataAsRGBA32(&pixels, &width, &height);
    io.Fonts->SetTexID(reinterpret_cast<ImTextureID>(std::uintptr_t(1)));

    const float rounding = ImGui::GetStyle().FrameRounding;
    auto render_pass = [&](float panel_w)
    {
        ImGui::NewFrame();
        ImGui::SetNextWindowPos({20, 20});
        ImGui::SetNextWindowSize({panel_w, 560});
        ImGui::PushStyleVar(ImGuiStyleVar_WindowPadding, ImVec2(0.f, 0.f));
        ImGui::Begin("Themes", nullptr, ImGuiWindowFlags_NoSavedSettings | ImGuiWindowFlags_NoDecoration);
        gui::themes_page::render();
        ImGui::End();
        ImGui::PopStyleVar();
        ImGui::Render();
    };

    for (float w : {740.f, 340.f, 740.f})
    {
        render_pass(w);
        render_pass(w);
        assert(ImGui::GetDrawData()->TotalVtxCount > 0);
        assert(ImGui::GetStyle().FrameRounding == rounding);
    }

    // Click the second palette tile (Crimson) and verify active_theme updates.
    assert(gui::active_theme == 0 && dirty_count == 0);
    io.AddMousePosEvent(20.f + 16.f + 220.f, 20.f + 62.f + 30.f);
    render_pass(740.f);
    io.AddMouseButtonEvent(0, true);
    render_pass(740.f);
    io.AddMouseButtonEvent(0, false);
    render_pass(740.f);
    assert(gui::active_theme == 1 && dirty_count == 1);

    // Click Reduce motion toggle in header and verify preference updates.
    assert(!preferences.reduce_motion);
    io.AddMousePosEvent(20.f + 740.f - 48.f, 20.f + 27.f);
    render_pass(740.f);
    io.AddMouseButtonEvent(0, true);
    render_pass(740.f);
    io.AddMouseButtonEvent(0, false);
    render_pass(740.f);
    assert(preferences.reduce_motion && dirty_count == 2);

    ImGui::DestroyContext();
    std::cout << "PASS Obsidian Appearance page: accent palettes, reduce motion, responsive layout and style stack\n";
}
