#include "trigger_engine.hpp"
#include <algorithm>
#include <cmath>

bool trigger_engine::normalize(config& value)
{
    if (!std::isfinite(value.cooldown[0]) || !std::isfinite(value.cooldown[1]) ||
        static_cast<int>(value.targets) < 0 || static_cast<int>(value.targets) > 2 ||
        static_cast<int>(value.weapon) < 0 || static_cast<int>(value.weapon) > 2 ||
        static_cast<int>(value.criticals) < 0 || static_cast<int>(value.criticals) > 3) return false;
    if (value.cooldown[0] > value.cooldown[1]) std::swap(value.cooldown[0], value.cooldown[1]);
    for (auto& item : value.cooldown) item = std::clamp(item, .5f, 1.f);
    value.miss_chance = std::clamp(value.miss_chance, 0, 100);
    return true;
}
bool trigger_engine::same_config(const config& a, const config& b)
{
    return a.cooldown[0] == b.cooldown[0] && a.cooldown[1] == b.cooldown[1] &&
        a.miss_chance == b.miss_chance &&
        a.targets == b.targets && a.weapon == b.weapon && a.criticals == b.criticals && a.on_click == b.on_click && a.swing_hand == b.swing_hand &&
        a.click_simulation == b.click_simulation;
}
