#ifndef NOMINMAX
#define NOMINMAX
#endif
#include "target_hud.hpp"
#include "visual_effects_logic.hpp"
#include "../../services/game/name_protect.hpp"
#include "../../gui/gui.hpp"
#include "../../gui/surface_style.hpp"
#include "../../gui/ui_state.hpp"
#include "../../platform/jni/jni_context.hpp"
#include "../../platform/adapter/item_model.hpp"
#include "../../services/game/overlay_context.hpp"
#include "../../services/game/anti_bot_service.hpp"
#include "../../ui/hud_editor_layout.hpp"
#include "../../ui/settings_renderer.hpp"
#include <Windows.h>
#include <GL/gl.h>
#include <algorithm>
#include <array>
#include <cfloat>
#include <cmath>
#include <cstdio>
#include <bit>
#include <glm/glm.hpp>
#include <glm/gtc/matrix_transform.hpp>

namespace
{
    using clock_type = std::chrono::steady_clock;
    constexpr float card_width = 232.f, card_height = 94.f;

    struct icon_quad
    {
        std::array<ImVec2, 4> position{}, uv{};
        std::uintptr_t texture = 0;
        ImU32 tint = IM_COL32_WHITE;
        float depth = 0.f;
    };

    struct equipment
    {
        bool known = false, present = false, enchanted = false;
        int damage = 0, maximum = 0;
        std::string name, key;
        std::vector<icon_quad> icon;
    };
    struct target_info
    {
        bool valid = false;
        int id = -1;
        std::string name, uuid;
        float health = 0.f, maximum_health = 20.f, distance = 0.f, local_health = 20.f;
        std::uintptr_t skin = 0; // Borrowed from Minecraft's texture manager.
        std::array<equipment, 4> armor{};
        equipment hand;
    };

    std::string read_text(const maps::Text& text)
    {
        if (platform::jni_context::clear_exception() || !text) return {};
        maps::String value = text.getString.call();
        if (platform::jni_context::clear_exception() || !value) return {};
        std::string result = value.to_string();
        if (platform::jni_context::clear_exception()) return {};
        for (char& character : result)
            if (character == '\r' || character == '\n' || character == '\t') character = ' ';
        return result;
    }

    std::vector<icon_quad> read_item_icon(const maps::ItemStack& stack,
        const services::game::client_context& context, const maps::PlayerEntity& player, const std::string& key)
    {
        const auto source = platform::adapter::read_item_model(context.instance,
            maps::World(context.world.object_instance, false), maps::LivingEntity(player.object_instance, false), stack, key);
        std::vector<icon_quad> result;
        for (const auto& data : source)
        {
            const glm::vec3 rotation(data.rotation[0], data.rotation[1], data.rotation[2]);
            const glm::vec3 translation(data.translation[0], data.translation[1], data.translation[2]);
            const glm::vec3 scaling(data.scale[0], data.scale[1], data.scale[2]);
            glm::mat4 transform = glm::translate(glm::mat4(1.f), translation);
            transform = glm::rotate(transform, glm::radians(rotation.x), glm::vec3(1, 0, 0));
            transform = glm::rotate(transform, glm::radians(rotation.y), glm::vec3(0, 1, 0));
            transform = glm::rotate(transform, glm::radians(rotation.z), glm::vec3(0, 0, 1));
            transform = glm::scale(transform, scaling);
            icon_quad quad;
            std::array<glm::vec3, 4> vertex{};
            bool valid = true;
            for (int point = 0; point < 4; ++point)
            {
                vertex[point] = glm::vec3(transform * glm::vec4(data.position[point][0] - .5f,
                    data.position[point][1] - .5f, data.position[point][2] - .5f, 1.f));
                quad.position[point] = {.5f + vertex[point].x, .5f - vertex[point].y};
                quad.uv[point] = {data.uv[point][0], data.uv[point][1]};
                quad.depth += vertex[point].z * .25f;
                valid &= std::isfinite(quad.position[point].x) && std::isfinite(quad.position[point].y)
                    && std::isfinite(vertex[point].z) && std::isfinite(quad.uv[point].x) && std::isfinite(quad.uv[point].y)
                    && std::abs(quad.position[point].x) < 8.f && std::abs(quad.position[point].y) < 8.f;
            }
            if (!valid) continue;
            const glm::vec3 normal = glm::cross(vertex[1] - vertex[0], vertex[2] - vertex[0]);
            if (normal.z <= .000001f) continue;
            quad.texture = data.texture;
            const float light = data.side_lit ? .65f + .35f * std::clamp(glm::dot(glm::normalize(normal),
                glm::normalize(glm::vec3(-.2f, 1.f, .7f))), 0.f, 1.f) : 1.f;
            quad.tint = IM_COL32(static_cast<int>(((data.tint >> 16) & 255) * light),
                static_cast<int>(((data.tint >> 8) & 255) * light), static_cast<int>((data.tint & 255) * light), 255);
            result.push_back(quad);
        }
        std::stable_sort(result.begin(), result.end(), [](const auto& a, const auto& b) { return a.depth < b.depth; });
        return result;
    }

    equipment read_equipment(const maps::ItemStack& stack, const services::game::client_context& context,
        const maps::PlayerEntity& player)
    {
        equipment result;
        if (platform::jni_context::clear_exception() || !stack) return result;
        const bool empty = stack.isEmpty.call() == JNI_TRUE;
        if (platform::jni_context::clear_exception()) return result;
        if (empty) { result.known = true; return result; }
        result.name = read_text(stack.getName.call());
        maps::Item item = stack.item.get();
        if (platform::jni_context::clear_exception() || !item) return {};
        maps::String key = item.getTranslationKey.call();
        if (platform::jni_context::clear_exception() || !key) return {};
        result.key = key.to_string();
        if (platform::jni_context::clear_exception()) return {};
        result.known = result.present = true;
        if (stack.getMaxDamage.is_valid() && stack.getDamage.is_valid())
        {
            const int maximum = stack.getMaxDamage.call();
            if (platform::jni_context::clear_exception()) return result;
            const int damage = stack.getDamage.call();
            if (!platform::jni_context::clear_exception() && maximum > 0)
            {
                result.maximum = maximum;
                result.damage = std::clamp(damage, 0, maximum);
            }
        }
        if (stack.hasEnchantments.is_valid())
        {
            const bool enchanted = stack.hasEnchantments.call() == JNI_TRUE;
            result.enchanted = !platform::jni_context::clear_exception() && enchanted;
        }
        result.icon = read_item_icon(stack, context, player, result.key);
        return result;
    }

    std::uintptr_t skin_texture(const maps::MinecraftClient& client, const maps::PlayerEntity& player)
    {
        const bool client_player = player.is_instance_of<maps::AbstractClientPlayerEntity>();
        if (platform::jni_context::clear_exception() || !client_player) return 0;
        maps::AbstractClientPlayerEntity visible(player.object_instance, false);
        maps::SkinTextures skin = visible.getSkinTextures.call();
        if (platform::jni_context::clear_exception() || !skin) return 0;
        maps::Identifier id = skin.texture.call();
        if (platform::jni_context::clear_exception() || !id) return 0;
        maps::TextureManager manager = client.getTextureManager.call();
        if (platform::jni_context::clear_exception() || !manager) return 0;
        maps::Texture texture = manager.getTexture.call(id);
        if (platform::jni_context::clear_exception() || !texture) return 0;
        const int value = texture.getGlId.call();
        if (platform::jni_context::clear_exception() || value <= 0) return 0;
        static std::unordered_set<GLuint> nearest_skins;
        const GLuint gl_id = static_cast<GLuint>(value);
        if (!nearest_skins.contains(gl_id))
        {
            if (nearest_skins.size() > 128) nearest_skins.clear();
            GLint previous_binding = 0;
            glGetIntegerv(GL_TEXTURE_BINDING_2D, &previous_binding);
            glBindTexture(GL_TEXTURE_2D, gl_id);
            glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_NEAREST);
            glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_NEAREST);
            glBindTexture(GL_TEXTURE_2D, static_cast<GLuint>(previous_binding));
            nearest_skins.insert(gl_id);
        }
        return static_cast<std::uintptr_t>(value);
    }

    std::string player_uuid(const maps::PlayerEntity& player)
    {
        maps::GameProfile profile = player.getGameProfile.call();
        if (platform::jni_context::clear_exception() || !profile) return {};
        maps::UUID uuid = profile.getId.call();
        if (platform::jni_context::clear_exception() || !uuid) return {};
        maps::String value = uuid.toString.call();
        if (platform::jni_context::clear_exception() || !value) return {};
        std::string result = value.to_string();
        return platform::jni_context::clear_exception() ? std::string{} : result;
    }

    ImU32 color(ImVec4 value, float opacity = 1.f)
    {
        value.w *= opacity;
        return ImGui::ColorConvertFloat4ToU32(value);
    }
    struct card_opacity
    {
        ImDrawList* draw;
        int first;
        float opacity;
        ~card_opacity()
        {
            if (opacity >= 1.f) return;
            for (int i=first;i<draw->VtxBuffer.Size;++i) {
                auto& c=draw->VtxBuffer[i].col;
                const auto alpha=static_cast<ImU32>(((c&IM_COL32_A_MASK)>>IM_COL32_A_SHIFT)*opacity);
                c=(c&~IM_COL32_A_MASK)|(alpha<<IM_COL32_A_SHIFT);
            }
        }
    };
}

struct modules::target_hud::runtime
{
    services::game::overlay_session session;
    target_info target;
    clock_type::time_point last_seen{};
    clock_type::time_point equipment_update{};
    unsigned generation = 0;
    float health_ratio = 0.f;
    float damage_ratio = 0.f, health_tint = 0.f, previous_health = 0.f;
    double damage_until = 0.;
    double revealed_at = 0.;
    bool preview = false;
};

modules::target_hud::target_hud()
    : module("target hud", "Visual", "target_hud"), runtime_(std::make_unique<runtime>()) {}
modules::target_hud::~target_hud() = default;

void modules::target_hud::on_enable(::cache&) { reset_generation_.fetch_add(1, std::memory_order_release); }
void modules::target_hud::on_disable(::cache&) { reset_generation_.fetch_add(1, std::memory_order_release); }

void modules::target_hud::refresh(bool preview)
{
    auto& state = *runtime_;
    const unsigned generation = reset_generation_.load(std::memory_order_acquire);
    if (state.generation != generation || state.preview != preview)
    {
        state.target = {};
        state.health_ratio = 0.f;
        state.damage_ratio = state.health_tint = state.previous_health = 0.f;
        state.damage_until = 0.;
        state.last_seen = {};
        state.generation = generation;
        state.preview = preview;
    }
    if (!platform::jni_context::bind_current_thread()) { state.target = {}; return; }
    if (!enabled && !preview) { state.target = {}; state.session.reset(); return; }
    struct cleanup { ~cleanup() { platform::jni_context::clear_exception(); } } clear;
    jni::frame frame{192};
    try
    {
        services::game::client_context context;
        if (!services::game::capture_client_context(context, true, false))
        {
            state.target = {};
            state.session.reset();
            return;
        }
        if (state.session.observe({context.world, context.player}))
        {
            state.target = {};
            state.last_seen = {};
        }
        if (!preview && (gui::draw || gui::loader_visible || gui::should_unload || context.screen))
        { state.target = {}; return; }
        const HWND window = gui::get_window();
        if (!preview && (!window || GetForegroundWindow() != window)) { state.target = {}; return; }
        const bool local_alive = context.player.isAlive.call() == JNI_TRUE;
        if (platform::jni_context::clear_exception() || (!local_alive && !preview)) { state.target = {}; return; }

        const auto now = clock_type::now();
        maps::Entity candidate;
        bool aimed = false;
        if (preview)
            candidate = maps::Entity(context.player.object_instance, false);
        else
        {
            maps::HitResult hit = context.instance.crosshairTarget.get();
            if (platform::jni_context::clear_exception()) { state.target = {}; return; }
            if (hit && hit.is_instance_of<maps::EntityHitResult>())
            {
                maps::EntityHitResult entity_hit(hit.object_instance, false);
                candidate = entity_hit.entity.get();
                if (platform::jni_context::clear_exception()) { state.target = {}; return; }
                aimed = candidate && candidate.is_instance_of<maps::PlayerEntity>() && !candidate.is_same_object(context.player);
                if (platform::jni_context::clear_exception()) { state.target = {}; return; }
            }
            if (!aimed)
            {
                const float keep = settings_.read().keep_seconds;
                if (!state.target.valid || std::chrono::duration<float>(now - state.last_seen).count() > keep)
                { state.target = {}; return; }
                candidate = context.world.getEntityById.call(state.target.id);
            }
        }
        if (platform::jni_context::clear_exception() || !candidate || !candidate.is_instance_of<maps::PlayerEntity>())
        { state.target = {}; return; }
        maps::PlayerEntity player(candidate.object_instance, false);
        const bool alive = player.isAlive.call() == JNI_TRUE;
        if (platform::jni_context::clear_exception()) { state.target = {}; return; }
        const bool spectator = player.isSpectator.call() == JNI_TRUE;
        if (platform::jni_context::clear_exception() || (!preview && (!alive || spectator || services::anti_bot::is_bot(candidate))))
        { state.target = {}; return; }

        target_info next;
        next.id = player.getId.call();
        if (platform::jni_context::clear_exception()) { state.target = {}; return; }
        next.uuid = player_uuid(player);
        maps::String name = player.getEntityName.call();
        if (platform::jni_context::clear_exception() || !name || next.uuid.empty()) { state.target = {}; return; }
        next.name = name.to_string();
        if (platform::jni_context::clear_exception()) { state.target = {}; return; }
        next.health = player.getHealth.call();
        if (platform::jni_context::clear_exception()) { state.target = {}; return; }
        next.maximum_health = player.getMaxHealth.call();
        if (platform::jni_context::clear_exception()) { state.target = {}; return; }
        next.distance = preview ? 0.f : context.player.distanceTo.call(candidate);
        if (platform::jni_context::clear_exception() || next.name.empty() || !std::isfinite(next.health) ||
            !std::isfinite(next.maximum_health) || next.maximum_health <= 0.f ||
            !std::isfinite(next.distance) || next.distance < 0.f || (!preview && next.distance > 64.f))
        { state.target = {}; return; }
        if (!preview && !aimed && next.uuid != state.target.uuid) { state.target = {}; return; }
        next.health = std::clamp(next.health, 0.f, next.maximum_health);
        const float self_hp = context.player.getHealth.call();
        if (!platform::jni_context::clear_exception() && std::isfinite(self_hp))
            next.local_health = std::clamp(self_hp, 0.f, 40.f);
        else
            next.local_health = next.health;
        next.skin = skin_texture(context.instance, player);
        const bool same_target = state.target.valid && state.target.uuid == next.uuid;
        if (same_target && now < state.equipment_update)
        {
            next.armor = state.target.armor;
            next.hand = state.target.hand;
        }
        else
        {
            maps::PlayerInventory inventory = player.getInventory.call();
            if (platform::jni_context::clear_exception()) { state.target = {}; return; }
            if (inventory)
                for (int index = 0; index < 4; ++index)
                {
                    jni::frame slot_frame{32};
                    next.armor[index] = read_equipment(inventory.armor_stack(3 - index), context, player);
                }
            next.hand = read_equipment(player.getMainHandStack.call(), context, player);
            state.equipment_update = now + std::chrono::milliseconds(50);
        }
        if (platform::jni_context::clear_exception()) { state.target = {}; return; }
        if (!same_target)
        {
            state.revealed_at = ImGui::GetTime();
            state.health_ratio = next.health / next.maximum_health;
            state.damage_ratio = state.health_tint = state.previous_health = state.health_ratio;
            state.damage_until = 0.;
        }
        if (generation != reset_generation_.load(std::memory_order_acquire)) { state.target = {}; return; }
        next.valid = true;
        if (aimed) state.last_seen = now;
        state.target = std::move(next);
    }
    catch (...) { state.target = {}; }
}

modules::target_hud::bounds modules::target_hud::get_bounds(float display_width, float display_height) const
{
    const auto settings = settings_.read();
    const float width = card_width * settings.scale, height = card_height * settings.scale;
    const auto position = gui::hud_editor_layout::clamp({settings.position_x, settings.position_y},
        {width, height}, {display_width, display_height});
    return {position.x, position.y, width, height};
}

void modules::target_hud::set_placement(float x, float y, float scale)
{
    settings_.update([&](auto& value) {
        value.position_x = x; value.position_y = y; value.scale = scale;
        return modules::settings::normalize(value, module_settings::target_hud::schema());
    });
}

void modules::target_hud::draw_card(ImDrawList* draw, float x, float y, bool preview)
{
    if (!draw) return;
    const auto settings = settings_.read();
    const auto& target = runtime_->target;
    if (!target.valid && !preview) return;
    const bool reduced = gui::ui_state::get_preferences().reduce_motion;
    const float reveal=preview || reduced ? 1.f : static_cast<float>(
        visual_effects_logic::ease_out((ImGui::GetTime()-runtime_->revealed_at)/.22));
    const card_opacity fade{draw,draw->VtxBuffer.Size,reveal};
    const float scale = settings.scale*(.97f+.03f*reveal);
    x+=(settings.scale-scale)*card_width*.5f;
    y+=(settings.scale-scale)*card_height*.5f;
    const auto point = [&](float px, float py) { return ImVec2(x + px * scale, y + py * scale); };
    const ImVec4 accent = gui::get_dynamic_color().Value;
    ImFont* font = gui::ui_font ? gui::ui_font : ImGui::GetFont();
    ImFont* bold = gui::ui_bold_font ? gui::ui_bold_font : font;
    const ImU32 primary = IM_COL32(240, 242, 249, 255), muted = IM_COL32(155, 161, 177, 255);
    auto text = [&](float px, float py, float size, float width, ImU32 tint, const char* value, bool strong = false) {
        ImFont* face = strong ? bold : font;
        const float pixels = size * scale;
        std::string fitted = value ? value : "";
        if (face->CalcTextSizeA(pixels, FLT_MAX, 0.f, fitted.c_str()).x > width * scale)
        {
            const float dots = face->CalcTextSizeA(pixels, FLT_MAX, 0.f, "...").x;
            const char* end = fitted.c_str();
            face->CalcTextSizeA(pixels, std::max(1.f, width * scale - dots), 0.f, fitted.c_str(), nullptr, &end);
            fitted.resize(static_cast<std::size_t>(end - fitted.c_str()));
            fitted += "...";
        }
        const ImVec2 position = point(px, py);
        const ImVec4 clip(position.x, position.y, position.x + width * scale, position.y + pixels + 3.f * scale);
        draw->AddText(face, pixels, position, tint, fitted.c_str(), nullptr, 0.f, &clip);
    };
    gui::surface_style::hud::draw_glass_panel(draw, point(0.f, 0.f), point(card_width, card_height),
        8.f * scale, settings.background_opacity, accent, scale, true, settings.glow);

    const float ratio = target.valid ? target.health / target.maximum_health : 0.f;
    const float dt = ImGui::GetIO().DeltaTime;
    const double now = ImGui::GetTime();
    if (ratio < runtime_->previous_health - .002f) runtime_->damage_until = now + .20;
    runtime_->previous_health = ratio;
    runtime_->health_ratio += (ratio - runtime_->health_ratio) * (reduced ? 1.f : visual_effects_logic::response(dt, 14.));
    runtime_->health_tint += (ratio - runtime_->health_tint) * (reduced ? 1.f : visual_effects_logic::response(dt, 9.));
    if (reduced) runtime_->damage_ratio = ratio;
    else if (now >= runtime_->damage_until)
        runtime_->damage_ratio += (ratio - runtime_->damage_ratio) * visual_effects_logic::response(dt, 4.5);
    runtime_->damage_ratio = std::max(runtime_->damage_ratio, runtime_->health_ratio);

    const bool hurt_flash = runtime_->damage_ratio > runtime_->health_ratio + 0.015f;
    draw->AddRectFilled(point(10.f, 11.f), point(56.f, 57.f), IM_COL32(28, 30, 40, 255), 5.f * scale);
    if (target.valid && target.skin)
    {
        // The front face and transparent hat layer both come from this player's skin.
        const ImTextureID texture = reinterpret_cast<ImTextureID>(target.skin);
        draw->AddImageRounded(texture, point(10.f, 11.f), point(56.f, 57.f), ImVec2(8.f / 64.f, 8.f / 64.f), ImVec2(16.f / 64.f, 16.f / 64.f), IM_COL32_WHITE, 5.f * scale);
        draw->AddImageRounded(texture, point(10.f, 11.f), point(56.f, 57.f), ImVec2(40.f / 64.f, 8.f / 64.f), ImVec2(48.f / 64.f, 16.f / 64.f), IM_COL32_WHITE, 5.f * scale);
    }
    else text(26.f, 25.f, 18.f, 20.f, muted, "?");
    draw->AddRect(point(10.f, 11.f), point(56.f, 57.f),
        hurt_flash ? IM_COL32(255, 92, 92, 210) : IM_COL32(255, 255, 255, 34), 5.f * scale, 0, hurt_flash ? 1.5f * scale : 1.0f);

    // Winning / Losing / Draw pill in top-right header
    const char* status_text = "DRAW";
    ImU32 status_bg = IM_COL32(255, 196, 86, 36);
    ImU32 status_fg = IM_COL32(255, 212, 128, 255);
    if (target.valid && !preview)
    {
        const float diff = target.local_health - target.health;
        if (diff > 0.5f) {
            status_text = "WIN";
            status_bg = IM_COL32(62, 220, 138, 38);
            status_fg = IM_COL32(102, 240, 166, 255);
        } else if (diff < -0.5f) {
            status_text = "LOSE";
            status_bg = IM_COL32(255, 86, 98, 42);
            status_fg = IM_COL32(255, 128, 138, 255);
        }
    }
    const float pill_font_px = 9.5f * scale;
    const ImVec2 pill_sz = bold->CalcTextSizeA(pill_font_px, FLT_MAX, 0.f, status_text);
    const float pill_w_unscaled = std::max(34.f, pill_sz.x / scale + 10.f);
    const float pill_x = 222.f - pill_w_unscaled;
    draw->AddRectFilled(point(pill_x, 10.f), point(222.f, 24.f), status_bg, 4.f * scale);
    draw->AddText(bold, pill_font_px,
        ImVec2(point(pill_x, 10.f).x + (pill_w_unscaled * scale - pill_sz.x) * 0.5f,
            point(pill_x, 10.f).y + (14.f * scale - pill_sz.y) * 0.5f),
        status_fg, status_text);

    const auto display_name=services::privacy::display_name(target.name);
    text(65.f, 10.f, 13.f, std::max(40.f, pill_x - 70.f), primary, target.valid ? display_name.c_str() : "Target HUD", true);
    char value[96]{};
    if (target.valid) std::snprintf(value, sizeof(value), "%.1f / %.0f HP", target.health, target.maximum_health);
    else std::snprintf(value, sizeof(value), "-- / -- HP");
    text(65.f, 29.f, 10.f, 101.f, primary, value);
    if (target.valid) std::snprintf(value, sizeof(value), "%.1f m", target.distance);
    else std::snprintf(value, sizeof(value), "-- m");
    const float distance_width = font->CalcTextSizeA(10.f * scale, FLT_MAX, 0.f, value).x / scale;
    text(std::max(170.f, 222.f - distance_width), 29.f, 10.f, 52.f, muted, value);

    draw->AddRectFilled(point(65.f, 45.f), point(222.f, 51.f), IM_COL32(255, 255, 255, 18), 3.f * scale);
    const float blend = static_cast<float>(visual_effects_logic::smoothstep((runtime_->health_tint - .15f) / .45f));
    const ImVec4 health_color(.98f + (accent.x - .98f) * blend,
        .31f + (accent.y - .31f) * blend, .37f + (accent.z - .37f) * blend, 1.f);
    if (runtime_->damage_ratio > runtime_->health_ratio + .002f)
        draw->AddRectFilled(point(65.f, 45.f), point(65.f + 157.f * std::clamp(runtime_->damage_ratio, 0.f, 1.f), 51.f),
            color(ImVec4(1.f, .62f, .36f, .52f)), 3.f * scale);
    if (runtime_->health_ratio > .001f) {
        const int first=draw->VtxBuffer.Size;
        const float width=157.f*std::clamp(runtime_->health_ratio,0.f,1.f);
        draw->AddRectFilled(point(65.f, 45.f), point(65.f + 157.f * std::clamp(runtime_->health_ratio, 0.f, 1.f), 51.f),
            color(health_color), 3.f * scale);
        // Shade the existing rounded geometry; retain its anti-aliased fringe.
        for (int i=first;i<draw->VtxBuffer.Size;++i) {
            auto& v=draw->VtxBuffer[i];
            const float t=std::clamp((v.pos.x-point(65.f,45.f).x)/std::max(1.f,width*scale),0.f,1.f);
            const float light=.18f*t;
            const ImU32 rgb=color({health_color.x+(1.f-health_color.x)*light,
                health_color.y+(1.f-health_color.y)*light,health_color.z+(1.f-health_color.z)*light,1.f});
            v.col=(v.col&IM_COL32_A_MASK)|(rgb&~IM_COL32_A_MASK);
        }
    }

    const std::array<const equipment*, 5> items = {&target.hand, &target.armor[0], &target.armor[1],
        &target.armor[2], &target.armor[3]};
    // One compact row: held item, helmet, chestplate, leggings and boots.
    for (int index = 0; index < static_cast<int>(items.size()); ++index)
    {
        const float left = 64.f + index * 32.f, top = 60.f;
        const auto& item = *items[index];
        draw->AddRectFilled(point(left, top), point(left + 26.f, top + 26.f),
            index == 0 ? color(accent, .09f) : IM_COL32(255, 255, 255, 8), 3.f * scale);
        draw->PushClipRect(point(left, top), point(left + 26.f, top + 26.f), true);
        for (const auto& quad : item.icon)
        {
            const auto vertex = [&](int i) { return point(left + 2.f + quad.position[i].x * 22.f,
                top + 2.f + quad.position[i].y * 22.f); };
            draw->AddImageQuad(reinterpret_cast<ImTextureID>(quad.texture), vertex(0), vertex(1), vertex(2), vertex(3),
                quad.uv[0], quad.uv[1], quad.uv[2], quad.uv[3], quad.tint);
        }
        draw->PopClipRect();
        if (item.icon.empty())
        {
            if (!item.known || item.present) text(left + 9.f, top + 6.f, 10.f, 10.f, muted, "?");
            else draw->AddLine(point(left + 10.f, top + 13.f), point(left + 16.f, top + 13.f),
                IM_COL32(155, 161, 177, 65), scale);
        }
        if (item.maximum > 0)
        {
            const float durability = static_cast<float>(item.maximum - item.damage) / item.maximum;
            draw->AddRectFilled(point(left + 3.f, top + 23.f), point(left + 23.f, top + 25.f), IM_COL32(9, 10, 13, 240));
            if (durability > 0.f) draw->AddRectFilled(point(left + 3.f, top + 23.f),
                point(left + 3.f + 20.f * durability, top + 25.f),
                ImColor::HSV(durability / 3.f, .85f, .95f));
        }
        if (item.enchanted) draw->AddRect(point(left, top), point(left + 26.f, top + 26.f),
            IM_COL32(170, 127, 241, 105), 3.f * scale);
    }
}

void modules::target_hud::render_overlay()
{
    if (gui::hud_editor_active) { if (!enabled) render_cleanup_pending = true; return; }
    refresh(false);
    if (!enabled || gui::draw) return;
    const ImVec2 display = ImGui::GetIO().DisplaySize;
    if (display.x < 1.f || display.y < 1.f) return;
    const auto area = get_bounds(display.x, display.y);
    const ImVec2 origin = ImGui::GetMainViewport()->Pos;
    draw_card(ImGui::GetBackgroundDrawList(), origin.x + area.x, origin.y + area.y, false);
}

void modules::target_hud::render_hud_preview(ImDrawList* draw, float x, float y)
{
    refresh(true);
    draw_card(draw, x, y, true);
}

void modules::target_hud::render_options()
{
    gui::settings::render(settings_, module_settings::target_hud::schema());
}
