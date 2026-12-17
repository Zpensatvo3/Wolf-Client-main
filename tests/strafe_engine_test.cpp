#include "../src/modules/misc/strafe_engine.hpp"
#include <cassert>
#include <cmath>
#include <iostream>
#include <limits>
#include <random>

namespace
{
    using namespace modules::strafe_logic;

    bool approx(double a, double b, double eps = 1e-6)
    {
        return std::abs(a - b) <= eps;
    }

    observation airborne_forward()
    {
        observation state;
        state.active = state.focused = state.alive = true;
        state.grounded = false;
        state.sprinting = true;
        state.yaw_deg = 0.0f; // Looking +Z (south)
        state.forward = 1.0f;
        state.sideways = 0.0f;
        state.directional_pressed = true;
        state.motion = {0.25, 0.12, 0.0}; // Moving +X, wants +Z
        return state;
    }
}

int main()
{
    using namespace modules::strafe_logic;
    engine eng;
    config cfg;

    // 1. Instant mode redirects horizontal speed to exact Minecraft yaw + input direction, preserving speed and Y.
    {
        cfg.mode = profile::instant;
        cfg.air_strength = 100;
        auto state = airborne_forward();
        const auto next = eng.update(state, cfg);
        assert(next.has_value());
        assert(approx(next->x, 0.0) && approx(next->z, 0.25) && next->y == state.motion.y);

        // Moving left (A = sideways +1) while facing south (yaw=0) => +X.
        state.forward = 0.0f;
        state.sideways = 1.0f;
        state.motion = {0.0, -0.35, 0.30};
        const auto left = eng.update(state, cfg);
        assert(left.has_value());
        assert(approx(left->x, 0.30) && approx(left->z, 0.0) && left->y == state.motion.y);

        // Facing west (yaw=90), forward (W) => -X.
        state.yaw_deg = 90.0f;
        state.forward = 1.0f;
        state.sideways = 0.0f;
        state.motion = {0.0, 0.0, 0.28};
        const auto west = eng.update(state, cfg);
        assert(west.has_value());
        assert(approx(west->x, -0.28) && approx(west->z, 0.0));

        // Diagonal W+A at yaw=0 => (+1/sqrt(2), +1/sqrt(2)).
        state.yaw_deg = 0.0f;
        state.forward = 1.0f;
        state.sideways = 1.0f;
        state.motion = {0.0, 0.0, -0.20};
        const auto diag = eng.update(state, cfg);
        assert(diag.has_value());
        const double expected = 0.20 / std::sqrt(2.0);
        assert(approx(diag->x, expected) && approx(diag->z, expected));
        assert(approx(std::hypot(diag->x, diag->z), 0.20));
    }

    // 2. Smooth mode rotates halfway at 50% strength and preserves speed magnitude.
    {
        eng.reset();
        cfg = config{};
        cfg.mode = profile::smooth;
        cfg.air_strength = 50;
        auto state = airborne_forward(); // Moving +X, wants +Z (90 deg turn)
        const auto next = eng.update(state, cfg);
        assert(next.has_value());
        const double expected = 0.25 / std::sqrt(2.0);
        assert(approx(next->x, expected) && approx(next->z, expected));
        assert(approx(std::hypot(next->x, next->z), 0.25));
    }

    // 3. Strict mode clamps angular delta to max_turn_deg before scaling by strength.
    {
        eng.reset();
        cfg = config{};
        cfg.mode = profile::strict;
        cfg.air_strength = 100;
        cfg.max_turn_deg = 15;
        auto state = airborne_forward(); // 90 deg difference
        const auto next = eng.update(state, cfg);
        assert(next.has_value());
        const double angle = std::atan2(next->z, next->x) / kDegToRad;
        assert(approx(angle, 15.0, 1e-4));
        assert(approx(std::hypot(next->x, next->z), 0.25));
    }

    // 4. FPS-independent tick gating via tick_age (at most one write per game tick).
    {
        eng.reset();
        cfg = config{};
        cfg.mode = profile::strict;
        cfg.air_strength = 100;
        cfg.max_turn_deg = 20;
        auto state = airborne_forward();
        state.tick_age = 100;
        assert(eng.update(state, cfg).has_value());
        // Additional render frames in the same tick are skipped.
        assert(!eng.update(state, cfg));
        assert(!eng.update(state, cfg));
        // Next game tick runs again.
        state.tick_age = 101;
        assert(eng.update(state, cfg).has_value());
    }

    // 5. 180-degree reversal keeps a consistent turn sign without oscillating.
    {
        eng.reset();
        cfg = config{};
        cfg.mode = profile::strict;
        cfg.air_strength = 100;
        cfg.max_turn_deg = 30;
        auto state = airborne_forward();
        // Establish negative turn sign first (+Z moving, wants +X => -90 deg).
        state.yaw_deg = -90.0f; // forward => +X
        state.motion = {0.0, 0.0, 0.25};
        assert(eng.update(state, cfg).has_value());

        // Now exact 180 reversal: moving +Z, wants -Z. Should turn consistently using last negative sign.
        state.yaw_deg = 180.0f; // forward => -Z
        state.motion = {0.0, 0.0, 0.25};
        const auto rev1 = eng.update(state, cfg);
        const auto rev2 = eng.update(state, cfg);
        assert(rev1.has_value() && rev2.has_value());
        assert(rev1->x > 0.0 && rev2->x > 0.0); // Same side both times (no oscillation).
    }

    // 6. Separate ground vs air strength, minimum horizontal speed threshold and aligned check.
    {
        eng.reset();
        cfg = config{};
        cfg.air_strength = 80;
        cfg.ground_strength = 0;
        auto state = airborne_forward();
        state.grounded = true;
        assert(!eng.update(state, cfg));
        state.grounded = false;
        assert(eng.update(state, cfg).has_value());

        auto aligned = airborne_forward();
        aligned.motion = {0.0, 0.0, 0.28};
        assert(!eng.update(aligned, cfg));

        auto creeping = airborne_forward();
        creeping.motion = {0.005, 0.0, 0.0}; // Below kMinHorizontalSpeed (0.015)
        assert(!eng.update(creeping, cfg));
    }

    // 7. Environment, swimming, using_item, hurt + hurt_grace_ticks, sneak, sprint_only and NaN guards.
    {
        eng.reset();
        cfg = config{};
        cfg.pause_on_hurt = true;
        cfg.hurt_grace_ticks = 2;
        cfg.pause_while_sneaking = true;
        cfg.pause_while_using_item = true;
        auto base = airborne_forward();

        for (const auto field : {&observation::active, &observation::focused, &observation::alive})
        {
            auto blocked = base;
            blocked.*field = false;
            assert(!eng.update(blocked, cfg));
        }
        for (const auto field : {&observation::screen_open, &observation::in_water, &observation::in_lava,
            &observation::swimming, &observation::climbing, &observation::gliding, &observation::riding,
            &observation::flying, &observation::sneaking, &observation::using_item})
        {
            auto blocked = base;
            blocked.*field = true;
            assert(!eng.update(blocked, cfg));
        }

        // Hurt + 2-tick grace window after hurt_time clears.
        eng.reset();
        auto hurt = base;
        hurt.tick_age = 10;
        hurt.hurt_time = 6;
        assert(!eng.update(hurt, cfg));
        hurt.hurt_time = 0;
        hurt.tick_age = 11;
        assert(!eng.update(hurt, cfg)); // Grace tick 1
        hurt.tick_age = 12;
        assert(!eng.update(hurt, cfg)); // Grace tick 2
        hurt.tick_age = 13;
        assert(eng.update(hurt, cfg).has_value()); // Resumes cleanly

        cfg.pause_on_hurt = false;
        hurt.hurt_time = 6;
        hurt.tick_age = 14;
        assert(eng.update(hurt, cfg).has_value());

        cfg = config{};
        cfg.sprint_only = true;
        auto walking = base;
        walking.sprinting = false;
        assert(!eng.update(walking, cfg));
        walking.sprinting = true;
        assert(eng.update(walking, cfg).has_value());

        const double invalids[]{std::numeric_limits<double>::quiet_NaN(),
            std::numeric_limits<double>::infinity(), -std::numeric_limits<double>::infinity()};
        for (double bad : invalids)
        {
            auto broken = base;
            broken.yaw_deg = static_cast<float>(bad);
            assert(!eng.update(broken, config{}));
            broken = base;
            broken.motion.x = bad;
            assert(!eng.update(broken, config{}));
        }
    }

    // 8. Optional stop_on_release zeroes grounded horizontal drift once per release.
    {
        eng.reset();
        cfg = config{};
        cfg.stop_on_release = true;
        auto grounded = airborne_forward();
        grounded.grounded = true;
        grounded.motion = {0.15, -0.0784, 0.10};
        assert(eng.update(grounded, cfg).has_value());

        auto released = grounded;
        released.forward = released.sideways = 0.0f;
        released.directional_pressed = false;
        const auto stopped = eng.update(released, cfg);
        assert(stopped.has_value() && stopped->x == 0.0 && stopped->z == 0.0 && stopped->y == released.motion.y);
        assert(!eng.update(released, cfg));
    }

    // 9. Randomized speed & vertical preservation stress test.
    {
        eng.reset();
        std::mt19937_64 rng{42};
        std::uniform_real_distribution<double> vel(-2.0, 2.0);
        std::uniform_real_distribution<float> yaw(-360.0f, 360.0f);
        cfg = config{};
        cfg.mode = profile::smooth;
        cfg.air_strength = 65;
        for (int i = 0; i < 500; ++i)
        {
            auto state = airborne_forward();
            state.tick_age = i;
            state.yaw_deg = yaw(rng);
            state.motion = {vel(rng), vel(rng), vel(rng)};
            const double before_speed = std::hypot(state.motion.x, state.motion.z);
            if (const auto next = eng.update(state, cfg))
            {
                assert(next->y == state.motion.y);
                assert(approx(std::hypot(next->x, next->z), before_speed, 1e-6));
            }
        }
    }

    std::cout << "Strafe: tick gating, 180-deg stability, hurt grace, swimming/item guards and speed/Y preservation passed\n";
    return 0;
}
