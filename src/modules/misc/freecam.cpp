#include "freecam.hpp"
#include "freecam_engine.hpp"
#include "../../gui/gui.hpp"
#include "../../gui/widgets.hpp"
#include "../../platform/jni/jni_context.hpp"
#include "../../services/game/client_context.hpp"
#include "../../services/game/world_bridge.hpp"
#include "../../services/game/overlay_context.hpp"
#include "../../services/game/render_frame_cache.hpp"
#include "../../services/input/input_service.hpp"
#include "../../ui/settings_renderer.hpp"
#include "../ui_redirect.hpp"

#include <array>
#include <chrono>
#include <cmath>
#include <cstdio>
#include <optional>
#include <imgui/imgui.h>

namespace
{
    using steady_clock = std::chrono::steady_clock;

    bool key_held(unsigned vk)
    {
        return services::input::physical_key_down(vk) || ((GetAsyncKeyState(static_cast<int>(vk)) & 0x8000) != 0);
    }

    // Resolve the player's actual Minecraft keybinding (including remapped keys),
    // falling back to the standard VK only if the binding cannot be read.
    bool binding_held(const maps::KeyBinding& binding, unsigned fallback_vk)
    {
        if (binding && binding.boundKey.is_valid())
        {
            auto key = binding.boundKey.get();
            if (key && key.getCode.is_valid() && key.getCategory.is_valid() && !platform::jni_context::clear_exception())
            {
                const int code = key.getCode.call();
                auto type = key.getCategory.call();
                auto symbols = maps::InputKeyType{}.KEYSYM.get();
                auto scans = maps::InputKeyType{}.SCANCODE.get();
                auto mouse = maps::InputKeyType{}.MOUSE.get();
                if (!platform::jni_context::clear_exception() && type && symbols && scans && mouse)
                {
                    if (type.is_same_object(symbols))
                    {
                        if (const auto vk = services::input::windows_key_for_glfw(code))
                        {
                            const bool down = code == 257 ? services::input::physical_scan_down(0x1c)
                                : code == 335 ? services::input::physical_scan_down(0x11c)
                                : key_held(vk);
                            if (!platform::jni_context::clear_exception()) return down;
                        }
                    }
                    else if (type.is_same_object(scans) && code > 0 && code < 512)
                    {
                        const bool down = services::input::physical_scan_down(static_cast<unsigned>(code));
                        if (!platform::jni_context::clear_exception()) return down;
                    }
                    else if (type.is_same_object(mouse) && code >= 0 && code < 5)
                    {
                        constexpr unsigned buttons[]{VK_LBUTTON, VK_RBUTTON, VK_MBUTTON, VK_XBUTTON1, VK_XBUTTON2};
                        const bool down = key_held(buttons[code]);
                        if (!platform::jni_context::clear_exception()) return down;
                    }
                }
            }
            platform::jni_context::clear_exception();
        }
        return key_held(fallback_vk);
    }

    void suppress_player_movement(const maps::KeyBinding (&keys)[6])
    {
        for (const auto& binding : keys)
        {
            if (binding && binding.setPressed.is_valid())
                binding.setPressed.call(JNI_FALSE);
        }
        platform::jni_context::clear_exception();
    }

    BEGIN_KLASS_DEF(LivingCameraView, ONESTEP_MC_NAME("net/minecraft/class_1309"))
        jni::field<jfloat, ONESTEP_MC_NAME("field_6283")> bodyYaw{*this};
        jni::field<jfloat, ONESTEP_MC_NAME("field_6220")> prevBodyYaw{*this};
        jni::field<jfloat, ONESTEP_MC_NAME("field_6241")> headYaw{*this};
        jni::field<jfloat, ONESTEP_MC_NAME("field_6259")> prevHeadYaw{*this};
    END_KLASS_DEF()

    void sync_living_yaw(jobject instance, float yaw)
    {
        if (!instance) return;
        LivingCameraView living(instance, false);
        if (living.headYaw.is_valid()) living.headYaw.set(yaw);
        if (living.prevHeadYaw.is_valid()) living.prevHeadYaw.set(yaw);
        if (living.bodyYaw.is_valid()) living.bodyYaw.set(yaw);
        if (living.prevBodyYaw.is_valid()) living.prevBodyYaw.set(yaw);
        platform::jni_context::clear_exception();
    }

    void sync_camera_entity(maps::ArmorStandEntity& entity, const modules::freecam_logic::camera_pose& pose)
    {
        if (!entity) return;
        // refreshPositionAndAngles (Entity.snapTo) updates pos AND xo/yo/zo + xOld/yOld/zOld
        // atomically; ArmorStandEntity's constructor only calls setPosition, leaving xo/yo/zo
        // at (0,0,0) and causing Camera.update's 20Hz tickDelta lerp to violently shake the view.
        if (entity.refreshPositionAndAngles.is_valid())
            entity.refreshPositionAndAngles.call(pose.pos.x, pose.pos.y, pose.pos.z, pose.yaw, pose.pitch);
        else if (entity.setPosition.is_valid())
            entity.setPosition.call(pose.pos.x, pose.pos.y, pose.pos.z);

        // Keep interpolation endpoints identical to the current render-rate pose so 20Hz
        // tickDelta lerping never pulls the camera backward or jitters between frames.
        if (entity.lastRenderX.is_valid()) entity.lastRenderX.set(pose.pos.x);
        if (entity.lastRenderY.is_valid()) entity.lastRenderY.set(pose.pos.y);
        if (entity.lastRenderZ.is_valid()) entity.lastRenderZ.set(pose.pos.z);
        if (entity.prevYaw.is_valid()) entity.prevYaw.set(pose.yaw);
        if (entity.prevPitch.is_valid()) entity.prevPitch.set(pose.pitch);
        if (entity.yaw.is_valid()) entity.yaw.set(pose.yaw);
        if (entity.pitch.is_valid()) entity.pitch.set(pose.pitch);
        // LivingEntity overrides Entity.getYaw(tickDelta) to read headYaw/prevHeadYaw.
        sync_living_yaw(entity.object_instance, pose.yaw);
        platform::jni_context::clear_exception();
    }

    bool project_world_point(
        const maths::vector3d& world_pt,
        const platform::adapter::CameraData& cam,
        float ox, float oy, float sw, float sh,
        ImVec2& out)
    {
        const double yaw = static_cast<double>(cam.yaw) * modules::freecam_logic::kDegToRad;
        const double pitch = static_cast<double>(cam.pitch) * modules::freecam_logic::kDegToRad;
        const double sy = std::sin(yaw), cy = std::cos(yaw);
        const double sp = std::sin(pitch), cp = std::cos(pitch);
        const double dx = world_pt.x - cam.pos.x;
        const double dy = world_pt.y - cam.pos.y;
        const double dz = world_pt.z - cam.pos.z;
        const double vx = -cy * dx - sy * dz;
        const double vy = -sy * sp * dx + cp * dy + cy * sp * dz;
        const double vz = -sy * cp * dx - sp * dy + cy * cp * dz;
        if (!std::isfinite(vz) || vz <= 0.08) return false;
        const double focal = static_cast<double>(sh) / (2.0 * std::tan(static_cast<double>(cam.fov) * modules::freecam_logic::kDegToRad * 0.5));
        if (!std::isfinite(focal)) return false;
        out.x = ox + static_cast<float>(static_cast<double>(sw) * 0.5 + vx * focal / vz);
        out.y = oy + static_cast<float>(static_cast<double>(sh) * 0.5 - vy * focal / vz);
        return std::isfinite(out.x) && std::isfinite(out.y);
    }

    void draw_freecam_overlays(
        const services::game::client_context& context,
        const module_settings::freecam& cfg,
        const modules::freecam_logic::camera_pose& pose,
        const maths::vector3d& body_pos,
        float body_width,
        float body_height,
        double dist_from_body,
        bool sprinting,
        bool slowing)
    {
        if (!cfg.show_body_box && !cfg.show_body_tracer && !cfg.show_hud) return;
        const auto* viewport = ImGui::GetMainViewport();
        if (!viewport || viewport->Size.x <= 0.0f || viewport->Size.y <= 0.0f) return;

        ImDrawList* draw = ImGui::GetBackgroundDrawList();
        const ImVec4 accent = gui::get_dynamic_color().Value;
        const ImU32 accent_u32 = ImGui::ColorConvertFloat4ToU32({accent.x, accent.y, accent.z, 0.92f});
        const ImU32 accent_soft = ImGui::ColorConvertFloat4ToU32({accent.x, accent.y, accent.z, 0.55f});

        if (cfg.show_body_box || cfg.show_body_tracer)
        {
            const auto& cam_snap = services::game::render_frame_cache::get_camera(context);
            if (cam_snap.valid && std::isfinite(cam_snap.camera.fov) && cam_snap.camera.fov > 1.0f && cam_snap.camera.fov < 179.0f)
            {
                const auto& cam = cam_snap.camera;
                const float sw = viewport->Size.x;
                const float sh = viewport->Size.y;
                const float ox = viewport->Pos.x;
                const float oy = viewport->Pos.y;
                const double half_w = std::clamp(static_cast<double>(body_width) * 0.5, 0.25, 0.6);
                const double h = std::clamp(static_cast<double>(body_height), 0.5, 2.5);

                if (cfg.show_body_box)
                {
                    const std::array<maths::vector3d, 8> corners{{
                        {body_pos.x - half_w, body_pos.y,     body_pos.z - half_w},
                        {body_pos.x + half_w, body_pos.y,     body_pos.z - half_w},
                        {body_pos.x + half_w, body_pos.y,     body_pos.z + half_w},
                        {body_pos.x - half_w, body_pos.y,     body_pos.z + half_w},
                        {body_pos.x - half_w, body_pos.y + h, body_pos.z - half_w},
                        {body_pos.x + half_w, body_pos.y + h, body_pos.z - half_w},
                        {body_pos.x + half_w, body_pos.y + h, body_pos.z + half_w},
                        {body_pos.x - half_w, body_pos.y + h, body_pos.z + half_w},
                    }};
                    std::array<ImVec2, 8> proj{};
                    std::array<bool, 8> ok{};
                    for (std::size_t i = 0; i < 8; ++i)
                        ok[i] = project_world_point(corners[i], cam, ox, oy, sw, sh, proj[i]);
                    static constexpr int edges[12][2]{
                        {0, 1}, {1, 2}, {2, 3}, {3, 0},
                        {4, 5}, {5, 6}, {6, 7}, {7, 4},
                        {0, 4}, {1, 5}, {2, 6}, {3, 7},
                    };
                    for (const auto& e : edges)
                    {
                        if (ok[e[0]] && ok[e[1]])
                            draw->AddLine(proj[e[0]], proj[e[1]], accent_u32, 1.5f);
                    }
                }

                if (cfg.show_body_tracer)
                {
                    ImVec2 target_pt{};
                    const maths::vector3d torso{body_pos.x, body_pos.y + h * 0.55, body_pos.z};
                    if (project_world_point(torso, cam, ox, oy, sw, sh, target_pt))
                    {
                        const ImVec2 start_pt{ox + sw * 0.5f, oy + sh};
                        draw->AddLine(start_pt, target_pt, accent_soft, 1.25f);
                        draw->AddCircleFilled(target_pt, 3.0f, accent_u32);

                        char label[48];
                        std::snprintf(label, sizeof(label), "Body %.1fm", dist_from_body);
                        ImFont* font = gui::ui_font ? gui::ui_font : ImGui::GetFont();
                        const float font_size = 13.0f;
                        const ImVec2 ts = font->CalcTextSizeA(font_size, FLT_MAX, 0.0f, label);
                        const ImVec2 box_min{target_pt.x - ts.x * 0.5f - 6.0f, target_pt.y - ts.y - 11.0f};
                        const ImVec2 box_max{target_pt.x + ts.x * 0.5f + 6.0f, target_pt.y - 5.0f};
                        draw->AddRectFilled(box_min, box_max, IM_COL32(14, 15, 22, 195), 4.0f);
                        draw->AddRect(box_min, box_max, accent_soft, 4.0f, 0, 1.0f);
                        draw->AddText(font, font_size, {box_min.x + 6.0f, box_min.y + 3.0f}, IM_COL32(240, 242, 248, 255), label);
                    }
                }
            }
        }

        if (cfg.show_hud)
        {
            char hud[128];
            const char* mode_tag = cfg.control_mode == 1 ? "PLAYER" : (cfg.flight_mode == 1 ? "3D" : "CAM");
            const char* speed_tag = cfg.control_mode == 1 ? " [PARKED]"
                : (slowing ? " [SLOW]" : (sprinting ? " [SPRINT]" : ""));
            std::snprintf(hud, sizeof(hud), "FREECAM [%s]  %.0f, %.0f, %.0f  |  %.1fm%s",
                mode_tag, pose.pos.x, pose.pos.y, pose.pos.z, dist_from_body, speed_tag);

            ImFont* font = gui::ui_font ? gui::ui_font : ImGui::GetFont();
            const float font_size = 13.5f;
            const ImVec2 ts = font->CalcTextSizeA(font_size, FLT_MAX, 0.0f, hud);
            const float cx = viewport->Pos.x + viewport->Size.x * 0.5f;
            const float top = viewport->Pos.y + 18.0f;
            const ImVec2 pill_min{cx - ts.x * 0.5f - 12.0f, top};
            const ImVec2 pill_max{cx + ts.x * 0.5f + 12.0f, top + ts.y + 10.0f};
            draw->AddRectFilled(pill_min, pill_max, IM_COL32(13, 14, 21, 210), 6.0f);
            draw->AddRect(pill_min, pill_max, accent_soft, 6.0f, 0, 1.1f);
            draw->AddText(font, font_size, {pill_min.x + 12.0f, pill_min.y + 5.0f}, IM_COL32(242, 244, 250, 255), hud);
        }
    }
}

struct modules::freecam::runtime
{
    freecam_logic::engine engine;
    services::game::overlay_session session;
    maps::ArmorStandEntity camera_entity{nullptr, true};
    steady_clock::time_point last_frame{};
    bool has_last_frame = false;
    float last_player_yaw = 0.0f;
    float last_player_pitch = 0.0f;
    bool has_saved_pose = false;
    freecam_logic::camera_pose saved_pose{};

    void release(const maps::MinecraftClient& client, const maps::ClientPlayerEntity& player,
        bool reset_session = true, bool save_pose = false)
    {
        if (save_pose && engine.is_active())
        {
            saved_pose = engine.pose();
            has_saved_pose = true;
        }
        if (camera_entity) services::game::world_bridge::set_freecam_view(nullptr,nullptr);
        if (camera_entity && client && player && client.setCameraEntity.is_valid())
        {
            client.setCameraEntity.call(maps::Entity(player.object_instance, false));
            platform::jni_context::clear_exception();
        }
        services::game::set_unculled_terrain(services::game::terrain_owner::freecam, false, client.object_instance);
        camera_entity = maps::ArmorStandEntity{};
        engine.reset();
        if (reset_session)
        {
            session.reset();
            has_saved_pose = false;
        }
        has_last_frame = false;
    }
};

modules::freecam::freecam() : module("freecam", "Visuals", "freecam"), runtime_(std::make_unique<runtime>()) {}
modules::freecam::~freecam() = default;

void modules::freecam::on_disable(::cache&)
{
    release_requested_.store(true, std::memory_order_release);
}

void modules::freecam::on_render_shutdown()
{
    if (!platform::jni_context::bind_current_thread()) return;
    jni::frame frame{32};
    services::game::client_context context;
    if (services::game::capture_client_context(context, true, false))
        runtime_->release(context.instance, context.player, true, false);
    else
        runtime_->release(maps::MinecraftClient{}, maps::ClientPlayerEntity{}, true, false);
}

void modules::freecam::render_overlay()
{
    if (!platform::jni_context::bind_current_thread())
    {
        release_requested_.store(true, std::memory_order_release);
        return;
    }
    struct clear_on_exit
    {
        ~clear_on_exit() { platform::jni_context::clear_exception(); }
    } clear_exception;
    jni::frame frame{64};

    auto& state = *runtime_;
    services::game::client_context context;
    const bool has_world = services::game::capture_client_context(context, true, false);
    const bool release_now = release_requested_.exchange(false, std::memory_order_acq_rel);
    const auto settings_snapshot = settings_.read();

    if (!enabled || release_now || gui::should_unload || !has_world)
    {
        if (state.camera_entity || state.engine.is_active())
        {
            const bool keep_pose = has_world && !gui::should_unload && !settings_snapshot.reset_on_enable;
            state.release(has_world ? context.instance : maps::MinecraftClient{},
                has_world ? context.player : maps::ClientPlayerEntity{},
                !keep_pose, keep_pose);
        }
        return;
    }

    try
    {
        if (state.session.observe({context.world, context.player}))
        {
            state.has_saved_pose = false;
            state.release(context.instance, context.player, false, false);
        }

        auto& player = context.player;
        if (!context.instance.setCameraEntity.is_valid() || !player.yaw.is_valid() || !player.pitch.is_valid() ||
            !player.hurtTime.is_valid() || !player.getEyeY.is_valid() || !player.isAlive.is_valid())
            return;

        if (player.isAlive.call() != JNI_TRUE || platform::jni_context::clear_exception())
        {
            state.release(context.instance, player, true, false);
            enabled = false;
            return;
        }

        freecam_logic::config cfg;
        cfg.flight_mode = settings_snapshot.flight_mode;
        cfg.control_mode = settings_snapshot.control_mode;
        cfg.speed = settings_snapshot.speed;
        cfg.vertical_speed = settings_snapshot.vertical_speed;
        cfg.sprint_multiplier = settings_snapshot.sprint_multiplier;
        cfg.slow_multiplier = settings_snapshot.slow_multiplier;
        cfg.smoothing = settings_snapshot.smoothing;
        cfg.max_distance = settings_snapshot.max_distance;
        cfg.lock_player_rotation = settings_snapshot.lock_player_rotation;
        cfg.disable_on_damage = settings_snapshot.disable_on_damage;

        const int hurt_time = player.hurtTime.get();
        if (platform::jni_context::clear_exception()) return;

        const auto body_pos = player.get_position();
        if (platform::jni_context::clear_exception()) return;

        if (!state.engine.is_active())
        {
            const double eye_y = player.getEyeY.call();
            const float yaw = player.yaw.get();
            const float pitch = player.pitch.get();
            if (platform::jni_context::clear_exception()) return;

            auto stand = maps::ArmorStandEntity::new_object(&maps::ArmorStandEntity::constructor,
                maps::World(context.world.object_instance, false), body_pos.x, eye_y - 1.7775, body_pos.z);
            if (!stand || platform::jni_context::clear_exception()) return;

            state.camera_entity = maps::ArmorStandEntity(stand.object_instance, true);
            if (state.camera_entity.setFlag.is_valid())
            {
                state.camera_entity.setFlag.call(5, JNI_TRUE);
                platform::jni_context::clear_exception();
            }
            const double stand_eye = state.camera_entity.getStandingEyeHeight.is_valid()
                ? static_cast<double>(state.camera_entity.getStandingEyeHeight.call())
                : 1.7775;
            if (platform::jni_context::clear_exception())
            {
                state.camera_entity = maps::ArmorStandEntity{};
                return;
            }
            const double start_y = eye_y - stand_eye;
            if (!settings_snapshot.reset_on_enable && state.has_saved_pose)
                state.engine.activate(state.saved_pose.pos, state.saved_pose.yaw, state.saved_pose.pitch);
            else
                state.engine.activate({body_pos.x, start_y, body_pos.z}, yaw, pitch);
            state.last_player_yaw = yaw;
            state.last_player_pitch = pitch;
            state.last_frame = steady_clock::now();
            state.has_last_frame = true;

            sync_camera_entity(state.camera_entity, state.engine.pose());
            if (!services::game::world_bridge::set_freecam_view(state.camera_entity.object_instance,player.object_instance)) {
                state.release(context.instance,player);
                enabled=false;
                gui::push_workspace_toast("Freecam targeting unavailable. Restart Minecraft and try again.",false);
                return;
            }
            context.instance.setCameraEntity.call(maps::Entity(state.camera_entity.object_instance, false));
            platform::jni_context::clear_exception();
            services::game::set_unculled_terrain(services::game::terrain_owner::freecam, true, context.instance.object_instance);
            return;
        }

        if (state.engine.should_auto_disable(hurt_time, cfg))
        {
            state.release(context.instance, player, true, false);
            enabled = false;
            return;
        }

        services::game::set_unculled_terrain(services::game::terrain_owner::freecam, true, context.instance.object_instance);
        const auto now = steady_clock::now();
        const double dt = state.has_last_frame
            ? std::chrono::duration<double>(now - state.last_frame).count()
            : 0.0;
        state.last_frame = now;
        state.has_last_frame = true;

        const HWND window = gui::get_window();
        const bool focused = window && GetForegroundWindow() == window;
        const bool interactive = focused && !gui::draw && !gui::loader_visible && !context.screen;

        freecam_logic::input_sample sample;
        sample.dt_seconds = dt;
        sample.body_pos = {body_pos.x, body_pos.y, body_pos.z};
        sample.has_body_pos = true;

        if (interactive && cfg.control_mode == 0)
        {
            const float cur_yaw = player.yaw.get();
            const float cur_pitch = player.pitch.get();
            if (!platform::jni_context::clear_exception())
            {
                sample.delta_yaw = std::remainder(cur_yaw - state.last_player_yaw, 360.0f);
                sample.delta_pitch = cur_pitch - state.last_player_pitch;
                if (cfg.lock_player_rotation)
                {
                    player.yaw.set(state.engine.anchor_yaw());
                    player.pitch.set(state.engine.anchor_pitch());
                    if (player.prevYaw.is_valid()) player.prevYaw.set(state.engine.anchor_yaw());
                    if (player.prevPitch.is_valid()) player.prevPitch.set(state.engine.anchor_pitch());
                    sync_living_yaw(player.object_instance, state.engine.anchor_yaw());
                    state.last_player_yaw = state.engine.anchor_yaw();
                    state.last_player_pitch = state.engine.anchor_pitch();
                }
                else
                {
                    state.last_player_yaw = cur_yaw;
                    state.last_player_pitch = cur_pitch;
                }
            }

            if (auto options = context.instance.options.get(); options && !platform::jni_context::clear_exception())
            {
                const maps::KeyBinding keys[6]{
                    options.forwardKey.get(), options.backKey.get(),
                    options.leftKey.get(), options.rightKey.get(),
                    options.jumpKey.get(), options.sneakKey.get(),
                };
                sample.forward = (binding_held(keys[0], 'W') ? 1.0f : 0.0f) - (binding_held(keys[1], 'S') ? 1.0f : 0.0f);
                sample.sideways = (binding_held(keys[2], 'A') ? 1.0f : 0.0f) - (binding_held(keys[3], 'D') ? 1.0f : 0.0f);
                sample.vertical = (binding_held(keys[4], VK_SPACE) ? 1.0f : 0.0f) - (binding_held(keys[5], VK_LSHIFT) ? 1.0f : 0.0f);
                sample.sprint = key_held(VK_LCONTROL);
                sample.slow = key_held(VK_LMENU);
                suppress_player_movement(keys);
            }
            else
            {
                platform::jni_context::clear_exception();
                sample.forward = (key_held('W') ? 1.0f : 0.0f) - (key_held('S') ? 1.0f : 0.0f);
                sample.sideways = (key_held('A') ? 1.0f : 0.0f) - (key_held('D') ? 1.0f : 0.0f);
                sample.vertical = (key_held(VK_SPACE) ? 1.0f : 0.0f) - (key_held(VK_LSHIFT) ? 1.0f : 0.0f);
                sample.sprint = key_held(VK_LCONTROL);
                sample.slow = key_held(VK_LMENU);
            }
        }
        else
        {
            const float cur_yaw = player.yaw.get();
            const float cur_pitch = player.pitch.get();
            if (!platform::jni_context::clear_exception())
            {
                state.last_player_yaw = cur_yaw;
                state.last_player_pitch = cur_pitch;
            }
        }

        state.engine.step(sample, cfg);
        sync_camera_entity(state.camera_entity, state.engine.pose());
        if (context.instance.getCameraEntity.is_valid())
        {
            auto current_cam = context.instance.getCameraEntity.call();
            if (!platform::jni_context::clear_exception() &&
                (!current_cam || !current_cam.is_same_object(state.camera_entity)))
            {
                context.instance.setCameraEntity.call(maps::Entity(state.camera_entity.object_instance, false));
                platform::jni_context::clear_exception();
            }
        }

        const float body_width = player.getWidth.is_valid() ? player.getWidth.call() : 0.6f;
        const float body_height = player.getHeight.is_valid() ? player.getHeight.call() : 1.8f;
        platform::jni_context::clear_exception();
        const double dist = state.engine.distance_to({body_pos.x, body_pos.y, body_pos.z});
        draw_freecam_overlays(context, settings_snapshot, state.engine.pose(),
            body_pos, body_width, body_height, dist, sample.sprint, sample.slow);
    }
    catch (...)
    {
        platform::jni_context::clear_exception();
        state.release(context.instance, context.player, true, false);
    }
}

void modules::freecam::render_options()
{
    gui::settings::render(settings_, module_settings::freecam::schema());
}
