#include "glint.hpp"
#include "block_icon_bindings.hpp"
#include "../../ui/settings_renderer.hpp"
#include "../../gui/gui.hpp"
#include "../../platform/jni/jni_context.hpp"
#include "../../services/game/client_context.hpp"
#include <Windows.h>
#include <GL/gl.h>
#include <algorithm>
#include <cmath>
#include <cstdint>
#include <vector>

#ifndef GL_UNPACK_ROW_LENGTH
#define GL_UNPACK_ROW_LENGTH 0x0CF2
#endif
#ifndef GL_UNPACK_SKIP_ROWS
#define GL_UNPACK_SKIP_ROWS 0x0CF3
#endif
#ifndef GL_UNPACK_SKIP_PIXELS
#define GL_UNPACK_SKIP_PIXELS 0x0CF4
#endif
#ifndef GL_PACK_ROW_LENGTH
#define GL_PACK_ROW_LENGTH 0x0D02
#endif
#ifndef GL_PACK_SKIP_ROWS
#define GL_PACK_SKIP_ROWS 0x0D03
#endif
#ifndef GL_PACK_SKIP_PIXELS
#define GL_PACK_SKIP_PIXELS 0x0D04
#endif
#ifndef GL_RGBA8
#define GL_RGBA8 0x8058
#endif

namespace
{
    constexpr float two_pi = 6.28318530718f;

    struct rgb
    {
        float r = 1.f, g = 1.f, b = 1.f;
    };

    float clamp01(float v)
    {
        return v < 0.f ? 0.f : (v > 1.f ? 1.f : v);
    }

    uint8_t to_byte(float v)
    {
        return static_cast<uint8_t>(std::lround(clamp01(v) * 255.f));
    }

    rgb hsv_to_rgb(float h, float s, float v)
    {
        h = h - std::floor(h);
        const float i = std::floor(h * 6.f);
        const float f = h * 6.f - i;
        const float p = v * (1.f - s);
        const float q = v * (1.f - f * s);
        const float t = v * (1.f - (1.f - f) * s);
        switch (static_cast<int>(i) % 6)
        {
        case 0: return { v, t, p };
        case 1: return { q, v, p };
        case 2: return { p, v, t };
        case 3: return { p, q, v };
        case 4: return { t, p, v };
        default: return { v, p, q };
        }
    }

    rgb lerp_rgb(const rgb& a, const rgb& b, float t)
    {
        t = clamp01(t);
        return {
            a.r + (b.r - a.r) * t,
            a.g + (b.g - a.g) * t,
            a.b + (b.b - a.b) * t
        };
    }

    struct gl_pixel_guard
    {
        GLint binding = 0;
        GLint pack_align = 4, pack_row = 0, pack_skip_p = 0, pack_skip_r = 0;
        GLint unpack_align = 4, unpack_row = 0, unpack_skip_p = 0, unpack_skip_r = 0;

        gl_pixel_guard()
        {
            glGetIntegerv(GL_TEXTURE_BINDING_2D, &binding);
            glGetIntegerv(GL_PACK_ALIGNMENT, &pack_align);
            glGetIntegerv(GL_PACK_ROW_LENGTH, &pack_row);
            glGetIntegerv(GL_PACK_SKIP_PIXELS, &pack_skip_p);
            glGetIntegerv(GL_PACK_SKIP_ROWS, &pack_skip_r);
            glGetIntegerv(GL_UNPACK_ALIGNMENT, &unpack_align);
            glGetIntegerv(GL_UNPACK_ROW_LENGTH, &unpack_row);
            glGetIntegerv(GL_UNPACK_SKIP_PIXELS, &unpack_skip_p);
            glGetIntegerv(GL_UNPACK_SKIP_ROWS, &unpack_skip_r);

            glPixelStorei(GL_PACK_ALIGNMENT, 1);
            glPixelStorei(GL_PACK_ROW_LENGTH, 0);
            glPixelStorei(GL_PACK_SKIP_PIXELS, 0);
            glPixelStorei(GL_PACK_SKIP_ROWS, 0);
            glPixelStorei(GL_UNPACK_ALIGNMENT, 1);
            glPixelStorei(GL_UNPACK_ROW_LENGTH, 0);
            glPixelStorei(GL_UNPACK_SKIP_PIXELS, 0);
            glPixelStorei(GL_UNPACK_SKIP_ROWS, 0);
        }

        ~gl_pixel_guard()
        {
            glPixelStorei(GL_PACK_ALIGNMENT, pack_align);
            glPixelStorei(GL_PACK_ROW_LENGTH, pack_row);
            glPixelStorei(GL_PACK_SKIP_PIXELS, pack_skip_p);
            glPixelStorei(GL_PACK_SKIP_ROWS, pack_skip_r);
            glPixelStorei(GL_UNPACK_ALIGNMENT, unpack_align);
            glPixelStorei(GL_UNPACK_ROW_LENGTH, unpack_row);
            glPixelStorei(GL_UNPACK_SKIP_PIXELS, unpack_skip_p);
            glPixelStorei(GL_UNPACK_SKIP_ROWS, unpack_skip_r);
            glBindTexture(GL_TEXTURE_2D, static_cast<GLuint>(binding));
        }
    };

    struct glint_target
    {
        const char* resource_id = nullptr;
        GLuint gl_id = 0;
        int width = 0;
        int height = 0;
        GLint min_filter = GL_LINEAR;
        GLint mag_filter = GL_LINEAR;
        std::vector<uint8_t> original_rgba;
        std::vector<uint8_t> working_rgba;
        bool modified = false;

        void reset_backup()
        {
            gl_id = 0;
            width = 0;
            height = 0;
            original_rgba.clear();
            working_rgba.clear();
            modified = false;
        }
    };

    GLuint resolve_texture_gl_id(const maps::TextureManager& manager, const char* resource_id)
    {
        if (!manager || !resource_id) return 0;
        const auto identifier = modules::block_icon_bindings::Identifier{}.parse.call(maps::String::create(resource_id));
        if (platform::jni_context::clear_exception() || !identifier) return 0;
        const auto texture = manager.getTexture.call(identifier);
        if (platform::jni_context::clear_exception() || !texture) return 0;
        const jint id = texture.getGlId.call();
        if (platform::jni_context::clear_exception() || id <= 0) return 0;
        return static_cast<GLuint>(id);
    }

    bool capture_original(glint_target& target, GLuint gl_id)
    {
        if (gl_id == 0 || glIsTexture(gl_id) != GL_TRUE) return false;
        gl_pixel_guard guard;
        glBindTexture(GL_TEXTURE_2D, gl_id);

        GLint w = 0, h = 0;
        glGetTexLevelParameteriv(GL_TEXTURE_2D, 0, GL_TEXTURE_WIDTH, &w);
        glGetTexLevelParameteriv(GL_TEXTURE_2D, 0, GL_TEXTURE_HEIGHT, &h);
        if (w <= 0 || h <= 0 || w > 1024 || h > 1024) return false;

        GLint min_f = GL_LINEAR, mag_f = GL_LINEAR;
        glGetTexParameteriv(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, &min_f);
        glGetTexParameteriv(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, &mag_f);

        std::vector<uint8_t> pixels(static_cast<size_t>(w) * static_cast<size_t>(h) * 4);
        glGetTexImage(GL_TEXTURE_2D, 0, GL_RGBA, GL_UNSIGNED_BYTE, pixels.data());
        if (glGetError() != GL_NO_ERROR) return false;

        target.gl_id = gl_id;
        target.width = static_cast<int>(w);
        target.height = static_cast<int>(h);
        target.min_filter = min_f;
        target.mag_filter = mag_f;
        target.original_rgba = std::move(pixels);
        target.working_rgba.resize(target.original_rgba.size());
        target.modified = false;
        return true;
    }

    void restore_target(glint_target& target)
    {
        if (!target.modified || target.gl_id == 0 || target.original_rgba.empty())
        {
            target.modified = false;
            return;
        }
        if (glIsTexture(target.gl_id) != GL_TRUE)
        {
            target.reset_backup();
            return;
        }
        gl_pixel_guard guard;
        glBindTexture(GL_TEXTURE_2D, target.gl_id);
        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, target.min_filter);
        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, target.mag_filter);
        glTexSubImage2D(GL_TEXTURE_2D, 0, 0, 0, target.width, target.height,
            GL_RGBA, GL_UNSIGNED_BYTE, target.original_rgba.data());
        target.modified = false;
    }

    void upload_working(glint_target& target)
    {
        if (target.gl_id == 0 || target.working_rgba.empty() || glIsTexture(target.gl_id) != GL_TRUE) return;
        gl_pixel_guard guard;
        glBindTexture(GL_TEXTURE_2D, target.gl_id);
        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_LINEAR);
        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_LINEAR);
        glTexSubImage2D(GL_TEXTURE_2D, 0, 0, 0, target.width, target.height,
            GL_RGBA, GL_UNSIGNED_BYTE, target.working_rgba.data());
        target.modified = true;
    }

    rgb sample_palette(const module_settings::glint& cfg, float u, float v, float time_sec)
    {
        if (cfg.color_mode == 1)
        {
            const ImVec4 theme = gui::get_dynamic_color().Value;
            return { theme.x, theme.y, theme.z };
        }
        if (cfg.color_mode == 2)
        {
            const float hue = time_sec * 0.22f * cfg.speed + (u + v) * 0.25f;
            return hsv_to_rgb(hue, 0.85f, 1.0f);
        }
        if (cfg.color_mode == 3)
        {
            const rgb c1{ cfg.color[0], cfg.color[1], cfg.color[2] };
            const rgb c2{ cfg.secondary_color[0], cfg.secondary_color[1], cfg.secondary_color[2] };
            const float mix = 0.5f + 0.5f * std::sin(two_pi * (u + v) + time_sec * 1.4f * cfg.speed);
            return lerp_rgb(c1, c2, mix);
        }
        return { cfg.color[0], cfg.color[1], cfg.color[2] };
    }

    float pattern_energy(int style, float u, float v, float scale, float time_sec, float speed)
    {
        // Snap scale to an integer multiple for seamless tiling across [0, 1).
        const float cycles = std::max(1.0f, std::round(scale * 2.0f));
        const float su = u * cycles;
        const float sv = v * cycles;

        switch (style)
        {
        case 1: // Smooth Wave
        {
            const float w1 = std::sin(two_pi * (su + sv * 0.5f));
            const float w2 = std::cos(two_pi * (sv - su * 0.5f));
            const float w3 = std::sin(two_pi * (su * 2.0f - sv));
            const float raw = 0.45f + 0.35f * (w1 * w2) + 0.20f * w3;
            return clamp01(std::pow(clamp01(raw), 1.35f));
        }
        case 2: // Sparkle
        {
            const float cell_u = su - std::floor(su) - 0.5f;
            const float cell_v = sv - std::floor(sv) - 0.5f;
            const float d = std::sqrt(cell_u * cell_u + cell_v * cell_v);
            const float cross = std::exp(-std::abs(cell_u) * 14.0f) * std::exp(-std::abs(cell_v) * 4.5f)
                              + std::exp(-std::abs(cell_v) * 14.0f) * std::exp(-std::abs(cell_u) * 4.5f);
            const float core = std::exp(-d * 7.5f);
            const float phase = std::floor(su) * 1.73f + std::floor(sv) * 2.41f;
            const float twinkle = 0.55f + 0.45f * std::sin(time_sec * 3.0f * speed + phase);
            const float base_mist = 0.14f + 0.08f * std::sin(two_pi * (su + sv));
            return clamp01(base_mist + (core * 0.65f + cross * 0.55f) * twinkle);
        }
        case 3: // Diagonal Stripes
        {
            const float band = 0.5f + 0.5f * std::sin(two_pi * (su + sv));
            return clamp01(0.08f + 0.92f * std::pow(band, 3.2f));
        }
        case 4: // Grid
        {
            const float fu = std::abs(su - std::floor(su) - 0.5f);
            const float fv = std::abs(sv - std::floor(sv) - 0.5f);
            const float edge = std::max(fu, fv);
            const float line = clamp01((edge - 0.36f) / 0.14f);
            const float diag = clamp01(1.0f - std::abs(fu - fv) * 6.0f) * 0.35f;
            return clamp01(0.08f + line * 0.85f + diag);
        }
        default:
            return 1.0f;
        }
    }

    void synthesize(glint_target& target, const module_settings::glint& cfg, float time_sec)
    {
        const int w = target.width;
        const int h = target.height;
        if (w <= 0 || h <= 0 || target.original_rgba.size() != static_cast<size_t>(w) * static_cast<size_t>(h) * 4)
            return;

        if (cfg.style == 5)
        {
            std::fill(target.working_rgba.begin(), target.working_rgba.end(), uint8_t{ 0 });
            upload_working(target);
            return;
        }

        const float pulse_gain = cfg.pulse
            ? (0.55f + 0.45f * std::sin(time_sec * 2.6f * cfg.speed))
            : 1.0f;
        const float gain = cfg.intensity * pulse_gain;

        const uint8_t* src = target.original_rgba.data();
        uint8_t* dst = target.working_rgba.data();

        for (int y = 0; y < h; ++y)
        {
            const float v = static_cast<float>(y) / static_cast<float>(h);
            for (int x = 0; x < w; ++x)
            {
                const float u = static_cast<float>(x) / static_cast<float>(w);
                const size_t idx = (static_cast<size_t>(y) * static_cast<size_t>(w) + static_cast<size_t>(x)) * 4;

                float energy = 0.0f;
                float alpha = 1.0f;
                if (cfg.style == 0)
                {
                    const float sr = src[idx] / 255.f;
                    const float sg = src[idx + 1] / 255.f;
                    const float sb = src[idx + 2] / 255.f;
                    const float sa = src[idx + 3] / 255.f;
                    energy = std::max({ sr, sg, sb });
                    alpha = sa;
                }
                else
                {
                    energy = pattern_energy(cfg.style, u, v, cfg.scale, time_sec, cfg.speed);
                    alpha = energy;
                }

                const rgb tint = sample_palette(cfg, u, v, time_sec);
                dst[idx]     = to_byte(tint.r * energy * gain);
                dst[idx + 1] = to_byte(tint.g * energy * gain);
                dst[idx + 2] = to_byte(tint.b * energy * gain);
                dst[idx + 3] = to_byte(alpha * std::min(gain, 1.5f));
            }
        }
        upload_working(target);
    }
}

struct modules::glint::runtime
{
    glint_target item_target{ "minecraft:textures/misc/enchanted_glint_item.png" };
    glint_target entity_target{ "minecraft:textures/misc/enchanted_glint_entity.png" };
    GLuint missing_gl_id = 0;
    int probe_cooldown = 0;
    bool has_applied = false;
    module_settings::glint last_settings{};
    uint64_t last_anim_ms = 0;

    bool is_animated(const module_settings::glint& cfg) const
    {
        return cfg.style != 5 && (cfg.color_mode == 1 || cfg.color_mode == 2 || cfg.color_mode == 3 || cfg.pulse || cfg.style == 2);
    }

    void restore_all()
    {
        restore_target(item_target);
        restore_target(entity_target);
        has_applied = false;
    }

    void refresh_targets(const maps::TextureManager& manager)
    {
        if (missing_gl_id == 0)
            missing_gl_id = resolve_texture_gl_id(manager, "minecraft:onestep_missingno_probe");

        auto check_target = [&](glint_target& target)
        {
            const GLuint current_id = resolve_texture_gl_id(manager, target.resource_id);
            if (current_id == 0 || current_id == missing_gl_id) return;
            if (current_id != target.gl_id)
            {
                target.reset_backup();
                if (capture_original(target, current_id))
                    has_applied = false;
            }
        };

        check_target(item_target);
        check_target(entity_target);
    }
};

modules::glint::glint() : module("glint", "Visual", "glint"), state_(std::make_unique<runtime>()) {}
modules::glint::~glint() = default;

void modules::glint::on_render_shutdown()
{
    if (state_) state_->restore_all();
}

void modules::glint::render_overlay()
{
    if (!state_) return;

    if (!enabled || gui::loader_visible || gui::should_unload)
    {
        state_->restore_all();
        return;
    }

    services::game::client_context context;
    if (!services::game::capture_client_context(context, false, false) || !context.instance)
        return;

    if (state_->probe_cooldown <= 0 || state_->item_target.gl_id == 0 || state_->entity_target.gl_id == 0)
    {
        const auto manager = context.instance.getTextureManager.call();
        if (!platform::jni_context::clear_exception() && manager)
            state_->refresh_targets(manager);
        state_->probe_cooldown = 90;
    }
    else
    {
        --state_->probe_cooldown;
    }

    const auto cfg = settings_.read();
    const uint64_t now_ms = GetTickCount64();
    const bool animated = state_->is_animated(cfg);
    const bool settings_changed = !state_->has_applied || !(state_->last_settings == cfg);
    const bool anim_due = animated && (now_ms - state_->last_anim_ms >= 33);

    if (!settings_changed && !anim_due)
        return;

    const float time_sec = static_cast<float>(now_ms) * 0.001f;

    if (cfg.items)
        synthesize(state_->item_target, cfg, time_sec);
    else
        restore_target(state_->item_target);

    if (cfg.armor)
        synthesize(state_->entity_target, cfg, time_sec);
    else
        restore_target(state_->entity_target);

    state_->last_settings = cfg;
    state_->last_anim_ms = now_ms;
    state_->has_applied = true;
}

void modules::glint::render_options()
{
    gui::settings::render(settings_, module_settings::glint::schema());
}
