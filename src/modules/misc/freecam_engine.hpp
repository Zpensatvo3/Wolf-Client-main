#pragma once

#include <algorithm>
#include <cmath>

namespace modules::freecam_logic
{
    inline constexpr double kPi = 3.14159265358979323846;
    inline constexpr double kDegToRad = kPi / 180.0;
    inline constexpr double kBaseBlocksPerSecond = 10.0;
    inline constexpr double kMaxDeltaSeconds = 0.1;

    struct vec3
    {
        double x = 0.0, y = 0.0, z = 0.0;
        bool operator==(const vec3&) const = default;
    };

    struct config
    {
        int flight_mode = 0;      // 0 = Horizontal, 1 = 3D Look
        int control_mode = 0;     // 0 = Camera, 1 = Player
        float speed = 1.0f;
        float vertical_speed = 0.8f;
        float sprint_multiplier = 2.0f;
        float slow_multiplier = 0.35f;
        float smoothing = 0.0f;   // 0 = instant, up to 0.92 = cinematic inertia
        int max_distance = 0;     // 0 = unlimited
        bool lock_player_rotation = true;
        bool disable_on_damage = true;
    };

    struct input_sample
    {
        double dt_seconds = 0.0;
        float forward = 0.0f;   // +1 W, -1 S
        float sideways = 0.0f;  // +1 A (left), -1 D (right)
        float vertical = 0.0f;  // +1 Space, -1 Sneak
        bool sprint = false;
        bool slow = false;
        float delta_yaw = 0.0f;
        float delta_pitch = 0.0f;
        vec3 body_pos{};
        bool has_body_pos = false;
    };

    struct camera_pose
    {
        vec3 pos{};
        vec3 prev_pos{};
        float yaw = 0.0f;
        float pitch = 0.0f;
        float prev_yaw = 0.0f;
        float prev_pitch = 0.0f;
    };

    class engine
    {
    public:
        void reset()
        {
            active_ = false;
            pose_ = {};
            velocity_ = {};
            anchor_yaw_ = 0.0f;
            anchor_pitch_ = 0.0f;
        }

        bool is_active() const { return active_; }
        const camera_pose& pose() const { return pose_; }
        const vec3& velocity() const { return velocity_; }
        float anchor_yaw() const { return anchor_yaw_; }
        float anchor_pitch() const { return anchor_pitch_; }

        double distance_to(vec3 target) const
        {
            return std::sqrt(
                (pose_.pos.x - target.x) * (pose_.pos.x - target.x) +
                (pose_.pos.y - target.y) * (pose_.pos.y - target.y) +
                (pose_.pos.z - target.z) * (pose_.pos.z - target.z));
        }

        void activate(vec3 start_pos, float start_yaw, float start_pitch)
        {
            if (!std::isfinite(start_pos.x) || !std::isfinite(start_pos.y) || !std::isfinite(start_pos.z) ||
                !std::isfinite(start_yaw) || !std::isfinite(start_pitch))
            {
                reset();
                return;
            }
            active_ = true;
            pose_.pos = pose_.prev_pos = start_pos;
            pose_.yaw = pose_.prev_yaw = start_yaw;
            pose_.pitch = pose_.prev_pitch = std::clamp(start_pitch, -89.9f, 89.9f);
            velocity_ = {};
            anchor_yaw_ = pose_.yaw;
            anchor_pitch_ = pose_.pitch;
        }

        bool should_auto_disable(int hurt_time, const config& cfg) const
        {
            return active_ && cfg.disable_on_damage && hurt_time > 0;
        }

        void step(const input_sample& input, const config& cfg)
        {
            if (!active_) return;
            if (!std::isfinite(input.dt_seconds) || !std::isfinite(input.forward) ||
                !std::isfinite(input.sideways) || !std::isfinite(input.vertical) ||
                !std::isfinite(input.delta_yaw) || !std::isfinite(input.delta_pitch))
                return;

            pose_.prev_pos = pose_.pos;
            pose_.prev_yaw = pose_.yaw;
            pose_.prev_pitch = pose_.pitch;

            // In Player control mode, camera stays parked in place while the player moves freely.
            if (cfg.control_mode == 1)
            {
                velocity_ = {};
                return;
            }

            pose_.yaw += input.delta_yaw;
            pose_.pitch = std::clamp(pose_.pitch + input.delta_pitch, -89.9f, 89.9f);

            const double dt = std::clamp(input.dt_seconds, 0.0, kMaxDeltaSeconds);
            if (dt <= 0.0) return;

            const double sprint_scale = input.sprint ? static_cast<double>(std::clamp(cfg.sprint_multiplier, 1.0f, 4.0f)) : 1.0;
            const double slow_scale = input.slow ? static_cast<double>(std::clamp(cfg.slow_multiplier, 0.1f, 1.0f)) : 1.0;
            const double scale = sprint_scale * slow_scale;
            const double horiz_speed = static_cast<double>(std::clamp(cfg.speed, 0.1f, 5.0f)) * kBaseBlocksPerSecond * scale;
            const double vert_speed = static_cast<double>(std::clamp(cfg.vertical_speed, 0.1f, 5.0f)) * kBaseBlocksPerSecond * scale;

            vec3 target_vel{};
            const double yaw_rad = static_cast<double>(pose_.yaw) * kDegToRad;
            const double sin_yaw = std::sin(yaw_rad);
            const double cos_yaw = std::cos(yaw_rad);

            if (cfg.flight_mode == 1)
            {
                // 3D Look-direction flight: forward follows pitch + yaw, strafe stays level.
                const double pitch_rad = static_cast<double>(pose_.pitch) * kDegToRad;
                const double sin_pitch = std::sin(pitch_rad);
                const double cos_pitch = std::cos(pitch_rad);

                const double fx = -sin_yaw * cos_pitch;
                const double fy = -sin_pitch;
                const double fz = cos_yaw * cos_pitch;

                const double sx = cos_yaw;
                const double sz = sin_yaw;

                double dx = static_cast<double>(input.forward) * fx + static_cast<double>(input.sideways) * sx;
                double dy = static_cast<double>(input.forward) * fy;
                double dz = static_cast<double>(input.forward) * fz + static_cast<double>(input.sideways) * sz;
                const double len = std::sqrt(dx * dx + dy * dy + dz * dz);
                if (len > 1e-6)
                {
                    target_vel.x = (dx / len) * horiz_speed;
                    target_vel.y = (dy / len) * horiz_speed;
                    target_vel.z = (dz / len) * horiz_speed;
                }
                if (input.vertical != 0.0f)
                    target_vel.y += static_cast<double>(std::clamp(input.vertical, -1.0f, 1.0f)) * vert_speed;
            }
            else
            {
                if (input.forward != 0.0f || input.sideways != 0.0f)
                {
                    const double dx = static_cast<double>(input.sideways) * cos_yaw - static_cast<double>(input.forward) * sin_yaw;
                    const double dz = static_cast<double>(input.forward) * cos_yaw + static_cast<double>(input.sideways) * sin_yaw;
                    const double len = std::hypot(dx, dz);
                    if (len > 1e-6)
                    {
                        target_vel.x = (dx / len) * horiz_speed;
                        target_vel.z = (dz / len) * horiz_speed;
                    }
                }
                if (input.vertical != 0.0f)
                    target_vel.y = static_cast<double>(std::clamp(input.vertical, -1.0f, 1.0f)) * vert_speed;
            }

            const float smooth = std::clamp(cfg.smoothing, 0.0f, 0.95f);
            if (smooth <= 0.001f)
            {
                velocity_ = target_vel;
            }
            else
            {
                const double rate = 2.5 + (1.0 - static_cast<double>(smooth)) * 28.0;
                const double alpha = 1.0 - std::exp(-dt * rate);
                velocity_.x += (target_vel.x - velocity_.x) * alpha;
                velocity_.y += (target_vel.y - velocity_.y) * alpha;
                velocity_.z += (target_vel.z - velocity_.z) * alpha;
                if (std::abs(velocity_.x) < 1e-4 && target_vel.x == 0.0) velocity_.x = 0.0;
                if (std::abs(velocity_.y) < 1e-4 && target_vel.y == 0.0) velocity_.y = 0.0;
                if (std::abs(velocity_.z) < 1e-4 && target_vel.z == 0.0) velocity_.z = 0.0;
            }

            pose_.pos.x += velocity_.x * dt;
            pose_.pos.y += velocity_.y * dt;
            pose_.pos.z += velocity_.z * dt;

            if (cfg.max_distance > 0 && input.has_body_pos &&
                std::isfinite(input.body_pos.x) && std::isfinite(input.body_pos.y) && std::isfinite(input.body_pos.z))
            {
                const double rx = pose_.pos.x - input.body_pos.x;
                const double ry = pose_.pos.y - input.body_pos.y;
                const double rz = pose_.pos.z - input.body_pos.z;
                const double dist = std::sqrt(rx * rx + ry * ry + rz * rz);
                const double limit = static_cast<double>(cfg.max_distance);
                if (dist > limit && dist > 1e-6)
                {
                    const double factor = limit / dist;
                    pose_.pos.x = input.body_pos.x + rx * factor;
                    pose_.pos.y = input.body_pos.y + ry * factor;
                    pose_.pos.z = input.body_pos.z + rz * factor;
                }
            }
        }

    private:
        bool active_ = false;
        camera_pose pose_{};
        vec3 velocity_{};
        float anchor_yaw_ = 0.0f;
        float anchor_pitch_ = 0.0f;
    };
}
