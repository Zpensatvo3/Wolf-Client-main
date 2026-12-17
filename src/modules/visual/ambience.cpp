#ifndef NOMINMAX
#define NOMINMAX
#endif
#include "ambience.hpp"
#include "ambience_bindings.hpp"
#include "sky_bindings.hpp"
#include "sky_panorama.hpp"
#include "visual_effects_logic.hpp"
#include "../../cache/cache.hpp"
#include "../../gui/gui.hpp"
#include "../../gui/ui_state.hpp"
#include "../../platform/adapter/game_adapter.hpp"
#include "../../platform/jni/jni_context.hpp"
#include "../../services/game/client_context.hpp"
#include "../../services/game/overlay_context.hpp"
#include "../../ui/settings_renderer.hpp"
#include <algorithm>
#include <array>
#include <cmath>
#include <cstdint>
#include <vector>

namespace
{
    constexpr double pi = 3.14159265358979323846;

    struct vec3
    {
        double x = 0.0, y = 0.0, z = 0.0;
    };
    vec3 operator+(vec3 a, vec3 b) { return { a.x + b.x, a.y + b.y, a.z + b.z }; }
    vec3 operator-(vec3 a, vec3 b) { return { a.x - b.x, a.y - b.y, a.z - b.z }; }
    vec3 operator*(vec3 a, double s) { return { a.x * s, a.y * s, a.z * s }; }
    double dot(vec3 a, vec3 b) { return a.x * b.x + a.y * b.y + a.z * b.z; }
    vec3 cross(vec3 a, vec3 b) { return { a.y * b.z - a.z * b.y, a.z * b.x - a.x * b.z, a.x * b.y - a.y * b.x }; }
    vec3 normalize(vec3 v)
    {
        const double len = std::sqrt(dot(v, v));
        return len > 1e-9 ? vec3{ v.x / len, v.y / len, v.z / len } : vec3{ 0.0, 1.0, 0.0 };
    }
    bool finite(vec3 p) { return std::isfinite(p.x) && std::isfinite(p.y) && std::isfinite(p.z); }

    struct camera_frame
    {
        vec3 pos{};
        vec3 right{}, up{}, forward{};
        ImVec2 origin{}, size{};
        double focal = 1.0;

        bool project(vec3 world_pos, ImVec2& out_screen, double& out_depth, float margin = 48.f) const
        {
            const vec3 rel = world_pos - pos;
            const double vz = dot(rel, forward);
            if (vz <= 0.12) return false;
            const double vx = dot(rel, right);
            const double vy = dot(rel, up);
            const float sx = static_cast<float>(origin.x + size.x * 0.5 + vx * focal / vz);
            const float sy = static_cast<float>(origin.y + size.y * 0.5 - vy * focal / vz);
            if (!std::isfinite(sx) || !std::isfinite(sy)) return false;
            if (sx < origin.x - margin || sx > origin.x + size.x + margin ||
                sy < origin.y - margin || sy > origin.y + size.y + margin)
                return false;
            out_screen = { sx, sy };
            out_depth = vz;
            return true;
        }

        bool project_dir(vec3 dir, ImVec2& out_screen, float margin = 160.f) const
        {
            const double vz = dot(dir, forward);
            if (vz <= 0.05) return false;
            const double vx = dot(dir, right);
            const double vy = dot(dir, up);
            const float sx = static_cast<float>(origin.x + size.x * 0.5 + vx * focal / vz);
            const float sy = static_cast<float>(origin.y + size.y * 0.5 - vy * focal / vz);
            if (!std::isfinite(sx) || !std::isfinite(sy)) return false;
            if (sx < origin.x - margin || sx > origin.x + size.x + margin ||
                sy < origin.y - margin || sy > origin.y + size.y + margin)
                return false;
            out_screen = { sx, sy };
            return true;
        }
    };

    float clamp01(float v) { return std::isfinite(v) ? std::clamp(v, 0.f, 1.f) : 0.f; }

    struct palette_pair
    {
        std::array<float, 3> primary;
        std::array<float, 3> secondary;
    };

    palette_pair resolve_palette(const module_settings::ambience& cfg)
    {
        switch (cfg.aurora_palette)
        {
        case 1: // Live GrimUI Theme + harmonic shift
        {
            const ImVec4 a = gui::get_dynamic_color(0).Value;
            const ImVec4 b = gui::get_dynamic_color(140).Value;
            float h = 0.f, s = 0.f, v = 0.f;
            ImGui::ColorConvertRGBtoHSV(clamp01(b.x), clamp01(b.y), clamp01(b.z), h, s, v);
            h = std::fmod(h + 0.16f, 1.0f);
            s = std::clamp(s * 1.08f, 0.35f, 1.0f);
            v = std::clamp(v * 1.10f, 0.55f, 1.0f);
            float r2 = 0.f, g2 = 0.f, b2 = 0.f;
            ImGui::ColorConvertHSVtoRGB(h, s, v, r2, g2, b2);
            return {
                { clamp01(a.x), clamp01(a.y), clamp01(a.z) },
                { clamp01(r2), clamp01(g2), clamp01(b2) }
            };
        }
        case 2: // Solar
            return { { 1.00f, 0.34f, 0.46f }, { 0.98f, 0.72f, 0.18f } };
        case 3: // Mystic
            return { { 0.22f, 0.78f, 1.00f }, { 0.80f, 0.36f, 0.98f } };
        case 4: // Custom
            return {
                { clamp01(cfg.aurora_primary[0]), clamp01(cfg.aurora_primary[1]), clamp01(cfg.aurora_primary[2]) },
                { clamp01(cfg.aurora_secondary[0]), clamp01(cfg.aurora_secondary[1]), clamp01(cfg.aurora_secondary[2]) }
            };
        default: // Arctic (emerald green -> polar violet)
            return { { 0.10f, 0.96f, 0.62f }, { 0.56f, 0.28f, 0.98f } };
        }
    }

    jlong resolve_target_time(const module_settings::ambience& cfg)
    {
        switch (cfg.world_time)
        {
        case 1: return 12750; // Sunset
        case 2: return 13450; // Twilight
        case 3: return 18000; // Midnight
        case 4: return 23100; // Dawn
        case 5: return static_cast<jlong>(std::clamp(cfg.custom_time, 0, 24000));
        default: return -1;
        }
    }

    bool line_of_sight(const services::game::client_context& ctx, vec3 from, vec3 to)
    {
        using platform::jni_context::clear_exception;
        jni::frame ray_frame{ 24 };
        if (!ctx.world.raycast.is_valid()) return true;
        auto start = maps::Vec3d::new_object(&maps::Vec3d::constructor, from.x, from.y, from.z);
        auto end = maps::Vec3d::new_object(&maps::Vec3d::constructor, to.x, to.y, to.z);
        auto shape = maps::RaycastContext$ShapeType{}.COLLIDER.get();
        auto fluid = maps::RaycastContext$FluidHandling{}.NONE.get();
        if (clear_exception() || !start || !end || !shape || !fluid) return true;
        maps::Entity entity(ctx.player.object_instance, false);
        auto ray = maps::RaycastContext::new_object(&maps::RaycastContext::constructor, start, end, shape, fluid, entity);
        if (clear_exception() || !ray) return true;
        auto hit = ctx.world.raycast.call(ray);
        if (clear_exception() || !hit) return true;
        maps::HitResult view(hit.object_instance, false);
        auto type = view.getType.call();
        auto block = maps::HitResult$Type{}.BLOCK.get();
        if (clear_exception() || !type || !block) return true;
        const bool blocked = type.is_same_object(block);
        return clear_exception() ? true : !blocked;
    }

    bool capture_camera_frame(const services::game::client_context& ctx, camera_frame& out)
    {
        const float tick_delta = std::clamp(platform::adapter::get().get_tick_delta(ctx.instance), 0.f, 1.f);
        const auto cam_data = platform::adapter::get().get_camera_data(ctx.instance, ctx.player, tick_delta);
        if (platform::jni_context::clear_exception() || !cam_data.valid) return false;
        const vec3 cam_pos{ cam_data.pos.x, cam_data.pos.y, cam_data.pos.z };
        if (!finite(cam_pos) || !std::isfinite(cam_data.yaw) || !std::isfinite(cam_data.pitch) ||
            !std::isfinite(cam_data.fov) || cam_data.fov <= 1.f || cam_data.fov >= 179.f)
            return false;
        const auto* vp = ImGui::GetMainViewport();
        if (!vp || vp->Size.x <= 1.f || vp->Size.y <= 1.f) return false;

        out.pos = cam_pos;
        const double yaw = cam_data.yaw * pi / 180.0;
        const double pitch = cam_data.pitch * pi / 180.0;
        out.right = { -std::cos(yaw), 0.0, -std::sin(yaw) };
        out.up = { -std::sin(yaw) * std::sin(pitch), std::cos(pitch), std::cos(yaw) * std::sin(pitch) };
        out.forward = { -std::sin(yaw) * std::cos(pitch), -std::sin(pitch), std::cos(yaw) * std::cos(pitch) };
        out.origin = vp->Pos;
        out.size = vp->Size;
        const double tan_y = std::tan(cam_data.fov * pi / 360.0);
        if (!std::isfinite(tan_y) || tan_y <= 1e-5) return false;
        out.focal = out.size.y / (2.0 * tan_y);
        return true;
    }

    struct ambient_particle
    {
        vec3 pos{};
        vec3 vel{};
        double age = 0.0;
        double lifetime = 4.0;
        float size = 1.0f;
        float phase = 0.0f;
        float tint_mix = 0.0f;
        bool visible = true;
        double next_vis_check = 0.0;
    };

    struct sky_star
    {
        vec3 dir{};
        float size = 1.5f;
        float phase = 0.0f;
        float speed = 2.0f;
        float tint = 0.5f;
    };

    float hash11(int n)
    {
        std::uint32_t x = static_cast<std::uint32_t>(n);
        x = ((x >> 16) ^ x) * 0x45d9f3bu;
        x = ((x >> 16) ^ x) * 0x45d9f3bu;
        x = (x >> 16) ^ x;
        return static_cast<float>(x & 0x00ffffffu) * (1.0f / 16777216.0f);
    }

    void write_rain_gradient(ambience_bindings::World& world, float value)
    {
        using platform::jni_context::clear_exception;
        if (world.setRainGradient.is_valid())
        {
            world.setRainGradient.call(static_cast<jfloat>(value));
            clear_exception();
        }
        if (world.rainGradient.is_valid())
        {
            world.rainGradient.set(static_cast<jfloat>(value));
            clear_exception();
        }
        if (world.rainGradientPrev.is_valid())
        {
            world.rainGradientPrev.set(static_cast<jfloat>(value));
            clear_exception();
        }
    }

    void write_thunder_gradient(ambience_bindings::World& world, float value)
    {
        using platform::jni_context::clear_exception;
        if (world.setThunderGradient.is_valid())
        {
            world.setThunderGradient.call(static_cast<jfloat>(value));
            clear_exception();
        }
        if (world.thunderGradient.is_valid())
        {
            world.thunderGradient.set(static_cast<jfloat>(value));
            clear_exception();
        }
        if (world.thunderGradientPrev.is_valid())
        {
            world.thunderGradientPrev.set(static_cast<jfloat>(value));
            clear_exception();
        }
    }
}

struct modules::ambience::runtime
{
    services::game::overlay_session session;
    unsigned generation = 0;

    // 3D world-space particles
    std::vector<ambient_particle> particles;
    std::vector<ambient_particle> rain_drops;
    int last_particle_style = -1;
    double last_frame_time = -1.0;
    double last_rain_time = -1.0;
    std::uint64_t rng_state = 0x5A17E3B9C14D2F81ULL;
    std::size_t vis_cursor = 0;
    std::size_t rain_vis_cursor = 0;

    // Fallback 3D sky-dome aurora/stars when SkyBridge GPU pass is unavailable (e.g., Iris or missing Fabric API)
    std::vector<sky_star> dome_stars;
    static constexpr int sky_sectors = 16;
    std::array<float, sky_sectors> sector_open{};
    int sector_cursor = 0;
    double next_sector_probe = 0.0;
    double fallback_ready_at = 0.0;
    double sky_anim_time = 0.0;
    double last_sky_frame = -1.0;

    // Client-side world time / weather ownership for clean restoration
    maps::ClientWorld owned_world{ nullptr, true };
#if !ONESTEP_MINECRAFT_26_1
    maps::WorldProperties props{ nullptr, true };
    bool time_owned = false;
    jlong original_time = 0;
    jlong last_written_time = 0;
    bool rain_owned = false;
    jboolean original_rain = JNI_FALSE;
    float original_rain_gradient = 0.f;
    float original_thunder_gradient = 0.f;
#endif

    double next_rand()
    {
        rng_state ^= rng_state >> 12;
        rng_state ^= rng_state << 25;
        rng_state ^= rng_state >> 27;
        const std::uint64_t v = rng_state * 0x2545F4914F6CDD1DULL;
        return static_cast<double>(v >> 11) * (1.0 / 9007199254740992.0);
    }

    double rand_range(double lo, double hi) { return lo + (hi - lo) * next_rand(); }

    void ensure_dome_stars()
    {
        if (!dome_stars.empty()) return;
        dome_stars.reserve(110);
        for (int i = 0; i < 110; ++i)
        {
            const double az = hash11(i * 13 + 1) * 2.0 * pi;
            const double el = 0.14 + hash11(i * 13 + 2) * 1.28; // ~8 deg to ~81 deg elevation
            const double c = std::cos(el);
            sky_star s;
            s.dir = { std::cos(az) * c, std::sin(el), std::sin(az) * c };
            s.size = 1.0f + hash11(i * 13 + 3) * 2.1f;
            s.phase = hash11(i * 13 + 4) * 6.2831853f;
            s.speed = 1.4f + hash11(i * 13 + 5) * 3.0f;
            s.tint = hash11(i * 13 + 6);
            dome_stars.push_back(s);
        }
    }

    void restore_world_mood(bool restore_values)
    {
#if !ONESTEP_MINECRAFT_26_1
        using platform::jni_context::clear_exception;
        if (restore_values && jni::get_env())
        {
            if (time_owned && owned_world && props)
            {
                const jlong game_time = props.getTime.is_valid() ? props.getTime.call() : 0;
                clear_exception();
#if ONESTEP_MINECRAFT_VERSION >= 12104
                ambience_bindings::ClientWorld cw(owned_world.object_instance, false);
                if (cw.setTime.is_valid())
                {
                    cw.setTime.call(game_time, original_time, static_cast<jboolean>(JNI_TRUE));
                    clear_exception();
                }
                else if (props.setTimeOfDay.is_valid())
                {
                    props.setTimeOfDay.call(original_time);
                    clear_exception();
                }
#else
                if (props.setTimeOfDay.is_valid())
                {
                    props.setTimeOfDay.call(original_time);
                    clear_exception();
                }
#endif
            }
            if (rain_owned && owned_world)
            {
                ambience_bindings::World w(owned_world.object_instance, false);
                write_rain_gradient(w, original_rain_gradient);
                write_thunder_gradient(w, original_thunder_gradient);
                if (props && props.setRaining.is_valid())
                {
                    props.setRaining.call(original_rain);
                    clear_exception();
                }
            }
        }
        time_owned = false;
        rain_owned = false;
        props.clear_ref();
        owned_world.clear_ref();
#else
        (void)restore_values;
        owned_world.clear_ref();
#endif
    }

    void reset(bool restore_world = true)
    {
        restore_world_mood(restore_world);
        particles.clear();
        rain_drops.clear();
        last_particle_style = -1;
        last_frame_time = -1.0;
        last_rain_time = -1.0;
        last_sky_frame = -1.0;
        fallback_ready_at = 0.0;
        vis_cursor = 0;
        rain_vis_cursor = 0;
        sector_open.fill(0.0f);
        sector_cursor = 0;
        next_sector_probe = 0.0;
        session.reset();
    }

    void spawn_rain_drop(ambient_particle& p, vec3 anchor, bool initial_spread)
    {
        const double angle = rand_range(0.0, 2.0 * pi);
        const double dist = 1.2 + std::sqrt(next_rand()) * 13.5;
        p.pos.x = anchor.x + std::cos(angle) * dist;
        p.pos.z = anchor.z + std::sin(angle) * dist;
        p.pos.y = anchor.y + (initial_spread ? rand_range(-3.0, 12.0) : rand_range(7.0, 13.5));
        p.vel = { rand_range(-1.15, -0.55), rand_range(-19.5, -15.5), rand_range(0.25, 0.75) };
        p.lifetime = rand_range(0.75, 1.25);
        p.age = initial_spread ? rand_range(0.0, p.lifetime * 0.85) : 0.0;
        p.size = static_cast<float>(rand_range(0.85, 1.35));
        p.phase = static_cast<float>(rand_range(0.0, 2.0 * pi));
        p.tint_mix = static_cast<float>(next_rand());
        p.visible = true;
        p.next_vis_check = 0.0;
    }

    void update_and_draw_weather_rain(
        const services::game::client_context& ctx,
        const camera_frame& cam,
        const module_settings::ambience& cfg,
        bool reduced)
    {
        if (cfg.weather != 2 && cfg.weather != 3)
        {
            rain_drops.clear();
            last_rain_time = -1.0;
            return;
        }
        const double now = ImGui::GetTime();
        const double dt = (last_rain_time >= 0.0 && now >= last_rain_time && now - last_rain_time <= 0.25)
            ? (now - last_rain_time) : 0.016;
        last_rain_time = now;

        const int target_drops = reduced ? 28 : (cfg.weather == 3 ? 64 : 48);
        if (static_cast<int>(rain_drops.size()) > target_drops)
            rain_drops.resize(static_cast<std::size_t>(target_drops));
        while (static_cast<int>(rain_drops.size()) < target_drops)
        {
            ambient_particle p;
            spawn_rain_drop(p, cam.pos, true);
            rain_drops.push_back(p);
        }

        for (auto& p : rain_drops)
        {
            p.age += dt;
            p.pos = p.pos + p.vel * dt;
            const vec3 delta = p.pos - cam.pos;
            if (p.age >= p.lifetime || delta.y < -5.5 || dot(delta, delta) > 20.0 * 20.0)
                spawn_rain_drop(p, cam.pos, false);
        }

        // Check roof overhead + camera line-of-sight so rain never falls indoors
        int budget = 5;
        for (std::size_t n = 0; n < rain_drops.size() && budget > 0; ++n)
        {
            auto& p = rain_drops[rain_vis_cursor++ % rain_drops.size()];
            if (p.next_vis_check > now) continue;
            --budget;
            p.visible = line_of_sight(ctx, p.pos, p.pos + vec3{ 0.0, 14.0, 0.0 }) &&
                        line_of_sight(ctx, cam.pos, p.pos);
            p.next_vis_check = now + 0.18;
        }

        ImDrawList* draw = ImGui::GetBackgroundDrawList();
        if (!draw) return;

        for (const auto& p : rain_drops)
        {
            if (!p.visible) continue;
            const vec3 tail_world = p.pos - p.vel * 0.036;
            ImVec2 head_s{}, tail_s{};
            double depth_h = 0.0, depth_t = 0.0;
            if (!cam.project(p.pos, head_s, depth_h, 64.f) || !cam.project(tail_world, tail_s, depth_t, 64.f))
                continue;
            const float dist_fade = static_cast<float>(
                visual_effects_logic::smoothstep((depth_h - 0.8) / 1.2) *
                (1.0 - visual_effects_logic::smoothstep((depth_h - 11.5) / 4.5)));
            const float alpha = dist_fade * (cfg.weather == 3 ? 0.52f : 0.42f);
            if (alpha <= 0.01f) continue;
            const ImU32 col = ImGui::ColorConvertFloat4ToU32({
                0.74f + 0.12f * p.tint_mix,
                0.84f + 0.10f * p.tint_mix,
                0.98f,
                alpha
            });
            draw->AddLine(tail_s, head_s, col, std::clamp(1.25f * p.size, 1.0f, 2.0f));
        }
    }

    void spawn_particle(ambient_particle& p, int style, vec3 anchor, bool initial_spread)
    {
        const double radius = (style == 2 || style == 3) ? 14.0 : 12.5;
        const double angle = rand_range(0.0, 2.0 * pi);
        const double dist = std::sqrt(next_rand()) * radius;
        p.pos.x = anchor.x + std::cos(angle) * dist;
        p.pos.z = anchor.z + std::sin(angle) * dist;
        p.phase = static_cast<float>(rand_range(0.0, 2.0 * pi));
        p.tint_mix = static_cast<float>(next_rand());
        p.visible = true;
        p.next_vis_check = 0.0;

        switch (style)
        {
        case 2: // Snowfall
            p.pos.y = anchor.y + (initial_spread ? rand_range(-1.0, 10.5) : rand_range(6.5, 11.5));
            p.vel = { rand_range(-0.35, 0.55), rand_range(-1.45, -0.75), rand_range(-0.35, 0.45) };
            p.lifetime = rand_range(5.5, 9.0);
            p.size = static_cast<float>(rand_range(0.65, 1.35));
            break;
        case 3: // Sakura petals
            p.pos.y = anchor.y + (initial_spread ? rand_range(-0.5, 9.5) : rand_range(5.5, 10.5));
            p.vel = { rand_range(0.25, 0.95), rand_range(-0.95, -0.45), rand_range(-0.45, 0.45) };
            p.lifetime = rand_range(6.0, 10.0);
            p.size = static_cast<float>(rand_range(0.85, 1.45));
            break;
        case 4: // Stardust
            p.pos.y = anchor.y + (initial_spread ? rand_range(-1.5, 7.5) : rand_range(-1.5, 2.5));
            p.vel = { rand_range(-0.22, 0.22), rand_range(0.25, 0.72), rand_range(-0.22, 0.22) };
            p.lifetime = rand_range(4.5, 8.5);
            p.size = static_cast<float>(rand_range(0.75, 1.40));
            break;
        case 5: // Embers
            p.pos.y = anchor.y + (initial_spread ? rand_range(-1.5, 6.5) : rand_range(-1.5, 1.0));
            p.vel = { rand_range(-0.35, 0.35), rand_range(0.65, 1.45), rand_range(-0.35, 0.35) };
            p.lifetime = rand_range(3.2, 6.2);
            p.size = static_cast<float>(rand_range(0.70, 1.30));
            break;
        default: // Fireflies
            p.pos.y = anchor.y + rand_range(-1.0, 4.8);
            p.vel = { rand_range(-0.32, 0.32), rand_range(-0.14, 0.18), rand_range(-0.32, 0.32) };
            p.lifetime = rand_range(5.0, 9.5);
            p.size = static_cast<float>(rand_range(0.80, 1.35));
            break;
        }
        p.age = initial_spread ? rand_range(0.0, p.lifetime * 0.85) : 0.0;
    }

    float sample_sector_visibility(double az) const
    {
        double wrapped = std::fmod(az, 2.0 * pi);
        if (wrapped < 0.0) wrapped += 2.0 * pi;
        const double f = wrapped * (sky_sectors / (2.0 * pi));
        const int i0 = static_cast<int>(std::floor(f)) % sky_sectors;
        const int i1 = (i0 + 1) % sky_sectors;
        const float t = static_cast<float>(f - std::floor(f));
        return sector_open[i0] * (1.f - t) + sector_open[i1] * t;
    }

    void draw_fallback_sky_dome(
        const services::game::client_context& ctx,
        const camera_frame& cam,
        const module_settings::ambience& cfg,
        const palette_pair& pal,
        bool reduced)
    {
        const double now = ImGui::GetTime();
        const double dt = (last_sky_frame >= 0.0 && now >= last_sky_frame && now - last_sky_frame <= 0.25)
            ? (now - last_sky_frame) : 0.016;
        last_sky_frame = now;
        const double speed = std::clamp(cfg.aurora_speed, 0.1f, 3.0f);
        if (!reduced) sky_anim_time += dt * speed;

        // Probe sky openness in 16 azimuth sectors (bounded 3 rays/frame) so indoor ceilings hide the dome.
        if (now >= next_sector_probe)
        {
            next_sector_probe = now + 0.04;
            for (int k = 0; k < 3; ++k)
            {
                const int idx = sector_cursor++ % sky_sectors;
                const double az = (idx + 0.5) * (2.0 * pi / sky_sectors);
                const double el = 0.42;
                const vec3 dir{ std::cos(az) * std::cos(el), std::sin(el), std::sin(az) * std::cos(el) };
                const bool open_mid = line_of_sight(ctx, cam.pos, cam.pos + dir * 48.0);
                const bool open_up = line_of_sight(ctx, cam.pos, cam.pos + vec3{ 0.0, 28.0, 0.0 });
                const float target = (open_mid && open_up) ? 1.0f : (open_mid ? 0.55f : 0.0f);
                sector_open[idx] += (target - sector_open[idx]) * 0.45f;
            }
        }

        ImDrawList* draw = ImGui::GetBackgroundDrawList();
        if (!draw) return;

        const double t = sky_anim_time;

        // 1. Horizon glow band
        if (cfg.horizon_glow)
        {
            constexpr int h_segs = 36;
            const float h_alpha = 0.16f * std::clamp(cfg.aurora_intensity, 0.15f, 1.5f);
            for (int i = 0; i < h_segs; ++i)
            {
                const double a0 = i * (2.0 * pi / h_segs);
                const double a1 = (i + 1) * (2.0 * pi / h_segs);
                const float vis = sample_sector_visibility((a0 + a1) * 0.5);
                if (vis <= 0.02f) continue;
                const vec3 b0{ std::cos(a0), 0.01, std::sin(a0) };
                const vec3 b1{ std::cos(a1), 0.01, std::sin(a1) };
                const vec3 t0 = normalize({ std::cos(a0), 0.22, std::sin(a0) });
                const vec3 t1 = normalize({ std::cos(a1), 0.22, std::sin(a1) });
                ImVec2 sb0, sb1, st0, st1;
                if (!cam.project_dir(b0, sb0, 420.f) || !cam.project_dir(b1, sb1, 420.f) ||
                    !cam.project_dir(t0, st0, 420.f) || !cam.project_dir(t1, st1, 420.f))
                    continue;
                const float sway = 0.5f + 0.5f * std::sin(static_cast<float>(a0 * 2.0 + t * 0.2));
                const ImVec4 c{
                    pal.primary[0] * (1.f - sway) + pal.secondary[0] * sway,
                    pal.primary[1] * (1.f - sway) + pal.secondary[1] * sway,
                    pal.primary[2] * (1.f - sway) + pal.secondary[2] * sway,
                    h_alpha * vis
                };
                draw->AddQuadFilled(sb0, sb1, st1, st0, ImGui::ColorConvertFloat4ToU32(c));
            }
        }

        // 2. Twinkling 3D sky stars
        if (cfg.stars)
        {
            ensure_dome_stars();
            const float bright = std::clamp(cfg.star_brightness, 0.15f, 1.5f);
            for (const auto& s : dome_stars)
            {
                const double az = std::atan2(s.dir.z, s.dir.x);
                const float vis = sample_sector_visibility(az);
                if (vis <= 0.05f) continue;
                ImVec2 pt{};
                if (!cam.project_dir(s.dir, pt, 16.f)) continue;
                const float tw = reduced ? 0.85f : (0.55f + 0.45f * std::sin(static_cast<float>(t * s.speed + s.phase)));
                const float a = std::clamp(0.75f * bright * tw * vis, 0.f, 0.95f);
                const ImVec4 col{
                    0.78f + 0.22f * s.tint,
                    0.86f + 0.12f * s.tint,
                    1.00f - 0.14f * s.tint,
                    a
                };
                draw->AddCircleFilled(pt, s.size * 1.9f, ImGui::ColorConvertFloat4ToU32({ col.x, col.y, col.z, a * 0.22f }), 8);
                draw->AddCircleFilled(pt, s.size * 0.8f, ImGui::ColorConvertFloat4ToU32(col), 8);
            }
        }

        // 3. Multi-layered undulating 3D Northern Lights curtains
        if (cfg.northern_lights)
        {
            const int ribbon_count = cfg.aurora_quality == 0 ? 2 : (cfg.aurora_quality == 2 ? 4 : 3);
            const int segs = 44;
            const int v_bands = 4;
            const float intensity = std::clamp(cfg.aurora_intensity, 0.15f, 1.5f);
            const double base_el = 0.20 + std::clamp(cfg.aurora_height, 0.15f, 0.65f) * 0.68;

            for (int r = 0; r < ribbon_count; ++r)
            {
                const double r_phase = r * 2.094 + 0.45;
                const double el_center = base_el + (r - 1) * 0.11;
                const double curtain_h = 0.20 + (r % 2) * 0.07;

                for (int i = 0; i < segs; ++i)
                {
                    const double a0 = i * (2.0 * pi / segs);
                    const double a1 = (i + 1) * (2.0 * pi / segs);
                    const double am = (a0 + a1) * 0.5;
                    const float vis = sample_sector_visibility(am);
                    if (vis <= 0.03f) continue;

                    const auto wave_el = [&](double az) {
                        return std::clamp(
                            el_center + 0.085 * std::sin(az * 2.0 + t * 0.42 + r_phase)
                                      + 0.045 * std::cos(az * 4.0 - t * 0.68 + r_phase * 1.7),
                            0.08, 1.25);
                    };
                    const double e0 = wave_el(a0), e1 = wave_el(a1);
                    const float shimmer = 0.45f + 0.55f * std::pow(
                        0.5f + 0.5f * std::sin(static_cast<float>(am * 5.0 + t * 0.85 + r_phase)), 1.6f);
                    const float ray_col = 0.62f + 0.38f * std::sin(static_cast<float>(am * 19.0 - t * 1.3 + r * 3.1));

                    for (int b = 0; b < v_bands; ++b)
                    {
                        const float h0 = static_cast<float>(b) / v_bands;
                        const float h1 = static_cast<float>(b + 1) / v_bands;
                        const float hm = (h0 + h1) * 0.5f;
                        const double el00 = e0 + curtain_h * h0;
                        const double el01 = e0 + curtain_h * h1;
                        const double el10 = e1 + curtain_h * h0;
                        const double el11 = e1 + curtain_h * h1;

                        const vec3 d00{ std::cos(a0) * std::cos(el00), std::sin(el00), std::sin(a0) * std::cos(el00) };
                        const vec3 d10{ std::cos(a1) * std::cos(el10), std::sin(el10), std::sin(a1) * std::cos(el10) };
                        const vec3 d11{ std::cos(a1) * std::cos(el11), std::sin(el11), std::sin(a1) * std::cos(el11) };
                        const vec3 d01{ std::cos(a0) * std::cos(el01), std::sin(el01), std::sin(a0) * std::cos(el01) };

                        ImVec2 p00, p10, p11, p01;
                        if (!cam.project_dir(d00, p00, 420.f) || !cam.project_dir(d10, p10, 420.f) ||
                            !cam.project_dir(d11, p11, 420.f) || !cam.project_dir(d01, p01, 420.f))
                            continue;

                        const float v_env = (b == 0 ? 0.95f : (1.0f - hm * 0.78f)) * (1.0f - hm * 0.45f);
                        const float alpha = std::clamp(0.24f * intensity * shimmer * ray_col * v_env * vis, 0.f, 0.52f);
                        if (alpha <= 0.008f) continue;

                        const float c_mix = std::clamp(hm * 1.15f, 0.f, 1.f);
                        const ImVec4 col{
                            pal.primary[0] * (1.f - c_mix) + pal.secondary[0] * c_mix,
                            pal.primary[1] * (1.f - c_mix) + pal.secondary[1] * c_mix,
                            pal.primary[2] * (1.f - c_mix) + pal.secondary[2] * c_mix,
                            alpha
                        };
                        draw->AddQuadFilled(p00, p10, p11, p01, ImGui::ColorConvertFloat4ToU32(col));
                    }
                }
            }
        }

        // 4. Animated shooting stars
        if (cfg.shooting_stars && !reduced)
        {
            constexpr double periods[3]{ 5.8, 8.7, 12.1 };
            constexpr double offsets[3]{ 0.17, 0.53, 0.81 };
            for (int s = 0; s < 3; ++s)
            {
                const double raw = t / periods[s] + offsets[s];
                const int cycle = static_cast<int>(std::floor(raw));
                const double phase = (raw - std::floor(raw)) * periods[s];
                constexpr double duration = 1.05;
                if (phase > duration) continue;
                const double u = phase / duration;
                const float env = static_cast<float>(std::sin(u * pi));
                const double az = hash11(cycle * 31 + s * 7 + 1) * 2.0 * pi;
                const double el = 0.35 + hash11(cycle * 31 + s * 7 + 2) * 0.65;
                const float vis = sample_sector_visibility(az);
                if (vis <= 0.1f) continue;

                const vec3 start = normalize({ std::cos(az) * std::cos(el), std::sin(el), std::sin(az) * std::cos(el) });
                const vec3 up_ref = std::abs(start.y) < 0.9 ? vec3{ 0.0, 1.0, 0.0 } : vec3{ 1.0, 0.0, 0.0 };
                const vec3 t1 = normalize(cross(up_ref, start));
                const vec3 t2 = normalize(cross(start, t1));
                const double heading = (hash11(cycle * 31 + s * 7 + 3) - 0.5) * pi;
                const vec3 tangent = normalize(t1 * std::cos(heading) - t2 * (std::abs(std::sin(heading)) * 0.65));

                const double ang_head = 0.42 * u;
                const double ang_tail = std::max(0.0, ang_head - 0.10);
                const vec3 head = normalize(start * std::cos(ang_head) + tangent * std::sin(ang_head));
                const vec3 tail = normalize(start * std::cos(ang_tail) + tangent * std::sin(ang_tail));
                ImVec2 sh, st;
                if (!cam.project_dir(head, sh, 64.f) || !cam.project_dir(tail, st, 64.f)) continue;

                const ImU32 glow_col = ImGui::ColorConvertFloat4ToU32({ pal.primary[0], pal.primary[1], pal.primary[2], env * vis * 0.42f });
                const ImU32 core_col = ImGui::ColorConvertFloat4ToU32({ 1.f, 0.99f, 0.96f, env * vis * 0.92f });
                draw->AddLine(st, sh, glow_col, 4.0f);
                draw->AddLine(st, sh, core_col, 1.6f);
                draw->AddCircleFilled(sh, 3.2f, glow_col, 10);
                draw->AddCircleFilled(sh, 1.5f, core_col, 8);
            }
        }
    }

    void update_and_draw_particles(
        const services::game::client_context& ctx,
        const camera_frame& cam,
        const module_settings::ambience& cfg,
        const palette_pair& pal,
        bool reduced)
    {
        if (cfg.particles <= 0)
        {
            particles.clear();
            last_particle_style = 0;
            return;
        }

        const double now = ImGui::GetTime();
        const double dt = (last_frame_time >= 0.0 && now >= last_frame_time && now - last_frame_time <= 0.25)
            ? (now - last_frame_time) : 0.016;
        last_frame_time = now;

        const int target_count = reduced
            ? std::clamp(cfg.particle_count / 2, 8, 32)
            : std::clamp(cfg.particle_count, 12, 80);

        if (last_particle_style != cfg.particles)
        {
            particles.clear();
            last_particle_style = cfg.particles;
        }
        if (static_cast<int>(particles.size()) > target_count)
            particles.resize(static_cast<std::size_t>(target_count));
        while (static_cast<int>(particles.size()) < target_count)
        {
            ambient_particle p;
            spawn_particle(p, cfg.particles, cam.pos, true);
            particles.push_back(p);
        }

        const double motion_scale = reduced ? 0.25 : 1.0;
        for (auto& p : particles)
        {
            p.age += dt * motion_scale;
            const vec3 delta = p.pos - cam.pos;
            const double dist2 = dot(delta, delta);
            if (p.age >= p.lifetime || dist2 > 22.0 * 22.0 || std::abs(delta.y) > 15.0)
            {
                spawn_particle(p, cfg.particles, cam.pos, false);
                continue;
            }
            const double t = now + p.phase;
            if (cfg.particles == 1)
            {
                p.pos.x += (p.vel.x + std::sin(t * 1.15) * 0.28) * dt * motion_scale;
                p.pos.y += (p.vel.y + std::cos(t * 1.55) * 0.22) * dt * motion_scale;
                p.pos.z += (p.vel.z + std::cos(t * 0.95) * 0.28) * dt * motion_scale;
            }
            else if (cfg.particles == 2)
            {
                p.pos.x += (p.vel.x + std::sin(t * 0.85) * 0.32) * dt * motion_scale;
                p.pos.y += p.vel.y * dt * motion_scale;
                p.pos.z += (p.vel.z + std::cos(t * 0.72) * 0.28) * dt * motion_scale;
            }
            else if (cfg.particles == 3)
            {
                p.pos.x += (p.vel.x + std::sin(t * 1.8) * 0.55) * dt * motion_scale;
                p.pos.y += (p.vel.y + std::sin(t * 2.4) * 0.18) * dt * motion_scale;
                p.pos.z += (p.vel.z + std::cos(t * 1.5) * 0.48) * dt * motion_scale;
            }
            else if (cfg.particles == 4)
            {
                p.pos.x += (p.vel.x + std::sin(t * 0.9) * 0.18) * dt * motion_scale;
                p.pos.y += p.vel.y * dt * motion_scale;
                p.pos.z += (p.vel.z + std::cos(t * 0.9) * 0.18) * dt * motion_scale;
            }
            else
            {
                p.pos.x += (p.vel.x + std::sin(t * 2.6) * 0.35) * dt * motion_scale;
                p.pos.y += p.vel.y * dt * motion_scale;
                p.pos.z += (p.vel.z + std::cos(t * 2.2) * 0.35) * dt * motion_scale;
            }
        }

        int vis_budget = 4;
        for (std::size_t n = 0; n < particles.size() && vis_budget > 0; ++n)
        {
            auto& p = particles[vis_cursor++ % particles.size()];
            if (p.next_vis_check > now) continue;
            --vis_budget;
            p.visible = line_of_sight(ctx, cam.pos, p.pos);
            p.next_vis_check = now + 0.25;
        }

        ImDrawList* draw = ImGui::GetBackgroundDrawList();
        if (!draw) return;

        const float scale_mul = std::clamp(cfg.particle_scale, 0.5f, 2.0f);
        const float opacity_mul = std::clamp(cfg.particle_opacity, 0.15f, 1.0f);

        for (const auto& p : particles)
        {
            if (!p.visible) continue;
            ImVec2 screen{};
            double depth = 0.0;
            if (!cam.project(p.pos, screen, depth)) continue;

            const double life_t = std::clamp(p.age / std::max(p.lifetime, 0.1), 0.0, 1.0);
            const float fade = static_cast<float>(visual_effects_logic::envelope(life_t, 0.18));
            const float dist_fade = static_cast<float>(
                visual_effects_logic::smoothstep((depth - 0.6) / 1.4) *
                (1.0 - visual_effects_logic::smoothstep((depth - 14.0) / 7.0)));
            const float alpha = fade * dist_fade * opacity_mul;
            if (alpha <= 0.01f) continue;

            const float px_radius = std::clamp(
                static_cast<float>((0.055 * p.size * scale_mul) * cam.focal / depth),
                1.2f, 14.0f);

            ImVec4 col{ 1.f, 1.f, 1.f, alpha };
            if (cfg.particles == 1)
            {
                const float pulse = reduced ? 0.85f : (0.50f + 0.50f * std::sin(static_cast<float>(now * 3.1 + p.phase)));
                col.x = 0.96f * (1.f - 0.35f * p.tint_mix) + pal.primary[0] * (0.35f * p.tint_mix);
                col.y = 0.94f * (1.f - 0.35f * p.tint_mix) + pal.primary[1] * (0.35f * p.tint_mix);
                col.z = 0.42f * (1.f - 0.35f * p.tint_mix) + pal.primary[2] * (0.35f * p.tint_mix);
                col.w = alpha * pulse;
                draw->AddCircleFilled(screen, px_radius * 2.8f, ImGui::ColorConvertFloat4ToU32({ col.x, col.y, col.z, col.w * 0.14f }), 12);
                draw->AddCircleFilled(screen, px_radius * 1.6f, ImGui::ColorConvertFloat4ToU32({ col.x, col.y, col.z, col.w * 0.34f }), 12);
                draw->AddCircleFilled(screen, px_radius * 0.75f, ImGui::ColorConvertFloat4ToU32({ 1.f, 0.99f, 0.88f, col.w * 0.95f }), 10);
            }
            else if (cfg.particles == 2)
            {
                col = { 0.90f, 0.96f, 1.00f, alpha * 0.85f };
                draw->AddCircleFilled(screen, px_radius * 1.65f, ImGui::ColorConvertFloat4ToU32({ col.x, col.y, col.z, col.w * 0.22f }), 10);
                draw->AddCircleFilled(screen, px_radius * 0.80f, ImGui::ColorConvertFloat4ToU32(col), 10);
            }
            else if (cfg.particles == 3)
            {
                const float r_mix = p.tint_mix;
                col = { 1.00f, 0.62f + 0.18f * r_mix, 0.78f + 0.14f * r_mix, alpha * 0.90f };
                const float angle = reduced ? p.phase : static_cast<float>(now * 1.7 + p.phase);
                const float cs = std::cos(angle), sn = std::sin(angle);
                const float lx = px_radius * 1.55f, ly = px_radius * 0.82f;
                const ImVec2 p0{ screen.x + cs * lx, screen.y + sn * lx };
                const ImVec2 p1{ screen.x - sn * ly, screen.y + cs * ly };
                const ImVec2 p2{ screen.x - cs * lx, screen.y - sn * lx };
                const ImVec2 p3{ screen.x + sn * ly, screen.y - cs * ly };
                draw->AddCircleFilled(screen, px_radius * 2.1f, ImGui::ColorConvertFloat4ToU32({ col.x, col.y, col.z, col.w * 0.16f }), 10);
                draw->AddQuadFilled(p0, p1, p2, p3, ImGui::ColorConvertFloat4ToU32(col));
            }
            else if (cfg.particles == 4)
            {
                const float m = p.tint_mix;
                const float twinkle = reduced ? 0.88f : (0.58f + 0.42f * std::sin(static_cast<float>(now * 3.8 + p.phase)));
                col = {
                    pal.primary[0] * (1.f - m) + pal.secondary[0] * m,
                    pal.primary[1] * (1.f - m) + pal.secondary[1] * m,
                    pal.primary[2] * (1.f - m) + pal.secondary[2] * m,
                    alpha * twinkle
                };
                draw->AddCircleFilled(screen, px_radius * 2.5f, ImGui::ColorConvertFloat4ToU32({ col.x, col.y, col.z, col.w * 0.16f }), 12);
                const float arm = px_radius * 1.75f;
                const ImU32 ray_col = ImGui::ColorConvertFloat4ToU32({ col.x, col.y, col.z, col.w * 0.85f });
                draw->AddLine({ screen.x - arm, screen.y }, { screen.x + arm, screen.y }, ray_col, 1.15f);
                draw->AddLine({ screen.x, screen.y - arm }, { screen.x, screen.y + arm }, ray_col, 1.15f);
                draw->AddCircleFilled(screen, px_radius * 0.65f, ImGui::ColorConvertFloat4ToU32({ 1.f, 1.f, 1.f, col.w }), 8);
            }
            else
            {
                const float flicker = reduced ? 0.90f : (0.62f + 0.38f * std::sin(static_cast<float>(now * 7.5 + p.phase)));
                col = { 1.00f, 0.36f + 0.44f * p.tint_mix, 0.12f + 0.16f * p.tint_mix, alpha * flicker };
                draw->AddCircleFilled(screen, px_radius * 2.4f, ImGui::ColorConvertFloat4ToU32({ col.x, col.y, col.z, col.w * 0.20f }), 10);
                draw->AddCircleFilled(screen, px_radius * 0.85f, ImGui::ColorConvertFloat4ToU32({ 1.f, 0.88f, 0.55f, col.w * 0.95f }), 8);
            }
        }
    }

    void update_world_mood(const services::game::client_context& ctx, const module_settings::ambience& cfg)
    {
#if !ONESTEP_MINECRAFT_26_1
        using platform::jni_context::clear_exception;
        const jlong target_time = resolve_target_time(cfg);
        const bool want_time = target_time >= 0;
        const bool want_weather = cfg.weather >= 1 && cfg.weather <= 3;
        if (!want_time && !want_weather)
        {
            restore_world_mood(true);
            return;
        }
        if (!owned_world || !owned_world.is_same_object(ctx.world))
        {
            restore_world_mood(false);
            owned_world = maps::ClientWorld(ctx.world.object_instance, true);
            if (clear_exception()) { owned_world.clear_ref(); return; }
        }
        if (ctx.world.clientWorldProperties.is_valid())
        {
            auto live_props = ctx.world.clientWorldProperties.get();
            if (!clear_exception() && live_props && (!props || !props.is_same_object(live_props)))
            {
                props = maps::WorldProperties(live_props.object_instance, true);
                if (clear_exception()) props.clear_ref();
            }
        }

        // 1. Client-side World Time (uses ClientWorld.setTime on 1.21.4+ so the day-cycle does not fight back)
        if (want_time && props)
        {
            const jlong current_day = props.getTimeOfDay.is_valid() ? props.getTimeOfDay.call() : target_time;
            const bool read_ok = !clear_exception();
            if (read_ok && (!time_owned || current_day != last_written_time))
                original_time = current_day;

            if (!time_owned || !read_ok || current_day != target_time)
            {
                const jlong game_time = props.getTime.is_valid() ? props.getTime.call() : 0;
                clear_exception();
#if ONESTEP_MINECRAFT_VERSION >= 12104
                ambience_bindings::ClientWorld cw(ctx.world.object_instance, false);
                if (cw.setTime.is_valid())
                {
                    cw.setTime.call(game_time, target_time, static_cast<jboolean>(JNI_FALSE));
                    clear_exception();
                }
                else if (props.setTimeOfDay.is_valid())
                {
                    props.setTimeOfDay.call(target_time);
                    clear_exception();
                }
#else
                if (props.setTimeOfDay.is_valid())
                {
                    props.setTimeOfDay.call(target_time);
                    clear_exception();
                }
#endif
            }
            last_written_time = target_time;
            time_owned = true;
        }
        else if (!want_time && time_owned)
        {
            const jlong game_time = (props && props.getTime.is_valid()) ? props.getTime.call() : 0;
            clear_exception();
#if ONESTEP_MINECRAFT_VERSION >= 12104
            ambience_bindings::ClientWorld cw(ctx.world.object_instance, false);
            if (cw.setTime.is_valid())
            {
                cw.setTime.call(game_time, original_time, static_cast<jboolean>(JNI_TRUE));
                clear_exception();
            }
            else if (props && props.setTimeOfDay.is_valid())
            {
                props.setTimeOfDay.call(original_time);
                clear_exception();
            }
#else
            if (props && props.setTimeOfDay.is_valid())
            {
                props.setTimeOfDay.call(original_time);
                clear_exception();
            }
#endif
            time_owned = false;
        }

        // 2. Client-side Weather (sets World rainGradient + thunderGradient so rain/sky actually updates!)
        ambience_bindings::World w(ctx.world.object_instance, false);
        if (want_weather)
        {
            if (!rain_owned)
            {
                if (w.getRainGradient.is_valid())
                {
                    original_rain_gradient = w.getRainGradient.call(1.0f);
                    if (clear_exception() || !std::isfinite(original_rain_gradient)) original_rain_gradient = 0.f;
                }
                else if (w.rainGradient.is_valid())
                {
                    original_rain_gradient = w.rainGradient.get();
                    if (clear_exception() || !std::isfinite(original_rain_gradient)) original_rain_gradient = 0.f;
                }
                if (w.thunderGradient.is_valid())
                {
                    original_thunder_gradient = w.thunderGradient.get();
                    if (clear_exception() || !std::isfinite(original_thunder_gradient)) original_thunder_gradient = 0.f;
                }
                if (props && props.isRaining.is_valid())
                {
                    original_rain = props.isRaining.call();
                    if (clear_exception()) original_rain = JNI_FALSE;
                }
                rain_owned = true;
            }

            const float target_rain = (cfg.weather == 2 || cfg.weather == 3) ? 1.0f : 0.0f;
            const float target_thunder = (cfg.weather == 3) ? 1.0f : 0.0f;
            write_rain_gradient(w, target_rain);
            write_thunder_gradient(w, target_thunder);
            if (props && props.setRaining.is_valid())
            {
                props.setRaining.call(target_rain > 0.5f ? static_cast<jboolean>(JNI_TRUE) : static_cast<jboolean>(JNI_FALSE));
                clear_exception();
            }
        }
        else if (rain_owned)
        {
            write_rain_gradient(w, original_rain_gradient);
            write_thunder_gradient(w, original_thunder_gradient);
            if (props && props.setRaining.is_valid())
            {
                props.setRaining.call(original_rain);
                clear_exception();
            }
            rain_owned = false;
        }
#else
        (void)ctx;
        (void)cfg;
#endif
    }
};

modules::ambience::ambience() : module("ambience", "Visual", "ambience"), state_(std::make_unique<runtime>()) {}
modules::ambience::~ambience() = default;

void modules::ambience::run(::cache& cache)
{
#if !ONESTEP_MINECRAFT_26_1
    if (!enabled || gui::loader_visible || gui::should_unload) return;
    if (!cache.is_valid() || !cache.world) return;
    const auto cfg = settings_.read();
    const jlong target_time = resolve_target_time(cfg);
    const bool want_time = target_time >= 0;
    const bool want_weather = cfg.weather >= 1 && cfg.weather <= 3;
    if (!want_time && !want_weather) return;

    using platform::jni_context::clear_exception;
    jni::frame frame{ 24 };
    if (want_time && cache.world.clientWorldProperties.is_valid())
    {
        auto live_props = cache.world.clientWorldProperties.get();
        if (!clear_exception() && live_props && live_props.getTimeOfDay.is_valid())
        {
            const jlong current_day = live_props.getTimeOfDay.call();
            if (!clear_exception() && current_day != target_time)
            {
                const jlong game_time = live_props.getTime.is_valid() ? live_props.getTime.call() : 0;
                clear_exception();
#if ONESTEP_MINECRAFT_VERSION >= 12104
                ambience_bindings::ClientWorld cw(cache.world.object_instance, false);
                if (cw.setTime.is_valid())
                {
                    cw.setTime.call(game_time, target_time, static_cast<jboolean>(JNI_FALSE));
                    clear_exception();
                }
                else if (live_props.setTimeOfDay.is_valid())
                {
                    live_props.setTimeOfDay.call(target_time);
                    clear_exception();
                }
#else
                if (live_props.setTimeOfDay.is_valid())
                {
                    live_props.setTimeOfDay.call(target_time);
                    clear_exception();
                }
#endif
            }
        }
    }
    if (want_weather)
    {
        ambience_bindings::World w(cache.world.object_instance, false);
        const float target_rain = (cfg.weather == 2 || cfg.weather == 3) ? 1.0f : 0.0f;
        const float target_thunder = (cfg.weather == 3) ? 1.0f : 0.0f;
        if (w.rainGradient.is_valid())
        {
            const float cur = w.rainGradient.get();
            if (!clear_exception() && std::abs(cur - target_rain) > 0.01f)
            {
                write_rain_gradient(w, target_rain);
                write_thunder_gradient(w, target_thunder);
            }
        }
    }
#else
    (void)cache;
#endif
}

void modules::ambience::on_render_shutdown()
{
    sky_panorama::ambience_sky_state off{};
    sky_panorama::shared().configure_ambience(off);
    sky_panorama::shared().shutdown();
    if (!platform::jni_context::bind_current_thread()) return;
    try
    {
        jni::frame frame{ 32 };
        state_->reset(true);
    }
    catch (...)
    {
        platform::jni_context::clear_exception();
    }
}

void modules::ambience::render_overlay()
{
    if (!platform::jni_context::bind_current_thread())
    {
        if (!enabled) render_cleanup_pending = true;
        return;
    }
    struct cleanup { ~cleanup() { platform::jni_context::clear_exception(); } } clear_on_exit;
    jni::frame frame{ 96 };
    auto& state = *state_;
    const auto cfg = settings_.read();
    const bool reduced = gui::ui_state::get_preferences().reduce_motion;

    sky_panorama::ambience_sky_state sky_state{};
    struct publish_sky
    {
        sky_panorama::ambience_sky_state& state;
        ~publish_sky() { sky_panorama::shared().configure_ambience(state); }
    } publish{ sky_state };

    try
    {
        const auto generation = reset_generation_.load(std::memory_order_acquire);
        if (generation != state.generation)
        {
            state.reset(true);
            state.generation = generation;
        }
        if (!enabled || gui::loader_visible || gui::should_unload)
        {
            state.reset(true);
            return;
        }

        services::game::client_context context;
        if (!services::game::capture_client_context(context, true, false))
        {
            state.reset(false);
            return;
        }

        const services::game::overlay_identity identity(context.world, context.player);
        if (!state.session.matches(identity))
        {
            state.reset(false);
            state.session.observe(identity);
        }

        const palette_pair pal = resolve_palette(cfg);
        const double now = ImGui::GetTime();
        if (state.fallback_ready_at <= 0.0) state.fallback_ready_at = now + 0.45;

        // Publish GPU sky-dome aurora / starfield / shooting stars / horizon glow
        const bool wants_sky_fx = cfg.northern_lights || cfg.stars || cfg.shooting_stars || cfg.horizon_glow;
        bool has_skylight = false;
        if (wants_sky_fx)
        {
            sky_bindings::World world(context.world.object_instance, false);
            auto dimension = world.getDimension.call();
            has_skylight = !platform::jni_context::clear_exception() && dimension &&
                dimension.hasSkyLight.call() == JNI_TRUE && !platform::jni_context::clear_exception();
            if (has_skylight && sky_panorama::shared().connect())
            {
                sky_state.enabled = true;
                sky_state.reduce_motion = reduced;
                sky_state.northern_lights = cfg.northern_lights;
                sky_state.aurora_quality = std::clamp(cfg.aurora_quality, 0, 2);
                sky_state.aurora_intensity = std::clamp(cfg.aurora_intensity, 0.15f, 1.50f);
                sky_state.aurora_speed = std::clamp(cfg.aurora_speed, 0.1f, 3.0f);
                sky_state.aurora_height = std::clamp(cfg.aurora_height, 0.15f, 0.65f);
                sky_state.aurora_primary = pal.primary;
                sky_state.aurora_secondary = pal.secondary;
                sky_state.stars = cfg.stars;
                sky_state.star_brightness = std::clamp(cfg.star_brightness, 0.15f, 1.50f);
                sky_state.shooting_stars = cfg.shooting_stars;
                sky_state.horizon_glow = cfg.horizon_glow;
                sky_state.sky_contrast = std::clamp(cfg.sky_contrast, 0.0f, 0.85f);
            }
        }

        // Apply client-side world time & weather gradients
        state.update_world_mood(context, cfg);

        camera_frame cam;
        if (capture_camera_frame(context, cam))
        {
            // Render biome-independent 3D rain streaks when Rain/Thunder weather is selected
            state.update_and_draw_weather_rain(context, cam, cfg, reduced);

            // Render 3D world-space ambient particles around the player
            state.update_and_draw_particles(context, cam, cfg, pal, reduced);
        }
    }
    catch (...)
    {
        platform::jni_context::clear_exception();
        sky_state.enabled = false;
        state.reset(false);
    }
}

void modules::ambience::render_options()
{
    gui::settings::render(settings_, module_settings::ambience::schema());
    const auto cfg = settings_.read();
    if (cfg.northern_lights || cfg.stars || cfg.shooting_stars || cfg.horizon_glow)
    {
        const char* error = sky_panorama::shared().ambience_error();
        if (error && *error)
            ImGui::TextWrapped("%s", error);
    }
}
