#pragma once
#include "blatant_aim_config.hpp"
#include <algorithm>
#include <array>
#include <cmath>

namespace blatant_aim_engine
{
    // Vertical fractions of the current pose, from legs through head.
    inline constexpr std::array<double,4> zones{.22,.45,.66,.88};

    inline double zone_score(double pitch_error,int zone,int previous)
    {
        return std::abs(pitch_error) - (zone==previous ? .65 : 0.);
    }

    inline bool inside_column(double y,double bottom,double height)
    {
        return height>0 && y>=bottom+height*.15 && y<=bottom+height*.90;
    }

    inline float speed_scale(const config& cfg, float angle)
    {
        if (!cfg.slowdown || angle>=cfg.slowdown_radius) return 1.f;
        const float x=std::clamp(angle/cfg.slowdown_radius,0.f,1.f);
        const float falloff=1.f-std::pow(x,cfg.slowdown_curve);
        return (std::max)(cfg.minimum_speed*.01f,1.f-cfg.slowdown_strength*.01f*falloff);
    }

    struct correction { float yaw, pitch; };

    inline float mouse_step(double sensitivity)
    {
        const double base = sensitivity * .6 + .2;
        return static_cast<float>(base * base * base * 8. * .15);
    }

    struct mouse_motion {
        int target = -1;
        float unit = 0;
        correction remainder{};

        void begin(int id, double sensitivity)
        {
            const float next = mouse_step(sensitivity);
            if (target != id || unit != next) remainder = {};
            unit = next;
            target = id;
        }

        float axis(float request, float error, float& pending) const
        {
            // A full step must bring the sight closer, even at high sensitivity.
            if (request == 0 || std::abs(error) <= unit * .5f) {
                pending = 0;
                return 0;
            }
            if (pending * request < 0) pending = 0;
            const float total = pending + request;
            const float limit = std::ceil(std::abs(error) / unit - .5f);
            const float counts = std::clamp(std::trunc(total / unit), -limit, limit);
            const float applied = counts * unit;
            pending = std::abs(counts) >= limit ? 0 : total - applied;
            return applied;
        }
    };

    inline correction step(const config& cfg,float yaw,float pitch,float dt,double seconds,
                           mouse_motion* mouse = nullptr)
    {
        const float angle=std::hypot(yaw,pitch);
        const float motion=2.f*cfg.deadzone-1.f;
        const float cutoff=.12f-motion*(motion>0 ? .12f : .38f);
        if (motion<=0 && std::abs(yaw)<=cutoff && std::abs(pitch)<=cutoff) {
            if (mouse) mouse->remainder = {};
            return {};
        }
        if (motion<0) {
            // Suppress small changes on either axis even while the other axis is turning.
            const auto damp=[&](float error) {
                const float weight=std::clamp((std::abs(error)-cutoff)/.45f,0.f,1.f);
                return error*(1.f+motion*(1.f-weight));
            };
            yaw=damp(yaw);
            pitch=damp(pitch);
        }
        if (motion>0) {
            // A continuous offset avoids frame-rate-dependent random walks.
            const float amount=.32f*motion*std::clamp(1.f-angle/2.f,0.f,1.f);
            if (std::abs(yaw)<=cutoff && std::abs(pitch)<=cutoff) yaw=pitch=0;
            yaw+=amount*static_cast<float>(std::sin(seconds*35.));
            pitch+=amount*.68f*static_cast<float>(std::sin(seconds*43.));
        }
        const float scaled_dt=dt*speed_scale(cfg,angle);
        const float blend=1.f-std::exp(-(8.f+cfg.strength*38.f)*scaled_dt);
        const float max_yaw=(180.f+720.f*cfg.strength)*scaled_dt;
        const float max_pitch=(130.f+520.f*cfg.strength)*scaled_dt;
        const correction desired{std::clamp(yaw*blend,-max_yaw,max_yaw),std::clamp(pitch*blend,-max_pitch,max_pitch)};
        if (!mouse || mouse->unit <= 0) return desired;
        return {mouse->axis(desired.yaw, yaw, mouse->remainder.yaw),
                mouse->axis(desired.pitch, pitch, mouse->remainder.pitch)};
    }

    struct adaptive_track {
        int id=-1,zone=-1;
        float pitch=0;
        float follow(int target,int next,float error,float dt)
        {
            if (target!=id || error==0 || pitch*error<0) pitch=0;
            id=target;
            zone=next;
            pitch+=(error-pitch)*(1.f-std::exp(-35.f*dt));
            // Do not carry momentum across a new aim point.
            pitch=std::clamp(pitch,-std::abs(error),std::abs(error));
            return pitch;
        }
    };
}
