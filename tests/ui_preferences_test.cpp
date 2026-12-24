// Exercise parsing/normalization without reading or writing the user's preferences.
#include "../src/gui/ui_state.cpp"
#include <iostream>
#include <limits>

int main()
{
    int failures = 0;
    auto check = [&](bool ok, const char* message) { if (!ok) { std::cerr << message << '\n'; ++failures; } };
    auto& test = gui::ui_state::get_preferences();
    test.reduce_motion = true;
    gui::ui_state::mark_preferences_dirty();
    check(gui::ui_state::get_preferences().reduce_motion, "keep changes during session");
    loaded = false;
    gui::ui_state::load_preferences();
    check(!test.reduce_motion, "start with defaults each session");
    test.hud_layout[0].x = std::numeric_limits<float>::quiet_NaN();
    test.hud_layout[1].scale = 10.f;
    normalize(test);
    check(test.hud_layout[0].x == 10.f, "HUD coordinates must remain finite");
    check(test.hud_layout[1].scale == 2.f, "HUD scale must clamp");
    if (failures) return 1;
    std::cout << "UI preference tests passed.\n";
}
