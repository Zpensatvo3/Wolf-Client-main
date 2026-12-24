#pragma once

#include <algorithm>
#include <cstdint>

namespace modules::strafe_logic
{
    inline constexpr int kCombatWindowTicks = 12;

    enum class profile : int
    {
        normal = 0,
        air_only = 1,
        combat = 2,
    };

    struct config
    {
        profile mode = profile::normal;
        int hold_ticks = 6;
        int jitter_ticks = 3;
        bool natural_gap = true;
        bool sprint_only = true;
        bool pause_on_hurt = true;
        int hurt_grace_ticks = 2;
        bool pause_while_sneaking = true;
        bool pause_while_using_item = true;
    };

    struct observation
    {
        bool active = false, focused = false, screen_open = false;
        bool alive = false, grounded = false, sprinting = false;
        bool sneaking = false, using_item = false;
        bool in_water = false, in_lava = false, swimming = false;
        bool climbing = false, gliding = false, riding = false, flying = false;
        bool forward_pressed = false, back_pressed = false;
        bool manual_left = false, manual_right = false;
        bool attacking = false;
        int hurt_time = 0;
        int tick_age = -1; // Game tick counter (20 TPS) gates state updates to once per tick.
    };

    struct decision
    {
        bool left = false;
        bool right = false;
        bool operator==(const decision&) const = default;
    };

    /** Input-only A/D weave engine executed once per 20 TPS client tick; never modifies velocity. */
    class engine
    {
    public:
        explicit engine(std::uint64_t initial_seed = 0x9E3779B97F4A7C15ULL)
        {
            seed(initial_seed);
        }

        void seed(std::uint64_t value)
        {
            rng_ = value ? value : 0x9E3779B97F4A7C15ULL;
        }

        void reset()
        {
            hold_remaining_ = 0;
            gap_remaining_ = 0;
            hurt_grace_remaining_ = 0;
            combat_ticks_remaining_ = 0;
            last_tick_age_ = -1;
            last_jitter_ = -1;
            active_side_ = 0;
            next_side_ = next_int(0, 1) == 0 ? -1 : 1;
            current_ = {};
        }

        decision update(const observation& state, const config& cfg)
        {
            if (!state.active || !state.focused || state.screen_open || !state.alive ||
                state.in_water || state.in_lava || state.swimming || state.climbing ||
                state.gliding || state.riding || state.flying)
            {
                reset();
                return {};
            }

            if (state.tick_age >= 0)
            {
                if (state.tick_age == last_tick_age_)
                    return current_;
                if (last_tick_age_ >= 0 && state.tick_age < last_tick_age_)
                    pause_hold();
                last_tick_age_ = state.tick_age;
            }

            if (state.attacking)
                combat_ticks_remaining_ = kCombatWindowTicks;
            else if (combat_ticks_remaining_ > 0)
                --combat_ticks_remaining_;

            if (cfg.pause_on_hurt)
            {
                if (state.hurt_time != 0)
                {
                    hurt_grace_remaining_ = std::clamp(cfg.hurt_grace_ticks, 0, 10);
                    return release_hold();
                }
                if (hurt_grace_remaining_ > 0)
                {
                    --hurt_grace_remaining_;
                    return release_hold();
                }
            }
            else
            {
                hurt_grace_remaining_ = 0;
            }

            if ((cfg.pause_while_sneaking && state.sneaking) ||
                (cfg.pause_while_using_item && state.using_item))
            {
                return release_hold();
            }

            if (!state.forward_pressed || state.back_pressed || state.manual_left || state.manual_right)
                return release_hold();

            if (cfg.sprint_only && !state.sprinting)
                return release_hold();

            if (cfg.mode == profile::air_only && state.grounded)
                return release_hold();

            if (cfg.mode == profile::combat && !state.attacking && combat_ticks_remaining_ == 0)
                return release_hold();

            if (gap_remaining_ > 0)
            {
                --gap_remaining_;
                current_ = {};
                return current_;
            }

            const int base = std::clamp(cfg.hold_ticks, 2, 20);
            const int jitter = std::clamp(cfg.jitter_ticks, 0, 8);
            if (hold_remaining_ <= 0)
            {
                active_side_ = next_side_ < 0 ? -1 : 1;
                next_side_ = -active_side_;
                int extra = 0;
                if (jitter > 0)
                {
                    extra = next_int(0, jitter);
                    if (extra == last_jitter_)
                        extra = next_int(0, jitter);
                    last_jitter_ = extra;
                }
                hold_remaining_ = base + extra;
            }

            --hold_remaining_;
            if (hold_remaining_ <= 0 && cfg.natural_gap)
                gap_remaining_ = jitter > 0 ? next_int(0, 1) : 1;

            current_ = {active_side_ < 0, active_side_ > 0};
            return current_;
        }

    private:
        void pause_hold()
        {
            if (active_side_ != 0)
                next_side_ = -active_side_;
            active_side_ = 0;
            hold_remaining_ = 0;
            gap_remaining_ = 0;
            current_ = {};
        }

        decision release_hold()
        {
            pause_hold();
            return current_;
        }

        int next_int(int low, int high)
        {
            if (high <= low)
                return low;
            rng_ ^= rng_ >> 12;
            rng_ ^= rng_ << 25;
            rng_ ^= rng_ >> 27;
            const std::uint64_t mixed = rng_ * 0x2545F4914F6CDD1DULL;
            const std::uint64_t span = static_cast<std::uint64_t>(high - low + 1);
            return low + static_cast<int>(mixed % span);
        }

        std::uint64_t rng_ = 0x9E3779B97F4A7C15ULL;
        int hold_remaining_ = 0;
        int gap_remaining_ = 0;
        int hurt_grace_remaining_ = 0;
        int combat_ticks_remaining_ = 0;
        int last_tick_age_ = -1;
        int last_jitter_ = -1;
        int active_side_ = 0;
        int next_side_ = -1;
        decision current_{};
    };
}
