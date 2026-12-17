#pragma once

#include <algorithm>
#include <cmath>
#include <optional>

namespace modules::fly_logic
{
    inline constexpr double kPi = 3.14159265358979323846;
    inline constexpr double kDegToRad = kPi / 180.0;
    inline constexpr double kBaseMotionSpeed = 0.42;
    inline constexpr double kBaseVerticalSpeed = 0.36;
    inline constexpr double kAntiKickDrop = -0.04;

    struct vec3
    {
        double x = 0.0, y = 0.0, z = 0.0;
        bool operator==(const vec3&) const = default;
    };

    struct config
    {
        int mode = 0; // 0 = Motion, 1 = Abilities, 2 = Glide
        float speed = 1.2f;
        float vertical_speed = 1.0f;
        float sprint_multiplier = 1.5f;
        float glide_speed = 0.06f;
        bool anti_kick = true;
        int anti_kick_interval = 35;
        bool stop_on_disable = true;
    };

    struct observation
    {
        bool active = false;
        bool interactive = false;
        bool alive = false;
        bool grounded = false;
        int tick_age = 0;
        float yaw_deg = 0.0f;
        float forward = 0.0f;   // +1 W, -1 S
        float sideways = 0.0f;  // +1 A (left), -1 D (right)
        float vertical = 0.0f;  // +1 Space, -1 Sneak
        bool sprint = false;
        vec3 current_motion{};
    };

    struct command
    {
        std::optional<vec3> velocity{};
        bool use_abilities = false;
        float abilities_fly_speed = 0.05f;
        bool anti_kick_pulse = false;
    };

    class engine
    {
    public:
        void reset()
        {
            last_tick_age_ = -1;
            air_ticks_ = 0;
        }

        int air_ticks() const { return air_ticks_; }

        command update(const observation& obs, const config& cfg)
        {
            command out{};
            if (!obs.active || !obs.alive ||
                !std::isfinite(obs.yaw_deg) ||
                !std::isfinite(obs.current_motion.x) ||
                !std::isfinite(obs.current_motion.y) ||
                !std::isfinite(obs.current_motion.z))
            {
                reset();
                return out;
            }

            // Advance air tick counter once per Minecraft game tick (player.age).
            bool new_tick = false;
            if (obs.grounded)
            {
                air_ticks_ = 0;
                last_tick_age_ = obs.tick_age;
            }
            else if (obs.tick_age != last_tick_age_)
            {
                new_tick = true;
                last_tick_age_ = obs.tick_age;
                ++air_ticks_;
            }

            const int interval = std::clamp(cfg.anti_kick_interval, 15, 75);
            const bool need_anti_kick = cfg.anti_kick && !obs.grounded && air_ticks_ >= interval;
            if (need_anti_kick && new_tick)
            {
                air_ticks_ = 0;
                out.anti_kick_pulse = true;
            }

            const double horiz_scale = static_cast<double>(std::clamp(cfg.speed, 0.2f, 5.0f));
            const double sprint_scale = (obs.interactive && obs.sprint)
                ? static_cast<double>(std::clamp(cfg.sprint_multiplier, 1.0f, 3.0f))
                : 1.0;

            if (cfg.mode == 1)
            {
                // Abilities (Creative-style) flight.
                out.use_abilities = true;
                out.abilities_fly_speed = static_cast<float>(std::clamp(horiz_scale * 0.05, 0.01, 0.35));
                if (out.anti_kick_pulse && obs.current_motion.y > kAntiKickDrop)
                {
                    out.velocity = vec3{obs.current_motion.x, kAntiKickDrop, obs.current_motion.z};
                }
                return out;
            }

            double vx = 0.0;
            double vz = 0.0;
            if (obs.interactive && (obs.forward != 0.0f || obs.sideways != 0.0f))
            {
                const double rad = static_cast<double>(obs.yaw_deg) * kDegToRad;
                const double sin_yaw = std::sin(rad);
                const double cos_yaw = std::cos(rad);
                const double dx = static_cast<double>(obs.sideways) * cos_yaw - static_cast<double>(obs.forward) * sin_yaw;
                const double dz = static_cast<double>(obs.forward) * cos_yaw + static_cast<double>(obs.sideways) * sin_yaw;
                const double len = std::hypot(dx, dz);
                if (len > 1e-6)
                {
                    const double speed = kBaseMotionSpeed * horiz_scale * sprint_scale;
                    vx = (dx / len) * speed;
                    vz = (dz / len) * speed;
                }
            }

            if (cfg.mode == 2)
            {
                // Glide mode: controlled slow descent + horizontal speed.
                if (obs.grounded && (!obs.interactive || obs.vertical <= 0.0f))
                {
                    return out;
                }
                const double descent = -static_cast<double>(std::clamp(cfg.glide_speed, 0.01f, 0.40f));
                double vy = obs.current_motion.y < descent ? descent : obs.current_motion.y;
                if (obs.interactive && obs.vertical > 0.0f)
                    vy = (std::max)(vy, 0.16);
                else if (obs.interactive && obs.vertical < 0.0f)
                    vy = (std::min)(vy, -0.35);
                if (out.anti_kick_pulse && vy > kAntiKickDrop)
                    vy = kAntiKickDrop;
                if (!obs.interactive)
                {
                    vx = obs.current_motion.x;
                    vz = obs.current_motion.z;
                }
                out.velocity = vec3{vx, vy, vz};
                return out;
            }

            // Mode 0: Direct Motion flight.
            const double vert_speed = kBaseVerticalSpeed * static_cast<double>(std::clamp(cfg.vertical_speed, 0.2f, 4.0f));
            double vy = 0.0;
            if (obs.interactive && obs.vertical != 0.0f)
                vy = static_cast<double>(std::clamp(obs.vertical, -1.0f, 1.0f)) * vert_speed;
            if (out.anti_kick_pulse && vy >= 0.0)
                vy = kAntiKickDrop;

            out.velocity = vec3{vx, vy, vz};
            return out;
        }

    private:
        int last_tick_age_ = -1;
        int air_ticks_ = 0;
    };
}
