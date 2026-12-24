#pragma once
#include <algorithm>
#include <cmath>
#include <cstddef>
namespace visual_effects_logic
{
    inline double smoothstep(double value)
    {
        const double t = std::clamp(value, 0., 1.);
        return t*t*(3.-2.*t);
    }
    inline float response(double elapsed, double speed)
    {
        if (!std::isfinite(elapsed) || elapsed <= 0.) return 0.f;
        return static_cast<float>(-std::expm1(-speed*elapsed));
    }
    inline float smooth_angle(float current, float target, double elapsed, bool snap)
    {
        const float delta=std::remainder(target-current,360.f);
        return std::remainder(current+delta*(snap ? 1.f : response(elapsed,22.)),360.f);
    }
    inline float health_label_y(float top, float bottom, float fill_top, float text_height)
    {
        const float first = top - 2.f;
        const float last = bottom - text_height + 2.f;
        // Distant players can project to fewer pixels than a single glyph.
        if (last < first)
            return top + (bottom - top - text_height) * .5f;
        return std::clamp(fill_top - text_height * .5f, first, last);
    }

    struct health_animation
    {
        float shown=0.f, trailing=0.f;
        float previous=0.f;
        double hold=0.;
        bool initialized=false;
        void update(float target, double elapsed, bool snap)
        {
            target=std::isfinite(target) ? std::clamp(target,0.f,1.f) : 0.f;
            if (!initialized || snap) {
                shown=trailing=previous=target; hold=0.; initialized=true; return;
            }
            if (target<previous-.002f) hold=.18;
            previous=target;
            const double dt=std::isfinite(elapsed) ? std::max(0.,elapsed) : 0.;
            shown+=(target-shown)*response(dt,14.);
            const double decay=std::max(0.,dt-hold);
            hold=std::max(0.,hold-dt);
            trailing+=(target-trailing)*response(decay,4.5);
            trailing=std::max(trailing,shown);
        }
    };
}
