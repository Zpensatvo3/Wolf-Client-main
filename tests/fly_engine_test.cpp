#include "../src/modules/misc/fly_engine.hpp"
#include <cassert>
#include <cmath>
#include <iostream>
#include <limits>

namespace
{
    bool approx(double a, double b, double eps = 1e-5)
    {
        return std::abs(a - b) <= eps;
    }
}

int main()
{
    using namespace modules::fly_logic;

    engine eng;
    config cfg;
    cfg.mode = 0; // Motion
    cfg.speed = 1.0f;
    cfg.vertical_speed = 1.0f;
    cfg.sprint_multiplier = 1.5f;
    cfg.anti_kick = true;
    cfg.anti_kick_interval = 20;

    // 1. Motion hover zeroes velocity when no keys held.
    observation obs;
    obs.active = true;
    obs.interactive = true;
    obs.alive = true;
    obs.grounded = false;
    obs.tick_age = 1;
    obs.yaw_deg = 0.0f;
    auto cmd = eng.update(obs, cfg);
    assert(cmd.velocity.has_value());
    assert(approx(cmd.velocity->x, 0.0) && approx(cmd.velocity->y, 0.0) && approx(cmd.velocity->z, 0.0));
    assert(!cmd.use_abilities);

    // 2. Forward + sprint + jump velocity.
    obs.forward = 1.0f;
    obs.vertical = 1.0f;
    obs.sprint = true;
    obs.tick_age = 2;
    cmd = eng.update(obs, cfg);
    assert(cmd.velocity.has_value());
    assert(approx(cmd.velocity->z, kBaseMotionSpeed * 1.5));
    assert(approx(cmd.velocity->y, kBaseVerticalSpeed));

    // 3. Anti-kick triggers after anti_kick_interval ticks in air.
    obs.forward = 0.0f;
    obs.vertical = 0.0f;
    obs.sprint = false;
    bool triggered = false;
    for (int t = 3; t <= 25; ++t)
    {
        obs.tick_age = t;
        cmd = eng.update(obs, cfg);
        if (cmd.anti_kick_pulse)
        {
            triggered = true;
            assert(cmd.velocity.has_value() && cmd.velocity->y <= kAntiKickDrop);
            break;
        }
    }
    assert(triggered);

    // 4. Abilities mode requests abilities and maps fly speed cleanly.
    cfg.mode = 1;
    cfg.speed = 2.0f;
    obs.tick_age = 30;
    cmd = eng.update(obs, cfg);
    assert(cmd.use_abilities && approx(cmd.abilities_fly_speed, 0.10f));

    // 5. Glide mode limits downward fall speed.
    cfg.mode = 2;
    cfg.glide_speed = 0.05f;
    obs.current_motion = {0.0, -0.5, 0.0};
    obs.tick_age = 31;
    cmd = eng.update(obs, cfg);
    assert(cmd.velocity.has_value() && approx(cmd.velocity->y, -0.05));

    // 6. Grounded resets air tick counter and NaN rejects cleanly.
    obs.grounded = true;
    obs.tick_age = 32;
    eng.update(obs, cfg);
    assert(eng.air_ticks() == 0);

    obs.grounded = false;
    obs.yaw_deg = std::numeric_limits<float>::quiet_NaN();
    cmd = eng.update(obs, cfg);
    assert(!cmd.velocity.has_value() && !cmd.use_abilities);

    std::cout << "Fly: Motion, Abilities, Glide, Anti-Kick & safety guards passed\n";
    return 0;
}
