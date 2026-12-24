#include "../src/gui/ui_state.hpp"
#include "../src/gui/gui.hpp"
#include "../src/ui/themes_page.hpp"
#include <cassert>
#include <cmath>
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
    io.DisplaySize = {1200, 760};
    io.DeltaTime = 1.f / 60.f;
    unsigned char* pixels = nullptr;
    int width = 0, height = 0;
    io.Fonts->GetTexDataAsRGBA32(&pixels, &width, &height);
    io.Fonts->SetTexID(reinterpret_cast<ImTextureID>(std::uintptr_t(1)));

    const float rounding = ImGui::GetStyle().FrameRounding;
    preferences.reduce_motion=true;
    bool open=true;
    auto frame=[&](){
        ImGui::NewFrame();
        ImGui::SetNextWindowPos({0,0});
        ImGui::SetNextWindowSize(io.DisplaySize);
        ImGui::Begin("Console",nullptr,ImGuiWindowFlags_NoDecoration);
        gui::themes_page::render({20,20},open);
        open=false;
        ImGui::End();
        ImGui::Render();
        assert(ImGui::GetDrawData()->TotalVtxCount>0);
        assert(ImGui::GetStyle().FrameRounding==rounding);
    };
    auto click=[&](float x,float y){
        io.AddMousePosEvent(x,y);frame();
        io.AddMouseButtonEvent(0,true);frame();
        io.AddMouseButtonEvent(0,false);frame();frame();
    };
    namespace themes=gui::themes_page;
    frame();frame();
    for(int i=0;i<themes::count;++i){
        auto before=themes::colors;
        click(248,120+37*i);
        click(415,140);
        assert(themes::colors[i]!=before[i]);
        for(int j=0;j<themes::count;++j) if(i!=j) assert(themes::colors[j]==before[j]);
        click(100,55);
    }
    assert(dirty_count>=themes::count);
    click(147,342);
    assert(themes::colors==themes::defaults);
    io.DisplaySize={340,310};
    frame();frame();
    click(245,106);
    frame();
    ImGui::DestroyContext();
    std::cout<<"PASS: theme popup, five independent colors, defaults and small viewport\n";
}
