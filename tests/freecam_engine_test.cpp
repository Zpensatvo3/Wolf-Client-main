#include "../src/services/game/terrain_visibility.hpp"
#include "../src/modules/misc/freecam_engine.hpp"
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
    using namespace modules::freecam_logic;

    using services::game::terrain_owner;
    for (bool original : {false, true})
    {
        for (auto first : {terrain_owner::freecam, terrain_owner::xray})
        {
            const auto second = first == terrain_owner::freecam ? terrain_owner::xray : terrain_owner::freecam;
            services::game::terrain_visibility visibility;
            assert(!visibility.update(first, true, original));
            assert(visibility.update(first, false, false) == original);
            assert(!visibility.update(first, true, original));
            assert(!visibility.update(first, true, false));
            assert(!visibility.update(second, true, false));
            assert(!visibility.update(first, false, false));
            assert(!visibility.update(second, true, true));
            assert(visibility.update(second, false, false) == original);
        }
    }

    engine eng;
    config cfg;
    cfg.speed = 1.0f;
    cfg.vertical_speed = 0.8f;
    cfg.sprint_multiplier = 2.0f;
    cfg.slow_multiplier = 0.25f;
    cfg.smoothing = 0.0f;
    cfg.disable_on_damage = true;

    // 1. Activate and verify initial pose & anchor rotation.
    eng.activate({10.0, 65.0, -5.0}, 0.0f, 15.0f);
    assert(eng.is_active());
    assert(eng.pose().pos == (vec3{10.0, 65.0, -5.0}));
    assert(approx(eng.anchor_yaw(), 0.0) && approx(eng.anchor_pitch(), 15.0));

    // 2. Forward at yaw=0 moves along +Z by speed * 10 * dt.
    input_sample in;
    in.dt_seconds = 0.05;
    in.forward = 1.0f;
    eng.step(in, cfg);
    assert(approx(eng.pose().pos.x, 10.0) && approx(eng.pose().pos.z, -5.0 + 0.5));
    assert(eng.pose().prev_pos == (vec3{10.0, 65.0, -5.0}));

    // 3. Sprint multiplier + vertical movement + pitch clamping.
    in = {};
    in.dt_seconds = 0.05;
    in.vertical = 1.0f;
    in.sprint = true;
    in.delta_yaw = 90.0f;
    in.delta_pitch = 200.0f;
    eng.step(in, cfg);
    // vertical: 0.8 * 10 * 2.0 * 0.05 = 0.8 blocks up.
    assert(approx(eng.pose().pos.y, 65.8));
    assert(approx(eng.pose().yaw, 90.0));
    assert(approx(eng.pose().pitch, 89.9));

    // 4. Lag spike dt clamping (dt=10s is clamped to kMaxDeltaSeconds=0.1s).
    in = {};
    in.dt_seconds = 10.0;
    in.forward = 1.0f; // yaw=90 => -X
    const double x_before = eng.pose().pos.x;
    eng.step(in, cfg);
    assert(approx(eng.pose().pos.x, x_before - 1.0));

    // 5. 3D Look flight moves along pitch vector.
    eng.activate({0.0, 70.0, 0.0}, 0.0f, -30.0f); // looking 30 deg UP
    cfg.flight_mode = 1;
    in = {};
    in.dt_seconds = 0.1;
    in.forward = 1.0f;
    eng.step(in, cfg);
    assert(approx(eng.pose().pos.y, 70.5)); // sin(30 deg) * 1.0 = +0.5
    assert(eng.pose().pos.z > 0.85);

    // 6. Slow precision multiplier + max distance clamp.
    cfg.flight_mode = 0;
    cfg.max_distance = 5;
    eng.activate({0.0, 70.0, 0.0}, 0.0f, 0.0f);
    in = {};
    in.dt_seconds = 0.1;
    in.forward = 1.0f;
    in.slow = true;
    in.body_pos = {0.0, 70.0, 0.0};
    in.has_body_pos = true;
    eng.step(in, cfg);
    assert(approx(eng.pose().pos.z, 0.25)); // 10 * 0.25 * 0.1 = 0.25

    cfg.speed = 5.0f;
    in.slow = false;
    for (int i = 0; i < 10; ++i) eng.step(in, cfg);
    assert(approx(eng.distance_to({0.0, 70.0, 0.0}), 5.0, 1e-4));

    // 7. Smoothness inertia accelerates gradually and decelerates smoothly.
    cfg.max_distance = 0;
    cfg.speed = 1.0f;
    cfg.smoothing = 0.7f;
    eng.activate({0.0, 70.0, 0.0}, 0.0f, 0.0f);
    in = {};
    in.dt_seconds = 0.05;
    in.forward = 1.0f;
    eng.step(in, cfg);
    assert(eng.velocity().z > 0.0 && eng.velocity().z < 10.0);
    const double v_accel = eng.velocity().z;
    in.forward = 0.0f;
    eng.step(in, cfg);
    assert(eng.velocity().z > 0.0 && eng.velocity().z < v_accel);

    // 8. Player control mode parks the camera in place.
    cfg.control_mode = 1;
    const auto parked_pos = eng.pose().pos;
    in = {};
    in.dt_seconds = 0.05;
    in.forward = 1.0f;
    in.delta_yaw = 45.0f;
    eng.step(in, cfg);
    assert(eng.pose().pos == parked_pos);
    assert(approx(eng.velocity().z, 0.0));

    // 9. Damage auto-disable check and NaN rejection.
    cfg.control_mode = 0;
    cfg.smoothing = 0.0f;
    assert(eng.should_auto_disable(5, cfg));
    assert(!eng.should_auto_disable(0, cfg));
    cfg.disable_on_damage = false;
    assert(!eng.should_auto_disable(5, cfg));

    const auto saved = eng.pose().pos;
    in = {};
    in.dt_seconds = std::numeric_limits<double>::quiet_NaN();
    in.forward = 1.0f;
    eng.step(in, cfg);
    assert(eng.pose().pos == saved);

    eng.reset();
    assert(!eng.is_active());

    std::cout << "Freecam: 3D look, precision slow, smoothing, max distance, player control & damage guards passed\n";
    return 0;
}
