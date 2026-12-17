#include "fly.hpp"
#include "fly_engine.hpp"
#include "../../gui/gui.hpp"
#include "../../platform/jni/jni_context.hpp"
#include "../../services/game/overlay_context.hpp"
#include "../../services/input/input_service.hpp"
#include "../../ui/settings_renderer.hpp"
#include "../ui_redirect.hpp"

namespace
{
    bool key_held(unsigned vk)
    {
        return services::input::physical_key_down(vk) || ((GetAsyncKeyState(static_cast<int>(vk)) & 0x8000) != 0);
    }

    bool binding_held(const maps::KeyBinding& binding, unsigned fallback_vk)
    {
        if (binding && binding.isPressed.is_valid())
        {
            const bool pressed = binding.isPressed.call() == JNI_TRUE;
            if (!platform::jni_context::clear_exception()) return pressed;
        }
        return key_held(fallback_vk);
    }
}

struct modules::fly::runtime
{
    fly_logic::engine engine;
    services::game::overlay_session session;
    bool was_active = false;
    bool abilities_owned = false;
    bool saved_allow_flying = false;
    bool saved_flying = false;
    float saved_fly_speed = 0.05f;

    void restore_abilities(const maps::ClientPlayerEntity& player)
    {
        if (!abilities_owned) return;
        if (player && player.getAbilities.is_valid())
        {
            auto abilities = player.getAbilities.call();
            if (abilities && !platform::jni_context::clear_exception())
            {
                const bool creative = abilities.creativeMode.is_valid() && abilities.creativeMode.get() == JNI_TRUE;
                if (!platform::jni_context::clear_exception())
                {
                    if (abilities.allowFlying.is_valid())
                        abilities.allowFlying.set(creative || saved_allow_flying ? JNI_TRUE : JNI_FALSE);
                    if (abilities.flying.is_valid())
                        abilities.flying.set((creative || saved_allow_flying) && saved_flying ? JNI_TRUE : JNI_FALSE);
                    if (abilities.flySpeed.is_valid())
                        abilities.flySpeed.set(saved_fly_speed);
                }
            }
            platform::jni_context::clear_exception();
        }
        abilities_owned = false;
    }

    void release(const maps::ClientPlayerEntity& player, bool stop_motion, bool reset_session = true)
    {
        restore_abilities(player);
        if (was_active && stop_motion && player && player.getVelocity.is_valid() && player.setVelocity.is_valid())
        {
            auto motion = player.getVelocity.call();
            if (motion && !platform::jni_context::clear_exception() && motion.y.is_valid())
            {
                const double y = motion.y.get();
                if (!platform::jni_context::clear_exception())
                    player.setVelocity.call(0.0, y < 0.0 ? y : 0.0, 0.0);
            }
            platform::jni_context::clear_exception();
        }
        was_active = false;
        engine.reset();
        if (reset_session) session.reset();
    }
};

modules::fly::fly() : module("fly", "Movement", "fly"), runtime_(std::make_unique<runtime>()) {}
modules::fly::~fly() = default;

void modules::fly::on_disable(::cache&)
{
    release_requested_.store(true, std::memory_order_release);
}

void modules::fly::on_render_shutdown()
{
    if (!platform::jni_context::bind_current_thread()) return;
    jni::frame frame{32};
    services::game::client_context context;
    if (services::game::capture_client_context(context, true, false))
        runtime_->release(context.player, false, true);
    else
        runtime_->release(maps::ClientPlayerEntity{}, false, true);
}

void modules::fly::render_overlay()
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
    const auto settings_snapshot = settings_.read();
    const bool release_now = release_requested_.exchange(false, std::memory_order_acq_rel);

    services::game::client_context context;
    const bool has_world = services::game::capture_client_context(context, true, false);

    if (!enabled || release_now || gui::should_unload || !has_world)
    {
        if (state.was_active || state.abilities_owned)
        {
            state.release(has_world ? context.player : maps::ClientPlayerEntity{},
                has_world && settings_snapshot.stop_on_disable && !gui::should_unload, true);
        }
        return;
    }

    try
    {
        if (state.session.observe({context.world, context.player}))
        {
            state.abilities_owned = false;
            state.was_active = false;
            state.engine.reset();
        }

        auto& player = context.player;
        if (!player.isAlive.is_valid() || !player.isOnGround.is_valid() || !player.age.is_valid() ||
            !player.yaw.is_valid() || !player.getVelocity.is_valid() || !player.setVelocity.is_valid() ||
            !player.getAbilities.is_valid())
            return;

        if (player.isAlive.call() != JNI_TRUE || platform::jni_context::clear_exception())
        {
            state.release(player, false, false);
            return;
        }

        auto motion = player.getVelocity.call();
        auto abilities = player.getAbilities.call();
        if (!motion || !abilities || platform::jni_context::clear_exception() ||
            !motion.x.is_valid() || !motion.y.is_valid() || !motion.z.is_valid())
            return;

        const HWND window = gui::get_window();
        const bool focused = window && GetForegroundWindow() == window;
        const bool interactive = focused && !gui::draw && !gui::loader_visible && !context.screen;

        fly_logic::config cfg;
        cfg.mode = settings_snapshot.mode;
        cfg.speed = settings_snapshot.speed;
        cfg.vertical_speed = settings_snapshot.vertical_speed;
        cfg.sprint_multiplier = settings_snapshot.sprint_multiplier;
        cfg.glide_speed = settings_snapshot.glide_speed;
        cfg.anti_kick = settings_snapshot.anti_kick;
        cfg.anti_kick_interval = settings_snapshot.anti_kick_interval;
        cfg.stop_on_disable = settings_snapshot.stop_on_disable;

        fly_logic::observation obs;
        obs.active = true;
        obs.interactive = interactive;
        obs.alive = true;
        obs.grounded = player.isOnGround.call() == JNI_TRUE;
        obs.tick_age = player.age.get();
        obs.yaw_deg = player.yaw.get();
        obs.current_motion = {motion.x.get(), motion.y.get(), motion.z.get()};
        if (platform::jni_context::clear_exception()) return;

        if (interactive)
        {
            if (auto options = context.instance.options.get(); options && !platform::jni_context::clear_exception())
            {
                obs.forward = (binding_held(options.forwardKey.get(), 'W') ? 1.0f : 0.0f) -
                    (binding_held(options.backKey.get(), 'S') ? 1.0f : 0.0f);
                obs.sideways = (binding_held(options.leftKey.get(), 'A') ? 1.0f : 0.0f) -
                    (binding_held(options.rightKey.get(), 'D') ? 1.0f : 0.0f);
                obs.vertical = (binding_held(options.jumpKey.get(), VK_SPACE) ? 1.0f : 0.0f) -
                    (binding_held(options.sneakKey.get(), VK_LSHIFT) ? 1.0f : 0.0f);
            }
            else
            {
                platform::jni_context::clear_exception();
                obs.forward = (key_held('W') ? 1.0f : 0.0f) - (key_held('S') ? 1.0f : 0.0f);
                obs.sideways = (key_held('A') ? 1.0f : 0.0f) - (key_held('D') ? 1.0f : 0.0f);
                obs.vertical = (key_held(VK_SPACE) ? 1.0f : 0.0f) - (key_held(VK_LSHIFT) ? 1.0f : 0.0f);
            }
            obs.sprint = key_held(VK_LCONTROL);
        }

        const auto cmd = state.engine.update(obs, cfg);
        state.was_active = true;

        if (cmd.use_abilities)
        {
            if (!state.abilities_owned)
            {
                state.saved_allow_flying = abilities.allowFlying.is_valid() && abilities.allowFlying.get() == JNI_TRUE;
                state.saved_flying = abilities.flying.is_valid() && abilities.flying.get() == JNI_TRUE;
                state.saved_fly_speed = abilities.flySpeed.is_valid() ? abilities.flySpeed.get() : 0.05f;
                if (!platform::jni_context::clear_exception())
                    state.abilities_owned = true;
            }
            if (state.abilities_owned)
            {
                if (abilities.allowFlying.is_valid()) abilities.allowFlying.set(JNI_TRUE);
                if (abilities.flying.is_valid()) abilities.flying.set(JNI_TRUE);
                if (abilities.flySpeed.is_valid()) abilities.flySpeed.set(cmd.abilities_fly_speed);
                platform::jni_context::clear_exception();
            }
        }
        else if (state.abilities_owned)
        {
            state.restore_abilities(player);
        }

        if (cmd.velocity)
        {
            player.setVelocity.call(cmd.velocity->x, cmd.velocity->y, cmd.velocity->z);
            platform::jni_context::clear_exception();
        }
    }
    catch (...)
    {
        platform::jni_context::clear_exception();
        state.release(context.player, false, false);
    }
}

void modules::fly::render_options()
{
    gui::settings::render(settings_, module_settings::fly::schema());
}
