#pragma once

#include <algorithm>
#include <array>
#include <cmath>
#include <cstdint>
#include <cstdlib>
#include <string>
#include <string_view>

namespace modules::spotify_palette
{
    struct rgb
    {
        float r = 0.0f;
        float g = 0.0f;
        float b = 0.0f;
    };

    struct track_palette
    {
        rgb surface_top{};
        rgb surface_bottom{};
        rgb glow_tint{};
        rgb accent{};
        rgb accent_bright{};
        rgb rim{};
    };

    inline float clamp01(float value)
    {
        return std::isfinite(value) ? std::clamp(value, 0.0f, 1.0f) : 0.0f;
    }

    inline rgb mix_rgb(const rgb& a, const rgb& b, float t)
    {
        t = clamp01(t);
        return {
            a.r + (b.r - a.r) * t,
            a.g + (b.g - a.g) * t,
            a.b + (b.b - a.b) * t
        };
    }

    inline float luminance(const rgb& c)
    {
        return 0.2126f * c.r + 0.7152f * c.g + 0.0722f * c.b;
    }

    inline void rgb_to_hsv(float r, float g, float b, float& h, float& s, float& v)
    {
        const float hi = (std::max)(r, (std::max)(g, b));
        const float lo = (std::min)(r, (std::min)(g, b));
        const float delta = hi - lo;
        v = hi;
        s = hi > 1e-5f ? (delta / hi) : 0.0f;
        if (delta <= 1e-5f)
        {
            h = 0.0f;
            return;
        }
        if (hi == r) h = std::fmod((g - b) / delta, 6.0f);
        else if (hi == g) h = (b - r) / delta + 2.0f;
        else h = (r - g) / delta + 4.0f;
        h /= 6.0f;
        if (h < 0.0f) h += 1.0f;
    }

    inline rgb hsv_to_rgb(float h, float s, float v)
    {
        h = h - std::floor(h);
        s = clamp01(s);
        v = clamp01(v);
        const float c = v * s;
        const float x = c * (1.0f - std::fabs(std::fmod(h * 6.0f, 2.0f) - 1.0f));
        const float m = v - c;
        float r = 0.0f, g = 0.0f, b = 0.0f;
        const int sector = static_cast<int>(h * 6.0f) % 6;
        switch (sector)
        {
        case 0: r = c; g = x; b = 0.0f; break;
        case 1: r = x; g = c; b = 0.0f; break;
        case 2: r = 0.0f; g = c; b = x; break;
        case 3: r = 0.0f; g = x; b = c; break;
        case 4: r = x; g = 0.0f; b = c; break;
        default: r = c; g = 0.0f; b = x; break;
        }
        return { clamp01(r + m), clamp01(g + m), clamp01(b + m) };
    }

    inline rgb ensure_min_luminance(rgb c, float min_lum)
    {
        const float lum = luminance(c);
        if (lum >= min_lum) return c;
        const rgb lift{0.96f, 0.97f, 1.00f};
        const float denom = (std::max)(0.05f, luminance(lift) - lum);
        const float amount = clamp01((min_lum - lum) / denom);
        return mix_rgb(c, lift, amount);
    }

    inline track_palette idle_palette()
    {
        return {
            { 0.072f, 0.088f, 0.084f },
            { 0.042f, 0.048f, 0.052f },
            { 0.110f, 0.300f, 0.195f },
            { 0.118f, 0.843f, 0.376f },
            { 0.500f, 0.965f, 0.675f },
            { 0.560f, 0.880f, 0.680f }
        };
    }

    inline track_palette monochrome_palette()
    {
        return {
            { 0.086f, 0.092f, 0.110f },
            { 0.048f, 0.052f, 0.064f },
            { 0.220f, 0.242f, 0.295f },
            { 0.740f, 0.790f, 0.885f },
            { 0.930f, 0.950f, 0.990f },
            { 0.780f, 0.820f, 0.900f }
        };
    }

    inline track_palette build_from_hsv(float primary_h, float primary_s, float primary_v,
        float secondary_h, bool has_secondary)
    {
        const float h0 = primary_h - std::floor(primary_h);
        const float h1 = has_secondary
            ? (secondary_h - std::floor(secondary_h))
            : (h0 + 0.075f - std::floor(h0 + 0.075f));

        // Keep dark glass surfaces firmly below ~0.17 luminance for crisp white text contrast.
        const float surf_top_s = std::clamp(primary_s * 0.54f, 0.16f, 0.46f);
        const float surf_top_v = std::clamp(0.112f + 0.048f * primary_v, 0.105f, 0.165f);
        const float surf_bot_s = std::clamp(primary_s * 0.40f, 0.12f, 0.34f);
        const float surf_bot_v = std::clamp(0.056f + 0.024f * primary_v, 0.052f, 0.082f);

        const rgb surface_top = hsv_to_rgb(h0, surf_top_s, surf_top_v);
        const rgb surface_bottom = mix_rgb(
            hsv_to_rgb(h0, surf_bot_s, surf_bot_v),
            hsv_to_rgb(h1, surf_bot_s * 0.85f, surf_bot_v),
            has_secondary ? 0.38f : 0.15f);

        const rgb glow_tint = hsv_to_rgb(
            h0,
            std::clamp(primary_s * 0.80f, 0.28f, 0.74f),
            std::clamp(0.28f + 0.18f * primary_v, 0.26f, 0.46f));

        const float acc_s = std::clamp(primary_s * 1.05f, 0.46f, 0.86f);
        const float acc_v = std::clamp(0.76f + 0.20f * primary_v, 0.76f, 0.96f);
        const rgb accent = ensure_min_luminance(hsv_to_rgb(h0, acc_s, acc_v), 0.36f);

        const float hi_h = h0 + 0.032f;
        const rgb accent_bright = ensure_min_luminance(
            hsv_to_rgb(hi_h, acc_s * 0.56f, (std::min)(1.0f, acc_v + 0.14f)), 0.64f);

        const rgb rim = ensure_min_luminance(
            hsv_to_rgb(h0, std::clamp(acc_s * 0.52f, 0.20f, 0.56f), 0.84f), 0.52f);

        return { surface_top, surface_bottom, glow_tint, accent, accent_bright, rim };
    }

    // Deterministic, stable per-song palette fallback when album art is absent.
    inline track_palette derive_from_track_key(std::string_view title, std::string_view artist, std::string_view album = {})
    {
        if (title.empty() && artist.empty() && album.empty())
            return idle_palette();

        std::uint64_t hash = 14695981039346656037ull;
        auto mix_str = [&](std::string_view text) {
            for (const unsigned char ch : text)
            {
                hash ^= ch;
                hash *= 1099511628211ull;
            }
            hash ^= 0x1Fu;
            hash *= 1099511628211ull;
        };
        mix_str(title);
        mix_str(artist);
        mix_str(album);

        // Curated harmonic hue palette avoiding muddy dark-yellow/olive regions.
        static constexpr std::array<float, 12> curated_hues{{
            0.97f, // ruby crimson
            0.04f, // coral ember
            0.09f, // amber gold
            0.39f, // emerald mint
            0.47f, // arctic teal
            0.54f, // electric cyan
            0.60f, // cobalt azure
            0.67f, // indigo pulse
            0.75f, // royal violet
            0.82f, // orchid amethyst
            0.89f, // magenta rose
            0.93f  // neon blush
        }};

        const std::size_t idx = static_cast<std::size_t>(hash % curated_hues.size());
        const float micro_shift = (static_cast<float>((hash >> 16) & 0xFFu) / 255.0f - 0.5f) * 0.035f;
        const float h = curated_hues[idx] + micro_shift;
        const float s = 0.62f + 0.18f * (static_cast<float>((hash >> 24) & 0xFFu) / 255.0f);
        const float v = 0.78f + 0.14f * (static_cast<float>((hash >> 32) & 0xFFu) / 255.0f);
        const float h_sec = h + (((hash >> 40) & 1u) ? 0.085f : -0.085f);
        return build_from_hsv(h, s, v, h_sec, true);
    }

    // Fast O(~256) strided palette extraction from decoded 32bpp RGBA album art.
    // Intended to run once per artwork revision, never per frame.
    inline track_palette derive_from_artwork(const unsigned char* rgba, int width, int height,
        std::string_view title = {}, std::string_view artist = {}, std::string_view album = {})
    {
        if (!rgba || width <= 0 || height <= 0)
            return derive_from_track_key(title, artist, album);

        constexpr int buckets = 12;
        struct bucket
        {
            float weight = 0.0f;
            float sin_h = 0.0f;
            float cos_h = 0.0f;
            float s_sum = 0.0f;
            float v_sum = 0.0f;
        };
        std::array<bucket, buckets> hist{};

        const int step_x = (std::max)(1, width / 16);
        const int step_y = (std::max)(1, height / 16);
        int valid_samples = 0;
        float chromatic_samples = 0.0f;

        for (int y = step_y / 2; y < height; y += step_y)
        {
            const std::size_t row_offset = static_cast<std::size_t>(y) * static_cast<std::size_t>(width) * 4u;
            for (int x = step_x / 2; x < width; x += step_x)
            {
                const std::size_t px = row_offset + static_cast<std::size_t>(x) * 4u;
                if (rgba[px + 3] < 128u) continue;
                ++valid_samples;

                const float r = static_cast<float>(rgba[px + 0]) / 255.0f;
                const float g = static_cast<float>(rgba[px + 1]) / 255.0f;
                const float b = static_cast<float>(rgba[px + 2]) / 255.0f;

                float h = 0.0f, s = 0.0f, v = 0.0f;
                rgb_to_hsv(r, g, b, h, s, v);

                // Ignore near-black and blown-out highlights when selecting chromatic hue.
                if (s < 0.14f || v < 0.09f) continue;

                const float value_score = v > 0.94f
                    ? (1.0f - (v - 0.94f) / 0.06f) * 0.45f + 0.25f
                    : std::clamp((v - 0.08f) / 0.55f, 0.15f, 1.0f);
                const float sat_score = 0.20f + s * s * 1.65f;
                const float w = sat_score * value_score;
                chromatic_samples += s;

                const int idx = std::clamp(static_cast<int>(h * buckets), 0, buckets - 1);
                auto& bin = hist[static_cast<std::size_t>(idx)];
                const float angle = h * 6.28318530718f;
                bin.weight += w;
                bin.sin_h += std::sin(angle) * w;
                bin.cos_h += std::cos(angle) * w;
                bin.s_sum += s * w;
                bin.v_sum += v * w;
            }
        }

        if (valid_samples == 0)
            return derive_from_track_key(title, artist, album);

        int best = -1;
        for (int i = 0; i < buckets; ++i)
        {
            if (hist[static_cast<std::size_t>(i)].weight > (best < 0 ? 0.0f : hist[static_cast<std::size_t>(best)].weight))
                best = i;
        }

        if (best < 0 || chromatic_samples < static_cast<float>(valid_samples) * 0.08f)
            return monochrome_palette();

        // Find a secondary harmonic bucket at least 60 degrees away.
        int second = -1;
        for (int i = 0; i < buckets; ++i)
        {
            const int dist = (std::min)(std::abs(i - best), buckets - std::abs(i - best));
            if (dist < 2) continue;
            const float w = hist[static_cast<std::size_t>(i)].weight;
            if (w > hist[static_cast<std::size_t>(best)].weight * 0.24f &&
                w > (second < 0 ? 0.0f : hist[static_cast<std::size_t>(second)].weight))
            {
                second = i;
            }
        }

        auto resolve_hue = [](const bucket& b, int fallback_idx) {
            if (b.weight <= 1e-5f) return (static_cast<float>(fallback_idx) + 0.5f) / static_cast<float>(buckets);
            float angle = std::atan2(b.sin_h, b.cos_h) / 6.28318530718f;
            if (angle < 0.0f) angle += 1.0f;
            return angle;
        };

        const auto& b0 = hist[static_cast<std::size_t>(best)];
        const float h0 = resolve_hue(b0, best);
        const float s0 = b0.s_sum / b0.weight;
        const float v0 = b0.v_sum / b0.weight;
        const bool has_sec = second >= 0;
        const float h1 = has_sec ? resolve_hue(hist[static_cast<std::size_t>(second)], second) : h0;
        return build_from_hsv(h0, s0, v0, h1, has_sec);
    }

    inline track_palette lerp_palette(const track_palette& a, const track_palette& b, float t)
    {
        return {
            mix_rgb(a.surface_top, b.surface_top, t),
            mix_rgb(a.surface_bottom, b.surface_bottom, t),
            mix_rgb(a.glow_tint, b.glow_tint, t),
            mix_rgb(a.accent, b.accent, t),
            mix_rgb(a.accent_bright, b.accent_bright, t),
            mix_rgb(a.rim, b.rim, t)
        };
    }

    // Smoothly interpolates track palettes across song switches with zero per-frame
    // recomputation and no flicker when artwork updates.
    class animator
    {
    public:
        void reset()
        {
            initialized_ = false;
            last_frame_ = -1;
            cached_idle_ = false;
            cached_has_art_ = false;
            cached_revision_ = static_cast<std::uint64_t>(-1);
            cached_key_.clear();
            current_ = idle_palette();
            target_ = current_;
        }

        const track_palette& update(int frame_count, float dt, bool reduce_motion, bool is_idle,
            std::string_view title, std::string_view artist, std::string_view album,
            const unsigned char* artwork_rgba, int artwork_w, int artwork_h, std::uint64_t artwork_revision)
        {
            const bool has_art = !is_idle && artwork_rgba != nullptr && artwork_w > 0 && artwork_h > 0;
            const std::uint64_t effective_rev = has_art ? artwork_revision : 0u;
            std::string key;
            if (!is_idle)
            {
                key.reserve(title.size() + artist.size() + album.size() + 2);
                key.append(title);
                key.push_back('\x1f');
                key.append(artist);
                key.push_back('\x1f');
                key.append(album);
            }

            if (!initialized_ || is_idle != cached_idle_ || has_art != cached_has_art_ ||
                effective_rev != cached_revision_ || key != cached_key_)
            {
                cached_idle_ = is_idle;
                cached_has_art_ = has_art;
                cached_revision_ = effective_rev;
                cached_key_ = std::move(key);

                if (is_idle)
                    target_ = idle_palette();
                else if (has_art)
                    target_ = derive_from_artwork(artwork_rgba, artwork_w, artwork_h, title, artist, album);
                else
                    target_ = derive_from_track_key(title, artist, album);

                if (!initialized_ || reduce_motion)
                {
                    current_ = target_;
                    initialized_ = true;
                }
            }

            if (reduce_motion)
            {
                current_ = target_;
            }
            else if (last_frame_ != frame_count)
            {
                const float safe_dt = (std::isfinite(dt) && dt > 0.0f) ? (std::min)(dt, 0.10f) : 0.0f;
                const float blend = safe_dt > 0.0f ? (1.0f - std::exp(-5.5f * safe_dt)) : 0.0f;
                if (blend > 0.0f)
                    current_ = lerp_palette(current_, target_, blend);
            }
            last_frame_ = frame_count;
            return current_;
        }

    private:
        bool initialized_ = false;
        int last_frame_ = -1;
        bool cached_idle_ = false;
        bool cached_has_art_ = false;
        std::uint64_t cached_revision_ = static_cast<std::uint64_t>(-1);
        std::string cached_key_;
        track_palette current_ = idle_palette();
        track_palette target_ = idle_palette();
    };
}
