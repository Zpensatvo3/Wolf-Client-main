#include "strafe.hpp"
#include "strafe_engine.hpp"
#include "../core/module_registry.hpp"
#include "../../gui/gui.hpp"
#include "../../platform/jni/jni_context.hpp"
#include "../../services/game/overlay_context.hpp"
#include "../../ui/settings_renderer.hpp"
#include "../ui_redirect.hpp"

struct modules::strafe::runtime
{
    strafe_logic::engine engine;
    services::game::overlay_session session;
    void reset() { engine.reset(); session.reset(); }
};

modules::strafe::strafe() : module("strafe", "Movement", "strafe"), runtime_(std::make_unique<runtime>()) {}
modules::strafe::~strafe() = default;

void modules::strafe::on_disable(::cache&)
{
    reset_requested_.store(true, std::memory_order_release);
}

void modules::strafe::render_overlay()
{
    if (!platform::jni_context::bind_current_thread())
    {
        reset_requested_.store(true, std::memory_order_release);
        return;
    }
    struct clear_on_exit
    {
        ~clear_on_exit() { platform::jni_context::clear_exception(); }
    } clear_exception;
    jni::frame frame{64};
    auto& state = *runtime_;
    if (reset_requested_.exchange(false, std::memory_order_acq_rel)) state.reset();
    const HWND window = gui::get_window();
    const bool focused = window && GetForegroundWindow() == window;
    if (!enabled || !focused || gui::draw || gui::loader_visible || gui::should_unload)
    {
        state.reset();
        return;
    }
    try
    {
        services::game::client_context context;
        if (!services::game::capture_client_context(context, true, false) || context.screen)
        {
            state.reset();
            return;
        }
        if (state.session.observe({context.world, context.player})) state.engine.reset();

        auto& player = context.player;
        if (!player.input.is_valid() || !player.getAbilities.is_valid() || !player.isAlive.is_valid() ||
            !player.isOnGround.is_valid() || !player.isTouchingWater.is_valid() || !player.isInLava.is_valid() ||
            !player.isSwimming.is_valid() || !player.isClimbing.is_valid() || !player.isFallFlying.is_valid() ||
            !player.hasVehicle.is_valid() || !player.hurtTime.is_valid() || !player.age.is_valid() ||
            !player.yaw.is_valid() || !player.isSprinting.is_valid() || !player.isUsingItem.is_valid() ||
            !player.getVelocity.is_valid() || !player.setVelocity.is_valid())
        {
            state.reset();
            return;
        }

        auto input = player.input.get();
        auto abilities = player.getAbilities.call();
        auto options = context.instance.options.get();
        auto motion = player.getVelocity.call();
        if (!input || !abilities || !options || !motion || platform::jni_context::clear_exception() ||
            !input.movementForward.is_valid() || !input.movementSideways.is_valid() || !input.jumping.is_valid() ||
            !abilities.flying.is_valid() || !motion.x.is_valid() || !motion.y.is_valid() || !motion.z.is_valid())
        {
            state.reset();
            return;
        }

        const maps::KeyBinding directions[]{options.forwardKey.get(), options.backKey.get(),
            options.leftKey.get(), options.rightKey.get()};
        auto jump = options.jumpKey.get();
        auto sneak = options.sneakKey.get();
        bool direction_pressed = false;
        for (const auto& binding : directions)
        {
            if (!binding || !binding.isPressed.is_valid()) { state.reset(); return; }
            const bool pressed = binding.isPressed.call() == JNI_TRUE;
            direction_pressed = direction_pressed || pressed;
        }
        if (!jump || !jump.isPressed.is_valid() || !sneak || !sneak.isPressed.is_valid() ||
            platform::jni_context::clear_exception())
        {
            state.reset();
            return;
        }

        const auto settings_snapshot = settings_.read();
        strafe_logic::config cfg;
        cfg.mode = static_cast<strafe_logic::profile>(settings_snapshot.mode);
        cfg.air_strength = settings_snapshot.air_strength;
        cfg.ground_strength = settings_snapshot.ground_strength;
        cfg.max_turn_deg = settings_snapshot.max_turn_deg;
        cfg.sprint_only = settings_snapshot.sprint_only;
        cfg.pause_on_hurt = settings_snapshot.pause_on_hurt;
        cfg.hurt_grace_ticks = settings_snapshot.hurt_grace_ticks;
        cfg.pause_while_sneaking = settings_snapshot.pause_while_sneaking;
        const auto* fast_stop_mod = modules::find_module_by_id("fast_stop");
        const bool fast_stop_active = fast_stop_mod && fast_stop_mod->enabled.load(std::memory_order_acquire);
        cfg.pause_while_using_item = settings_snapshot.pause_while_using_item;
        cfg.stop_on_release = settings_snapshot.stop_on_release && !fast_stop_active;

        strafe_logic::observation observed;
        observed.active = enabled;
        observed.focused = focused;
        observed.alive = player.isAlive.call() == JNI_TRUE;
        observed.grounded = player.isOnGround.call() == JNI_TRUE;
        observed.sprinting = player.isSprinting.call() == JNI_TRUE;
        observed.sneaking = sneak.isPressed.call() == JNI_TRUE;
        observed.in_water = player.isTouchingWater.call() == JNI_TRUE;
        observed.in_lava = player.isInLava.call() == JNI_TRUE;
        observed.swimming = player.isSwimming.call() == JNI_TRUE;
        observed.climbing = player.isClimbing.call() == JNI_TRUE;
        observed.gliding = player.isFallFlying.call() == JNI_TRUE;
        observed.riding = player.hasVehicle.call() == JNI_TRUE;
        observed.flying = abilities.flying.get() == JNI_TRUE;
        const bool jump_pressed = jump.isPressed.call() == JNI_TRUE;
        observed.jumping = input.jumping.get() == JNI_TRUE || jump_pressed;
        observed.using_item = player.isUsingItem.call() == JNI_TRUE;
        observed.hurt_time = player.hurtTime.get();
        observed.tick_age = player.age.get();
        observed.yaw_deg = player.yaw.get();
        observed.forward = input.movementForward.get();
        observed.sideways = input.movementSideways.get();
        observed.directional_pressed = direction_pressed;
        observed.motion = {motion.x.get(), motion.y.get(), motion.z.get()};
        if (platform::jni_context::clear_exception()) { state.reset(); return; }

        if (const auto next = state.engine.update(observed, cfg))
        {
            player.setVelocity.call(next->x, next->y, next->z);
            if (platform::jni_context::clear_exception()) state.reset();
        }
    }
    catch (...)
    {
        platform::jni_context::clear_exception();
        state.reset();
    }
}

void modules::strafe::render_options()
{
    gui::settings::edit(settings_, module_settings::strafe::schema(), [](module_settings::strafe& c) {
        const bool is_legit = c.mode == 0 && c.air_strength == 55 && c.ground_strength == 30 && c.pause_on_hurt && c.hurt_grace_ticks == 3 && !c.stop_on_release;
        const bool is_strict = c.mode == 1 && c.air_strength == 80 && c.ground_strength == 55 && c.max_turn_deg == 40 && c.pause_on_hurt && c.hurt_grace_ticks == 2;
        const bool is_instant = c.mode == 2 && c.air_strength == 100 && c.ground_strength == 85 && !c.pause_on_hurt;
        const gui::settings::preset_option presets[]{
            { "Legit Smooth", "Gentle air/ground blending with hurt grace", is_legit },
            { "Strict", "Turn-capped 40 deg/tick anticheat-friendly strafe", is_strict },
            { "Instant", "Immediate full-vector direction snap", is_instant }
        };
        const int chosen = gui::settings::render_presets(presets);
        if (chosen == 0) {
            c.mode = 0; c.air_strength = 55; c.ground_strength = 30;
            c.pause_on_hurt = true; c.hurt_grace_ticks = 3;
            c.pause_while_sneaking = true; c.pause_while_using_item = true; c.stop_on_release = false;
        } else if (chosen == 1) {
            c.mode = 1; c.air_strength = 80; c.ground_strength = 55; c.max_turn_deg = 40;
            c.pause_on_hurt = true; c.hurt_grace_ticks = 2;
            c.pause_while_sneaking = true; c.pause_while_using_item = true; c.stop_on_release = false;
        } else if (chosen == 2) {
            c.mode = 2; c.air_strength = 100; c.ground_strength = 85;
            c.pause_on_hurt = false; c.stop_on_release = true;
        }
    });
    gui::settings::render(settings_, module_settings::strafe::schema());
}
