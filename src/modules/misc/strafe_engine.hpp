#pragma once

#include <algorithm>
#include <cmath>
#include <optional>
#include <utility>

namespace modules::strafe_logic
{
    inline constexpr double kPi = 3.14159265358979323846;
    inline constexpr double kDegToRad = kPi / 180.0;
    inline constexpr double kMinHorizontalSpeed = 0.015;
    inline constexpr double kMinAngleDeltaRad = 1e-4;
    inline constexpr double kOppositeAngleThresholdRad = kPi - 0.05;

    struct velocity
    {
        double x = 0, y = 0, z = 0;
        bool operator==(const velocity&) const = default;
    };

    enum class profile : int
    {
        smooth = 0,
        strict = 1,
        instant = 2,
    };

    struct config
    {
        profile mode = profile::smooth;
        int air_strength = 65;
        int ground_strength = 35;
        int max_turn_deg = 45;
        bool sprint_only = false;
        bool pause_on_hurt = true;
        int hurt_grace_ticks = 2;
        bool pause_while_sneaking = true;
        bool pause_while_using_item = true;
        bool stop_on_release = false;
    };

    struct observation
    {
        bool active = false, focused = false, screen_open = false;
        bool alive = false, grounded = false;
        bool sprinting = false, sneaking = false;
        bool in_water = false, in_lava = false, swimming = false;
        bool climbing = false, gliding = false, riding = false, flying = false;
        bool jumping = false, using_item = false;
        int hurt_time = 0;
        int tick_age = -1; // Non-negative player.age gates execution to once per 20 TPS game tick.
        float yaw_deg = 0, forward = 0, sideways = 0;
        bool directional_pressed = false;
        velocity motion{};
    };

    class engine
    {
    public:
        void reset()
        {
            moving_ = false;
            last_tick_age_ = -1;
            hurt_grace_remaining_ = 0;
            last_turn_sign_ = 1.0;
        }

        std::optional<velocity> update(const observation& state, const config& cfg)
        {
            if (!state.active || !state.focused || state.screen_open || !state.alive ||
                state.in_water || state.in_lava || state.swimming || state.climbing ||
                state.gliding || state.riding || state.flying ||
                !std::isfinite(state.yaw_deg) || !std::isfinite(state.forward) || !std::isfinite(state.sideways) ||
                !std::isfinite(state.motion.x) || !std::isfinite(state.motion.y) || !std::isfinite(state.motion.z))
            {
                reset();
                return std::nullopt;
            }

            // Gate velocity writes to at most once per Minecraft game tick (20 TPS)
            // so Smooth/Strict behavior is identical at 60 FPS and 300+ FPS.
            if (state.tick_age >= 0)
            {
                if (state.tick_age == last_tick_age_)
                    return std::nullopt;
                last_tick_age_ = state.tick_age;
            }

            if (cfg.pause_on_hurt)
            {
                if (state.hurt_time != 0)
                {
                    hurt_grace_remaining_ = std::clamp(cfg.hurt_grace_ticks, 0, 10);
                    moving_ = false;
                    return std::nullopt;
                }
                if (hurt_grace_remaining_ > 0)
                {
                    --hurt_grace_remaining_;
                    moving_ = false;
                    return std::nullopt;
                }
            }
            else
            {
                hurt_grace_remaining_ = 0;
            }

            if ((cfg.pause_while_sneaking && state.sneaking) ||
                (cfg.pause_while_using_item && state.using_item))
            {
                moving_ = false;
                return std::nullopt;
            }

            const bool has_input = state.forward != 0.0f || state.sideways != 0.0f;
            if (!has_input)
            {
                if (state.directional_pressed) return std::nullopt;
                const bool released = std::exchange(moving_, false);
                if (!cfg.stop_on_release || !released || !state.grounded || state.jumping || state.motion.y > 0.0)
                    return std::nullopt;
                if (state.motion.x == 0.0 && state.motion.z == 0.0)
                    return std::nullopt;
                return velocity{0.0, state.motion.y, 0.0};
            }

            moving_ = true;

            if (cfg.sprint_only && !state.sprinting)
                return std::nullopt;

            const int strength_pct = std::clamp(state.grounded ? cfg.ground_strength : cfg.air_strength, 0, 100);
            if (strength_pct <= 0)
                return std::nullopt;

            const double speed = std::hypot(state.motion.x, state.motion.z);
            if (speed < kMinHorizontalSpeed)
                return std::nullopt;

            const double yaw_rad = static_cast<double>(state.yaw_deg) * kDegToRad;
            const double sin_yaw = std::sin(yaw_rad);
            const double cos_yaw = std::cos(yaw_rad);

            // Minecraft yaw: 0 = +Z (south), 90 = -X (west), -90 = +X (east).
            // forward > 0 moves along (-sin(yaw), cos(yaw)); sideways > 0 (left) moves along (cos(yaw), sin(yaw)).
            const double raw_x = static_cast<double>(state.sideways) * cos_yaw - static_cast<double>(state.forward) * sin_yaw;
            const double raw_z = static_cast<double>(state.forward) * cos_yaw + static_cast<double>(state.sideways) * sin_yaw;
            const double raw_len = std::hypot(raw_x, raw_z);
            if (raw_len < 1e-6)
                return std::nullopt;

            const double target_x = raw_x / raw_len;
            const double target_z = raw_z / raw_len;
            const double cur_x = state.motion.x / speed;
            const double cur_z = state.motion.z / speed;

            const double cross = cur_x * target_z - cur_z * target_x;
            const double dot = std::clamp(cur_x * target_x + cur_z * target_z, -1.0, 1.0);
            double delta = std::atan2(cross, dot);
            if (std::abs(delta) < kMinAngleDeltaRad)
                return std::nullopt;

            // Stabilize 180-degree reversals so floating-point noise does not oscillate left/right.
            if (std::abs(delta) >= kOppositeAngleThresholdRad)
                delta = std::copysign(std::abs(delta), last_turn_sign_);
            else
                last_turn_sign_ = delta < 0.0 ? -1.0 : 1.0;

            const double strength = static_cast<double>(strength_pct) / 100.0;
            double step_angle = delta * strength;
            if (cfg.mode == profile::strict)
            {
                const double max_turn = static_cast<double>(std::clamp(cfg.max_turn_deg, 5, 180)) * kDegToRad;
                step_angle = std::clamp(delta, -max_turn, max_turn) * strength;
            }
            else if (cfg.mode == profile::instant)
            {
                step_angle = delta;
            }

            if (std::abs(step_angle) < kMinAngleDeltaRad)
                return std::nullopt;

            const double cos_step = std::cos(step_angle);
            const double sin_step = std::sin(step_angle);
            const double next_dir_x = cur_x * cos_step - cur_z * sin_step;
            const double next_dir_z = cur_x * sin_step + cur_z * cos_step;

            return velocity{next_dir_x * speed, state.motion.y, next_dir_z * speed};
        }

    private:
        bool moving_ = false;
        int last_tick_age_ = -1;
        int hurt_grace_remaining_ = 0;
        double last_turn_sign_ = 1.0;
    };
}
