#include "../src/modules/misc/strafe_engine.hpp"
#include <cassert>
#include <cstdint>
#include <iostream>
#include <set>
#include <vector>

namespace
{
    using namespace modules::strafe_logic;

    observation sprinting_forward(int tick = 0)
    {
        observation state;
        state.active = true;
        state.focused = true;
        state.alive = true;
        state.grounded = false;
        state.sprinting = true;
        state.forward_pressed = true;
        state.tick_age = tick;
        return state;
    }
}

int main()
{
    using namespace modules::strafe_logic;

    // 1. Fixed cadence: holds A for hold_ticks, inserts 1 neutral gap tick, then holds D for hold_ticks, never both.
    {
        engine eng{12345ULL};
        config cfg;
        cfg.mode = profile::normal;
        cfg.hold_ticks = 3;
        cfg.jitter_ticks = 0;
        cfg.natural_gap = true;
        cfg.sprint_only = false;

        std::vector<decision> seq;
        for (int t = 0; t < 8; ++t)
        {
            const auto d = eng.update(sprinting_forward(t), cfg);
            assert(!(d.left && d.right)); // Mutual exclusion invariant
            seq.push_back(d);
        }
        // Starts on either side cleanly; holds 3 ticks, 1 neutral tick, then 3 ticks on opposite side.
        const decision first = seq[0];
        assert(first.left != first.right);
        assert(seq[1] == first && seq[2] == first);
        assert(seq[3] == (decision{false, false}));
        const decision second{!first.left, !first.right};
        assert(seq[4] == second && seq[5] == second && seq[6] == second);
        assert(seq[7] == (decision{false, false}));
    }

    // 2. FPS-independent tick gating via tick_age (same tick_age never advances hold counters).
    {
        engine eng{42ULL};
        config cfg;
        cfg.hold_ticks = 2;
        cfg.jitter_ticks = 0;
        cfg.natural_gap = false;
        auto state = sprinting_forward(100);
        const auto d0 = eng.update(state, cfg);
        assert(d0.left || d0.right);
        // Repeated polls in the same tick return identical decision and don't consume hold ticks.
        for (int r = 0; r < 10; ++r)
            assert(eng.update(state, cfg) == d0);
        state.tick_age = 101;
        assert(eng.update(state, cfg) == d0); // 2nd tick of side 1
        state.tick_age = 102;
        const auto d2 = eng.update(state, cfg);
        assert(d2 == (decision{!d0.left, !d0.right})); // Switches cleanly on tick 3
    }

    // 3. Jitter produces varied hold durations and avoids mechanical fixed intervals.
    {
        engine eng{777ULL};
        config cfg;
        cfg.mode = profile::normal;
        cfg.hold_ticks = 4;
        cfg.jitter_ticks = 4;
        cfg.natural_gap = true;

        std::set<int> durations;
        int run_len = 0;
        decision prev{};
        for (int t = 0; t < 160; ++t)
        {
            const auto d = eng.update(sprinting_forward(t), cfg);
            assert(!(d.left && d.right));
            if (d.left || d.right)
            {
                if (d == prev) ++run_len;
                else
                {
                    if (run_len > 0) durations.insert(run_len);
                    prev = d;
                    run_len = 1;
                }
            }
            else if (run_len > 0)
            {
                durations.insert(run_len);
                prev = {};
                run_len = 0;
            }
        }
        assert(durations.size() >= 3);
    }

    // 4. Air Only and Combat modes respect ground / attack window rules.
    {
        engine eng{99ULL};
        config cfg;
        cfg.mode = profile::air_only;
        cfg.jitter_ticks = 0;
        auto ground = sprinting_forward(0);
        ground.grounded = true;
        assert(eng.update(ground, cfg) == (decision{false, false}));
        ground.tick_age = 1;
        ground.grounded = false;
        const auto air_d = eng.update(ground, cfg);
        assert(air_d.left || air_d.right);

        eng.reset();
        cfg.mode = profile::combat;
        auto idle = sprinting_forward(0);
        idle.attacking = false;
        assert(eng.update(idle, cfg) == (decision{false, false}));
        auto fighting = sprinting_forward(1);
        fighting.attacking = true;
        const auto fight_d = eng.update(fighting, cfg);
        assert(fight_d.left || fight_d.right);
        // Remains active inside kCombatWindowTicks after last swing, then stops.
        for (int t = 2; t <= 1 + kCombatWindowTicks; ++t)
        {
            auto post = sprinting_forward(t);
            post.attacking = false;
            const auto w = eng.update(post, cfg);
            assert(!(w.left && w.right));
        }
        auto expired = sprinting_forward(2 + kCombatWindowTicks);
        expired.attacking = false;
        assert(eng.update(expired, cfg) == (decision{false, false}));
    }

    // 5. Immediate manual priority (A/D/S/no-W) + sprint_only + hurt grace + environment guards.
    {
        engine eng{55ULL};
        config cfg;
        cfg.hold_ticks = 5;
        cfg.jitter_ticks = 0;
        cfg.sprint_only = true;
        cfg.pause_on_hurt = true;
        cfg.hurt_grace_ticks = 2;
        cfg.pause_while_sneaking = true;
        cfg.pause_while_using_item = true;

        int tick = 0;
        const auto base = [&]() { return sprinting_forward(tick++); };

        auto ml = base(); ml.manual_left = true;
        assert(eng.update(ml, cfg) == (decision{false, false}));
        auto mr = base(); mr.manual_right = true;
        assert(eng.update(mr, cfg) == (decision{false, false}));
        auto back = base(); back.back_pressed = true;
        assert(eng.update(back, cfg) == (decision{false, false}));
        auto now = base(); now.forward_pressed = false;
        assert(eng.update(now, cfg) == (decision{false, false}));
        auto nosprint = base(); nosprint.sprinting = false;
        assert(eng.update(nosprint, cfg) == (decision{false, false}));

        for (const auto field : {&observation::active, &observation::focused, &observation::alive})
        {
            auto b = base();
            b.*field = false;
            assert(eng.update(b, cfg) == (decision{false, false}));
        }
        for (const auto field : {&observation::screen_open, &observation::in_water, &observation::in_lava,
            &observation::swimming, &observation::climbing, &observation::gliding, &observation::riding,
            &observation::flying, &observation::sneaking, &observation::using_item})
        {
            auto b = base();
            b.*field = true;
            assert(eng.update(b, cfg) == (decision{false, false}));
        }

        // Hurt + 2-tick grace window.
        auto hurt = base();
        hurt.hurt_time = 6;
        assert(eng.update(hurt, cfg) == (decision{false, false}));
        assert(eng.update(base(), cfg) == (decision{false, false})); // Grace 1
        assert(eng.update(base(), cfg) == (decision{false, false})); // Grace 2
        const auto resumed = eng.update(base(), cfg);
        assert(resumed.left || resumed.right);
    }

    std::cout << "Strafe: input-only A/D weave, jitter variance, tick gating, manual yield and safety guards passed\n";
    return 0;
}
