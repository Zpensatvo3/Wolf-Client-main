#pragma once

#include <algorithm>
#include <array>
#include <cmath>

// Shared, UI-independent palette data and interrupted-transition handling.
namespace gui::theme
{
    struct color { float r, g, b; };
    struct palette { const char* name; std::array<color, 3> stops; };
    inline constexpr std::array<palette, 8> palettes{{
        { "onestep", {{{.48f, .18f, 1.00f}, {1.00f, .24f, .84f}, {.15f, .82f, 1.00f}}} },
        { "Crimson", {{{.92f, .10f, .22f}, {1.00f, .48f, .10f}, {1.00f, .14f, .46f}}} },
        { "Emerald", {{{.04f, .88f, .39f}, {.66f, 1.00f, .18f}, {.00f, .90f, .83f}}} },
        { "Ocean", {{{.12f, .31f, 1.00f}, {.00f, .90f, 1.00f}, {.42f, .30f, 1.00f}}} },
        { "Rose", {{{1.00f, .16f, .52f}, {1.00f, .69f, .48f}, {.72f, .23f, 1.00f}}} },
        { "Cyber", {{{.00f, .94f, 1.00f}, {.18f, 1.00f, .61f}, {.32f, .36f, 1.00f}}} },
        { "Sunset", {{{1.00f, .30f, .07f}, {1.00f, .82f, .15f}, {1.00f, .13f, .43f}}} },
        { "Mono", {{{1.00f, 1.00f, 1.00f}, {.65f, .69f, .77f}, {.31f, .35f, .43f}}} }
    }};
    inline constexpr int count = static_cast<int>(palettes.size());
    inline constexpr double cycle_seconds = 4.2;
    inline constexpr double offset_scale = 0.0038;
    inline constexpr double transition_seconds = .55;

    inline float smooth(float value)
    {
        value = std::clamp(value, 0.f, 1.f);
        return value * value * value * (value * (value * 6.f - 15.f) + 10.f);
    }

    inline color mix(color a, color b, float t)
    {
        return { a.r + (b.r - a.r) * t, a.g + (b.g - a.g) * t, a.b + (b.b - a.b) * t };
    }

    inline color sample(int index, double phase)
    {
        index = std::clamp(index, 0, count - 1);
        phase = std::isfinite(phase) ? phase - std::floor(phase) : 0.0;
        const double scaled = phase * 3.0;
        const int first = std::min(2, static_cast<int>(scaled));
        return mix(palettes[index].stops[first], palettes[index].stops[(first + 1) % 3],
            smooth(static_cast<float>(scaled - first)));
    }

    class transition
    {
        std::array<float, palettes.size()> source{};
        int target = 0;
        double started = 0.0;
        double last_time = 0.0;
        double phase_accum = 0.0;
        bool initialized = false;

        std::array<float, palettes.size()> weights(double now) const
        {
            const float t = smooth(static_cast<float>((now - started) / transition_seconds));
            auto result = source;
            for (float& weight : result) weight *= 1.f - t;
            result[target] += t;
            return result;
        }

    public:
        color evaluate(int requested, double now, int offset = 0, bool reduce_motion = false, double speed = 1.0)
        {
            requested = std::clamp(requested, 0, count - 1);
            if (!std::isfinite(now)) now = last_time;
            const double clamped_speed = std::isfinite(speed) ? std::clamp(speed, 0.25, 2.5) : 1.0;
            if (!initialized || now < last_time)
            {
                source = {};
                source[requested] = 1.f;
                target = requested;
                started = now;
                phase_accum = std::fmod(now, cycle_seconds) / cycle_seconds;
                if (phase_accum < 0.0) phase_accum += 1.0;
                initialized = true;
            }
            else if (now > last_time && !reduce_motion)
            {
                const double dt = now - last_time;
                phase_accum += std::fmod(dt * clamped_speed, cycle_seconds) / cycle_seconds;
                phase_accum -= std::floor(phase_accum);
            }
            if (requested != target)
            {
                // Preserve the currently displayed blend, even mid-transition.
                source = weights(now);
                target = requested;
                started = now;
            }
            last_time = now;
            if (reduce_motion)
            {
                source = {};
                source[target] = 1.f;
                return sample(target, -static_cast<double>(offset) * offset_scale);
            }
            // Subtracting offset makes higher offsets (further down) lag behind,
            // so the color wave flows visibly from top to bottom.
            const double phase = phase_accum - static_cast<double>(offset) * offset_scale;
            const auto blend = weights(now);
            color result{};
            for (int index = 0; index < count; ++index)
            {
                if (blend[index] == 0.f) continue;
                const color c = sample(index, phase);
                result.r += c.r * blend[index];
                result.g += c.g * blend[index];
                result.b += c.b * blend[index];
            }
            return result;
        }
    };
}
