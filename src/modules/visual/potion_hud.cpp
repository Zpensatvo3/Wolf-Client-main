#ifndef NOMINMAX
#define NOMINMAX
#endif
#include "potion_hud.hpp"
#include "../../ui/settings_renderer.hpp"
#include "../../gui/gui.hpp"
#include "../../gui/surface_style.hpp"
#include "../../gui/ui_state.hpp"
#include "../../platform/jni/jni_context.hpp"
#include "../../services/game/client_context.hpp"
#include "../../services/game/overlay_context.hpp"
#include <Windows.h>
#include <GL/gl.h>
#include <imgui/imgui.h>
#include <algorithm>
#include <array>
#include <cfloat>
#include <cmath>
#include <cstdio>
#include <string>
#include <vector>

namespace
{
    namespace bindings
    {
        BEGIN_KLASS_DEF(EffectEntry, ONESTEP_MC_NAME("net/minecraft/class_6880"))
#if ONESTEP_MINECRAFT_26_1
            jni::method<maps::Object, "value"> value{ *this };
#else
            jni::method<maps::Object, "comp_349"> value{ *this };
#endif
        END_KLASS_DEF()

        BEGIN_KLASS_DEF(EffectType, ONESTEP_MC_NAME("net/minecraft/class_1291"))
#if ONESTEP_MINECRAFT_26_1
            jni::method<maps::Text, "getDisplayName"> getName{ *this };
            jni::method<jint, "getColor"> getColor{ *this };
#else
            jni::method<maps::Text, "method_5560"> getName{ *this };
            jni::method<jint, "method_5556"> getColor{ *this };
#endif
        END_KLASS_DEF()

        BEGIN_KLASS_DEF(EffectInstance, ONESTEP_MC_NAME("net/minecraft/class_1293"))
#if ONESTEP_MINECRAFT_26_1
            jni::method<EffectEntry, "getEffect"> getEffectType{ *this };
            jni::method<jint, "getDuration"> getDuration{ *this };
            jni::method<jint, "getAmplifier"> getAmplifier{ *this };
#else
            jni::method<EffectEntry, "method_5579"> getEffectType{ *this };
            jni::method<jint, "method_5584"> getDuration{ *this };
            jni::method<jint, "method_5578"> getAmplifier{ *this };
#endif
        END_KLASS_DEF()

        BEGIN_KLASS_DEF(LivingEffects, ONESTEP_MC_NAME("net/minecraft/class_1309"))
#if ONESTEP_MINECRAFT_26_1
            jni::method<maps::Collection, "getActiveEffects"> getStatusEffects{ *this };
#else
            jni::method<maps::Collection, "method_6026"> getStatusEffects{ *this };
#endif
        END_KLASS_DEF()

        BEGIN_KLASS_DEF(EffectSprite, ONESTEP_MC_NAME("net/minecraft/class_1058"))
#if ONESTEP_MINECRAFT_26_1
            jni::method<jfloat, "getU0"> minU{ *this };
            jni::method<jfloat, "getU1"> maxU{ *this };
            jni::method<jfloat, "getV0"> minV{ *this };
            jni::method<jfloat, "getV1"> maxV{ *this };
            jni::method<maps::Identifier, "atlasLocation"> atlasId{ *this };
#else
            jni::method<jfloat, "method_4594"> minU{ *this };
            jni::method<jfloat, "method_4577"> maxU{ *this };
            jni::method<jfloat, "method_4593"> minV{ *this };
            jni::method<jfloat, "method_4575"> maxV{ *this };
            jni::method<maps::Identifier, "method_45852"> atlasId{ *this };
#endif
        END_KLASS_DEF()

#if ONESTEP_MINECRAFT_VERSION >= 12111
        BEGIN_KLASS_DEF(SpriteAtlas, ONESTEP_MC_NAME("net/minecraft/class_1059"))
#if ONESTEP_MINECRAFT_26_1
            jni::method<EffectSprite, "getSprite", jni::NOT_STATIC, maps::Identifier> getSprite{ *this };
#else
            jni::method<EffectSprite, "method_4608", jni::NOT_STATIC, maps::Identifier> getSprite{ *this };
#endif
        END_KLASS_DEF()

        BEGIN_KLASS_DEF(AtlasManager, ONESTEP_MC_NAME("net/minecraft/class_11697"))
#if ONESTEP_MINECRAFT_26_1
            jni::method<SpriteAtlas, "getAtlasOrThrow", jni::NOT_STATIC, maps::Identifier> getAtlas{ *this };
#else
            jni::method<SpriteAtlas, "method_73025", jni::NOT_STATIC, maps::Identifier> getAtlas{ *this };
#endif
        END_KLASS_DEF()

        BEGIN_KLASS_DEF(Atlases, ONESTEP_MC_NAME("net/minecraft/class_10725"))
#if ONESTEP_MINECRAFT_26_1
            jni::field<maps::Identifier, "GUI", jni::STATIC> GUI{ *this };
#else
            jni::field<maps::Identifier, "field_56385", jni::STATIC> GUI{ *this };
#endif
        END_KLASS_DEF()

        BEGIN_KLASS_DEF(HudEffectIcon, ONESTEP_MC_NAME("net/minecraft/class_329"))
#if ONESTEP_MINECRAFT_26_1
            jni::method<maps::Identifier, "getMobEffectSprite", jni::STATIC, EffectEntry> spriteId{ *this };
#else
            jni::method<maps::Identifier, "method_71644", jni::STATIC, EffectEntry> spriteId{ *this };
#endif
        END_KLASS_DEF()

        BEGIN_KLASS_DEF(ClientAtlasAccess, ONESTEP_MC_NAME("net/minecraft/class_310"))
#if ONESTEP_MINECRAFT_26_1
            jni::method<AtlasManager, "getAtlasManager"> getAtlasManager{ *this };
#else
            jni::method<AtlasManager, "method_72703"> getAtlasManager{ *this };
#endif
        END_KLASS_DEF()
#else
        BEGIN_KLASS_DEF(EffectSpriteManager, "net/minecraft/class_4074")
            jni::method<EffectSprite, "method_18663", jni::NOT_STATIC, EffectEntry> getSprite{ *this };
        END_KLASS_DEF()

        BEGIN_KLASS_DEF(ClientEffectSprites, "net/minecraft/class_310")
            jni::method<EffectSpriteManager, "method_18505"> getStatusEffectSpriteManager{ *this };
        END_KLASS_DEF()
#endif
    }

    struct potion_row
    {
        std::string name;
        std::string duration_text;
        int duration_ticks = 0;
        int amplifier = 0;
        ImU32 effect_color = IM_COL32(150, 190, 255, 255);
        std::uintptr_t texture = 0;
        ImVec2 uv0{ 0.f, 0.f };
        ImVec2 uv1{ 1.f, 1.f };
    };

    std::string roman_numeral(int amplifier)
    {
        const int level = amplifier + 1;
        if (level <= 1) return {};
        static constexpr const char* table[] = {
            "", "", "II", "III", "IV", "V", "VI", "VII", "VIII", "IX", "X"
        };
        if (level < static_cast<int>(std::size(table))) return table[level];
        return std::to_string(level);
    }

    std::string format_duration(int ticks)
    {
        if (ticks < 0 || ticks >= 72000 * 10) return "**:**";
        const int total_seconds = std::max(0, ticks / 20);
        const int minutes = total_seconds / 60;
        const int seconds = total_seconds % 60;
        char buffer[24]{};
        std::snprintf(buffer, sizeof(buffer), "%d:%02d", minutes, seconds);
        return buffer;
    }

    void ensure_nearest_filter(GLuint gl_id)
    {
        if (!gl_id) return;
        static GLuint last_nearest_atlas = 0;
        if (gl_id == last_nearest_atlas) return;
        GLint prev = 0;
        glGetIntegerv(GL_TEXTURE_BINDING_2D, &prev);
        glBindTexture(GL_TEXTURE_2D, gl_id);
        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_NEAREST);
        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_NEAREST);
        glBindTexture(GL_TEXTURE_2D, static_cast<GLuint>(prev));
        last_nearest_atlas = gl_id;
    }

    struct cached_effect_sprite
    {
        std::uintptr_t texture = 0;
        ImVec2 uv0{}, uv1{};
    };
    std::unordered_map<std::string, cached_effect_sprite> s_effect_sprite_cache;

    // Crisp vector potion flask logo for header and fallback icons
    void draw_flask_logo(ImDrawList* draw, ImVec2 center, float radius, ImU32 liquid_color, ImU32 glass_color)
    {
        const float r = radius;
        // Flask body (rounded bulb)
        const ImVec2 bulb_c(center.x, center.y + r * 0.24f);
        const float bulb_r = r * 0.64f;
        draw->AddCircleFilled(bulb_c, bulb_r, IM_COL32(18, 20, 28, 230), 20);

        // Glowing liquid fill inside lower two-thirds of the bulb
        draw->PushClipRect(
            ImVec2(bulb_c.x - bulb_r, bulb_c.y - bulb_r * 0.12f),
            ImVec2(bulb_c.x + bulb_r, bulb_c.y + bulb_r), true);
        draw->AddCircleFilled(bulb_c, bulb_r - 1.1f, liquid_color, 20);
        draw->PopClipRect();

        // Glass neck & rim
        const float neck_w = r * 0.34f;
        const float neck_top = center.y - r * 0.80f;
        const float neck_bot = bulb_c.y - bulb_r * 0.72f;
        draw->AddRectFilled(ImVec2(center.x - neck_w * 0.5f, neck_top),
            ImVec2(center.x + neck_w * 0.5f, neck_bot), IM_COL32(22, 24, 34, 210), 1.0f);
        draw->AddLine(ImVec2(center.x - neck_w * 0.75f, neck_top),
            ImVec2(center.x + neck_w * 0.75f, neck_top), glass_color, std::max(1.2f, r * 0.16f));
        draw->AddLine(ImVec2(center.x - neck_w * 0.5f, neck_top),
            ImVec2(center.x - neck_w * 0.5f, neck_bot), glass_color, std::max(1.0f, r * 0.12f));
        draw->AddLine(ImVec2(center.x + neck_w * 0.5f, neck_top),
            ImVec2(center.x + neck_w * 0.5f, neck_bot), glass_color, std::max(1.0f, r * 0.12f));

        // Bulb glass outline & tiny specular reflection dot
        draw->AddCircle(bulb_c, bulb_r, glass_color, 20, std::max(1.1f, r * 0.13f));
        draw->AddCircleFilled(ImVec2(bulb_c.x - bulb_r * 0.35f, bulb_c.y - bulb_r * 0.25f),
            std::max(1.0f, r * 0.12f), IM_COL32(255, 255, 255, 190), 10);
    }

    bool resolve_effect_sprite(const services::game::client_context& context,
        const bindings::EffectEntry& entry, std::uintptr_t& out_tex, ImVec2& out_uv0, ImVec2& out_uv1)
    {
        out_tex = 0;
        if (!context.instance || !entry) return false;
        bindings::EffectSprite sprite{};
        GLuint atlas_gl = 0;

#if ONESTEP_MINECRAFT_VERSION >= 12111
        auto client_atlas = bindings::ClientAtlasAccess(context.instance.object_instance, false);
        auto atlas_mgr = client_atlas.getAtlasManager.is_valid() ? client_atlas.getAtlasManager.call() : bindings::AtlasManager{};
        auto gui_atlas_id = bindings::Atlases{}.GUI.is_valid() ? bindings::Atlases{}.GUI.get() : maps::Identifier{};
        if (platform::jni_context::clear_exception() || !atlas_mgr || !gui_atlas_id) return false;

        auto atlas = atlas_mgr.getAtlas.call(gui_atlas_id);
        auto sprite_id = bindings::HudEffectIcon{}.spriteId.is_valid() ? bindings::HudEffectIcon{}.spriteId.call(entry) : maps::Identifier{};
        if (platform::jni_context::clear_exception() || !atlas || !sprite_id) return false;

        sprite = atlas.getSprite.call(sprite_id);
        if (platform::jni_context::clear_exception() || !sprite) return false;

        const maps::Texture atlas_tex(atlas.object_instance, false);
        const jint gl_id = atlas_tex.getGlId.call();
        if (platform::jni_context::clear_exception() || gl_id <= 0) return false;
        atlas_gl = static_cast<GLuint>(gl_id);
#else
        auto client_sprites = bindings::ClientEffectSprites(context.instance.object_instance, false);
        auto mgr = client_sprites.getStatusEffectSpriteManager.is_valid()
            ? client_sprites.getStatusEffectSpriteManager.call() : bindings::EffectSpriteManager{};
        if (platform::jni_context::clear_exception() || !mgr) return false;

        sprite = mgr.getSprite.call(entry);
        if (platform::jni_context::clear_exception() || !sprite) return false;

        auto atlas_id = sprite.atlasId.call();
        auto tex_mgr = context.instance.getTextureManager.call();
        auto tex = (atlas_id && tex_mgr) ? tex_mgr.getTexture.call(atlas_id) : maps::Texture{};
        if (platform::jni_context::clear_exception() || !tex) return false;

        const jint gl_id = tex.getGlId.call();
        if (platform::jni_context::clear_exception() || gl_id <= 0) return false;
        atlas_gl = static_cast<GLuint>(gl_id);
#endif

        const float u0 = sprite.minU.call();
        const float u1 = sprite.maxU.call();
        const float v0 = sprite.minV.call();
        const float v1 = sprite.maxV.call();
        if (platform::jni_context::clear_exception()) return false;
        if (!std::isfinite(u0) || !std::isfinite(u1) || !std::isfinite(v0) || !std::isfinite(v1)) return false;

        ensure_nearest_filter(atlas_gl);
        out_tex = static_cast<std::uintptr_t>(atlas_gl);
        out_uv0 = ImVec2(u0, v0);
        out_uv1 = ImVec2(u1, v1);
        return true;
    }

    std::vector<potion_row> read_active_potions(const services::game::client_context& context)
    {
        std::vector<potion_row> rows;
        if (!context.player) return rows;

        bindings::LivingEffects living(context.player.object_instance, false);
        if (!living.getStatusEffects.is_valid()) return rows;
        maps::Collection collection = living.getStatusEffects.call();
        if (platform::jni_context::clear_exception() || !collection) return rows;

        maps::Iterator it = maps::Iterable(collection.object_instance, false).iterator.call();
        if (platform::jni_context::clear_exception() || !it) return rows;

        int guard = 0;
        while (it.hasNext.call() == JNI_TRUE && guard++ < 32)
        {
            jni::frame loop_frame{ 48 };
            maps::Object obj = it.next.call();
            if (platform::jni_context::clear_exception() || !obj) continue;

            bindings::EffectInstance inst(obj.object_instance, false);
            auto entry = inst.getEffectType.call();
            const jint duration = inst.getDuration.call();
            const jint amplifier = inst.getAmplifier.call();
            if (platform::jni_context::clear_exception() || !entry) continue;

            auto raw_type = entry.value.call();
            if (platform::jni_context::clear_exception() || !raw_type) continue;
            bindings::EffectType type(raw_type.object_instance, false);

            maps::Text name_text = type.getName.call();
            maps::String name_str = name_text ? name_text.getString.call() : maps::String{};
            const jint rgb = type.getColor.call();
            if (platform::jni_context::clear_exception() || !name_str) continue;

            potion_row row{};
            const std::string base_name = name_str.to_string();
            row.name = base_name;
            const std::string numeral = roman_numeral(amplifier);
            if (!numeral.empty())
            {
                row.name.push_back(' ');
                row.name.append(numeral);
            }
            row.duration_ticks = duration;
            row.duration_text = format_duration(duration);
            row.amplifier = amplifier;
            row.effect_color = IM_COL32((rgb >> 16) & 0xFF, (rgb >> 8) & 0xFF, rgb & 0xFF, 255);
            if (const auto it_sp = s_effect_sprite_cache.find(base_name); it_sp != s_effect_sprite_cache.end())
            {
                row.texture = it_sp->second.texture;
                row.uv0 = it_sp->second.uv0;
                row.uv1 = it_sp->second.uv1;
            }
            else if (resolve_effect_sprite(context, entry, row.texture, row.uv0, row.uv1))
            {
                if (s_effect_sprite_cache.size() > 64) s_effect_sprite_cache.clear();
                s_effect_sprite_cache.emplace(base_name, cached_effect_sprite{ row.texture, row.uv0, row.uv1 });
            }
            rows.push_back(std::move(row));
        }
        platform::jni_context::clear_exception();

        std::sort(rows.begin(), rows.end(), [](const potion_row& a, const potion_row& b) {
            return a.name < b.name;
        });
        return rows;
    }

    std::vector<potion_row> preview_potions()
    {
        return {
            { "Speed II", "2:45", 3300, 1, IM_COL32(124, 175, 198, 255) },
            { "Strength II", "1:18", 1560, 1, IM_COL32(255, 199, 0, 255) },
            { "Fire Resistance", "5:30", 6600, 0, IM_COL32(255, 153, 0, 255) }
        };
    }
    struct card_metrics
    {
        float scale = 1.f;
        float pad_x = 12.f, pad_y = 10.f;
        float header_font = 14.f, row_font = 12.5f, time_font = 12.f;
        float header_h = 26.f, icon_sz = 18.f, row_h = 24.f, row_gap = 4.f;
        float box_w = 178.f, box_h = 120.f;
    };

    card_metrics measure_card(const std::vector<potion_row>& rows, float raw_scale, ImFont* regular, ImFont* bold)
    {
        card_metrics m{};
        m.scale = std::clamp(raw_scale, 0.50f, 2.0f);
        m.pad_x = 12.f * m.scale;
        m.pad_y = 10.f * m.scale;
        m.header_font = 14.0f * m.scale;
        m.row_font = 12.5f * m.scale;
        m.time_font = 12.0f * m.scale;
        m.header_h = 26.f * m.scale;
        m.icon_sz = 18.f * m.scale;
        m.row_h = 24.f * m.scale;
        m.row_gap = 4.f * m.scale;
        const float min_width = 178.f * m.scale;

        float content_w = min_width - m.pad_x * 2.f;
        if (regular && bold)
        {
            for (const auto& row : rows)
            {
                const float nw = regular->CalcTextSizeA(m.row_font, FLT_MAX, 0.f, row.name.c_str()).x;
                const float tw = bold->CalcTextSizeA(m.time_font, FLT_MAX, 0.f, row.duration_text.c_str()).x;
                const float needed = m.icon_sz + 8.f * m.scale + nw + 16.f * m.scale + tw;
                content_w = std::max(content_w, needed);
            }
        }

        m.box_w = std::round(content_w + m.pad_x * 2.f);
        const float body_h = rows.empty()
            ? (22.f * m.scale)
            : (rows.size() * m.row_h + (rows.size() - 1) * m.row_gap);
        m.box_h = std::round(m.pad_y + m.header_h + 7.f * m.scale + body_h + m.pad_y);
        return m;
    }

    std::vector<potion_row> collect_rows(bool preview_fallback)
    {
        static std::vector<potion_row> s_cached_rows;
        static double s_next_refresh_at = -1.0;

        const double now = ImGui::GetTime();
        if (s_next_refresh_at < 0.0 || now < s_next_refresh_at - 1.0 || now >= s_next_refresh_at)
        {
            s_next_refresh_at = now + 0.10; // Status effects tick at 20 Hz; 10 Hz keeps display crisp with ~95% less JNI traffic.
            s_cached_rows.clear();
            if (platform::jni_context::bind_current_thread())
            {
                jni::frame frame{ 96 };
                services::game::client_context context;
                if (services::game::capture_client_context(context, true, false))
                    s_cached_rows = read_active_potions(context);
            }
        }
        if (s_cached_rows.empty() && preview_fallback)
            return preview_potions();
        return s_cached_rows;
    }

    void draw_potion_card(ImDrawList* draw, float x, float y,
        const std::vector<potion_row>& rows, const module_settings::potion_hud& cfg)
    {
        ImFont* regular = gui::ui_font ? gui::ui_font : ImGui::GetFont();
        ImFont* bold = gui::ui_bold_font ? gui::ui_bold_font : regular;
        if (!draw || !regular || !bold) return;

        const card_metrics m = measure_card(rows, cfg.scale, regular, bold);
        const float scale = m.scale;
        const ImVec2 bmin(std::round(x), std::round(y));
        const ImVec2 bmax(bmin.x + m.box_w, bmin.y + m.box_h);
        const float rounding = 8.f * scale;
        const ImU32 theme_top = gui::get_dynamic_color(0);
        const ImVec4 theme_vec = gui::get_dynamic_color(0).Value;

        gui::surface_style::hud::draw_glass_panel(draw, bmin, bmax, rounding, cfg.opacity, theme_vec, scale, true, false);

        // Header: Flask Logo + "Potions" + active count pill
        const float header_cy = bmin.y + m.pad_y + m.header_h * 0.5f;
        const float logo_r = 8.0f * scale;
        draw_flask_logo(draw, ImVec2(bmin.x + m.pad_x + logo_r, header_cy), logo_r, theme_top, IM_COL32(235, 240, 250, 235));

        const ImVec2 title_sz = bold->CalcTextSizeA(m.header_font, FLT_MAX, 0.f, "Potions");
        draw->AddText(bold, m.header_font,
            ImVec2(bmin.x + m.pad_x + logo_r * 2.f + 7.f * scale, header_cy - title_sz.y * 0.5f),
            IM_COL32(246, 247, 252, 255), "Potions");

        if (!rows.empty())
        {
            char count_buf[12]{};
            std::snprintf(count_buf, sizeof(count_buf), "%zu", rows.size());
            const ImVec2 csz = bold->CalcTextSizeA(m.time_font * 0.92f, FLT_MAX, 0.f, count_buf);
            const float pill_w = std::max(csz.x + 10.f * scale, 18.f * scale);
            const float pill_h = 16.f * scale;
            const ImVec2 pmin(bmax.x - m.pad_x - pill_w, header_cy - pill_h * 0.5f);
            const ImVec2 pmax(bmax.x - m.pad_x, header_cy + pill_h * 0.5f);
            const ImVec4 ac = gui::get_dynamic_color(0).Value;
            draw->AddRectFilled(pmin, pmax, ImGui::ColorConvertFloat4ToU32(ImVec4(ac.x, ac.y, ac.z, 0.20f)), 5.f * scale);
            draw->AddText(bold, m.time_font * 0.92f,
                ImVec2(pmin.x + (pill_w - csz.x) * 0.5f, pmin.y + (pill_h - csz.y) * 0.5f),
                theme_top, count_buf);
        }

        // Divider line
        const float div_y = bmin.y + m.pad_y + m.header_h + 3.f * scale;
        draw->AddLine(ImVec2(bmin.x + m.pad_x, div_y), ImVec2(bmax.x - m.pad_x, div_y), IM_COL32(255, 255, 255, 18), 1.0f);

        // Body rows
        float row_y = div_y + 5.f * scale;
        if (rows.empty())
        {
            const char* empty_msg = "No active potions";
            const ImVec2 esz = regular->CalcTextSizeA(m.row_font * 0.92f, FLT_MAX, 0.f, empty_msg);
            draw->AddText(regular, m.row_font * 0.92f,
                ImVec2(bmin.x + (m.box_w - esz.x) * 0.5f, row_y + (20.f * scale - esz.y) * 0.5f),
                IM_COL32(150, 155, 170, 200), empty_msg);
            return;
        }

        for (std::size_t i = 0; i < rows.size(); ++i)
        {
            const auto& row = rows[i];
            const float cy = row_y + m.row_h * 0.5f;
            const ImVec2 icon_min(bmin.x + m.pad_x, std::round(cy - m.icon_sz * 0.5f));
            const ImVec2 icon_max(icon_min.x + m.icon_sz, icon_min.y + m.icon_sz);

            if (row.texture)
            {
                draw->AddImage(reinterpret_cast<ImTextureID>(row.texture),
                    icon_min, icon_max, row.uv0, row.uv1, IM_COL32_WHITE);
            }
            else
            {
                draw_flask_logo(draw, ImVec2(icon_min.x + m.icon_sz * 0.5f, cy),
                    m.icon_sz * 0.44f, row.effect_color, IM_COL32(220, 226, 238, 210));
            }

            const ImVec2 nsz = regular->CalcTextSizeA(m.row_font, FLT_MAX, 0.f, row.name.c_str());
            const ImVec2 tsz = bold->CalcTextSizeA(m.time_font, FLT_MAX, 0.f, row.duration_text.c_str());
            const ImU32 name_col = cfg.color_by_effect ? row.effect_color : IM_COL32(240, 242, 248, 255);
            const bool low_time = row.duration_ticks >= 0 && row.duration_ticks < 200;
            const ImU32 time_col = low_time
                ? IM_COL32(255, 92, 92, 255)
                : IM_COL32(192, 198, 214, 240);

            const float name_x = icon_max.x + 8.f * scale;
            const float time_x = bmax.x - m.pad_x - tsz.x;
            const ImVec4 name_clip(name_x, row_y, std::max(name_x + 4.f, time_x - 8.f * scale), row_y + m.row_h);
            draw->AddText(regular, m.row_font, ImVec2(name_x, cy - nsz.y * 0.5f), name_col,
                row.name.c_str(), nullptr, 0.f, &name_clip);
            draw->AddText(bold, m.time_font, ImVec2(time_x, cy - tsz.y * 0.5f), time_col, row.duration_text.c_str());

            row_y += m.row_h + m.row_gap;
        }
    }
}

struct modules::potion_hud::runtime
{
};

modules::potion_hud::potion_hud() : module("potion hud", "Visual", "potion_hud"), state_(std::make_unique<runtime>()) {}
modules::potion_hud::~potion_hud() = default;

modules::potion_hud::bounds modules::potion_hud::get_bounds(float display_width, float display_height) const
{
    const auto cfg = settings_.read();
    ImFont* regular = gui::ui_font ? gui::ui_font : ImGui::GetFont();
    ImFont* bold = gui::ui_bold_font ? gui::ui_bold_font : regular;
    const auto rows = collect_rows(true);
    const card_metrics m = measure_card(rows, cfg.scale, regular, bold);
    const float x = std::clamp(cfg.pos_x, 0.f, std::max(0.f, display_width - m.box_w));
    const float y = std::clamp(cfg.pos_y, 0.f, std::max(0.f, display_height - m.box_h));
    return { x, y, m.box_w, m.box_h };
}

void modules::potion_hud::set_placement(float x, float y, float scale)
{
    settings_.update([x, y, scale](auto& candidate) {
        candidate.pos_x = std::clamp(std::round(x), 0.f, 3840.f);
        candidate.pos_y = std::clamp(std::round(y), 0.f, 2160.f);
        candidate.scale = std::clamp(scale, 0.50f, 2.0f);
        return true;
    });
}

void modules::potion_hud::render_hud_preview(ImDrawList* draw, float x, float y)
{
    if (!draw) return;
    const auto cfg = settings_.read();
    const auto rows = collect_rows(true);
    draw_potion_card(draw, x, y, rows, cfg);
}

void modules::potion_hud::render_overlay()
{
    if (gui::hud_editor_active) return;
    if (!enabled || gui::loader_visible || gui::should_unload) return;
    if (gui::draw) return;

    const auto cfg = settings_.read();
    const auto rows = collect_rows(false);
    if (rows.empty() && !cfg.show_when_empty)
        return;

    const ImVec2 display = ImGui::GetIO().DisplaySize;
    if (display.x < 1.f || display.y < 1.f) return;

    ImFont* regular = gui::ui_font ? gui::ui_font : ImGui::GetFont();
    ImFont* bold = gui::ui_bold_font ? gui::ui_bold_font : regular;
    const card_metrics m = measure_card(rows, cfg.scale, regular, bold);
    const float x = std::clamp(cfg.pos_x, 0.f, std::max(0.f, display.x - m.box_w));
    const float y = std::clamp(cfg.pos_y, 0.f, std::max(0.f, display.y - m.box_h));
    const ImVec2 origin = ImGui::GetMainViewport()->Pos;
    draw_potion_card(ImGui::GetBackgroundDrawList(), origin.x + x, origin.y + y, rows, cfg);
}

void modules::potion_hud::render_options()
{
    gui::settings::render(settings_, module_settings::potion_hud::schema());
}
