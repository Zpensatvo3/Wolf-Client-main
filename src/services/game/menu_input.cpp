#include "menu_input.hpp"
#include "menu_input_policy.hpp"
#include "../../mappings.hpp"
#include "../../platform/jni/jni_context.hpp"
#include <chrono>

namespace
{
    bool active = false;
    std::chrono::steady_clock::time_point next_steady_check{};
#if ONESTEP_MINECRAFT_VERSION == 12111
    std::chrono::steady_clock::time_point next_menu_activity{};

    void refresh_menu_activity(maps::MinecraftClient& client)
    {
        const bool available = client.getInactivityFpsLimiter.is_valid();
        if (platform::jni_context::clear_exception() || !available) return;
        auto limiter = client.getInactivityFpsLimiter.call();
        if (platform::jni_context::clear_exception() || !limiter) return;
        const bool can_notify = limiter.onInput.is_valid();
        if (platform::jni_context::clear_exception() || !can_notify) return;
        limiter.onInput.call();
        platform::jni_context::clear_exception();
    }
#endif
    services::game::menu_input::cursor_lease capture;
    // Identity-only global refs; no class or member lookup at DLL load time.
    jni::object_wrapper owned_mouse{nullptr, true};
    jni::object_wrapper owned_player{nullptr, true};
    jni::object_wrapper owned_world{nullptr, true};

    void clear_mouse(maps::Mouse& mouse)
    {
        if (!mouse) return;
        mouse.leftButtonClicked.set(JNI_FALSE);
        platform::jni_context::clear_exception();
        mouse.rightButtonClicked.set(JNI_FALSE);
        platform::jni_context::clear_exception();
        mouse.cursorDeltaX.set(0.0);
        platform::jni_context::clear_exception();
        mouse.cursorDeltaY.set(0.0);
        platform::jni_context::clear_exception();
    }
}

void services::game::menu_input::update(bool open, bool focused, bool allow_restore)
{
    // GLFW owns deactivation. Do not keep rewriting its input/cursor state
    // while the user is working in a different window; retain the lease until
    // this panel resumes or closes, without ever stealing foreground focus.
#if ONESTEP_MINECRAFT_VERSION == 12111
    if (!open || !focused || !allow_restore) next_menu_activity = {};
#endif
    if (open && !focused) return;
    if ((!open && !active) || !platform::jni_context::bind_current_thread()) return;

    // While the panel stays open, WndProc already blocks game input. Only poll
    // Minecraft's cursor/session state at ~8 Hz instead of hammering JNI +
    // KeyBinding.unpressAll() + input.tick() on every render frame.
    const auto now = std::chrono::steady_clock::now();
    if (open && active && now < next_steady_check) return;
    if (open && active) next_steady_check = now + std::chrono::milliseconds(120);
    else next_steady_check = {};

    jni::frame frame{64};
    struct clear_on_exit { ~clear_on_exit() { platform::jni_context::clear_exception(); } } cleanup;
    auto instance = maps::MinecraftClient{}.instance.get();
    if (platform::jni_context::clear_exception() || !instance) return;
#if ONESTEP_MINECRAFT_VERSION == 12111
    // WndProc consumes menu input before GLFW sees it. Keep the foreground
    // menu responsive without forwarding clicks or changing video settings.
    if (open && focused && allow_restore && now >= next_menu_activity)
    {
        next_menu_activity = now + std::chrono::seconds(5);
        refresh_menu_activity(instance);
    }
#endif
    auto mouse = instance.mouse.get();
    auto player = instance.player.get();
    auto world = instance.world.get();
    auto screen = instance.currentScreen.get();
    if (platform::jni_context::clear_exception() || !mouse) return;

    if (!mouse.isCursorLocked.is_valid() || !mouse.unlockCursor.is_valid() || !mouse.lockCursor.is_valid()) return;
    const bool locked = mouse.isCursorLocked.call() == JNI_TRUE;
    if (platform::jni_context::clear_exception()) return;
    const bool opening = open && !active;
    if (opening)
    {
        owned_mouse = mouse;
        owned_player = player;
        owned_world = world;
        if (platform::jni_context::clear_exception())
        {
            owned_mouse.clear_ref();
            owned_player.clear_ref();
            owned_world.clear_ref();
            capture.invalidate();
            return;
        }
        capture.begin(locked && player && world && !screen);
        active = true;
    }
    const bool same_session = owned_mouse.is_same_object(mouse) &&
        owned_player.is_same_object(player) && owned_world.is_same_object(world);
    if (!same_session) capture.invalidate();

    // Only neutralize keys/input on open/close transitions, session changes, or
    // if the game unexpectedly re-locked the cursor while the menu is open.
    const bool needs_clear = opening || !open || !same_session || locked;
    if (needs_clear)
    {
        maps::KeyBinding bindings{};
        const bool can_clear = bindings.unpressAll.is_valid();
        if (can_clear) bindings.unpressAll.call();
        const bool neutral_keys = !platform::jni_context::clear_exception() && can_clear;
        clear_mouse(mouse);
        if (player && neutral_keys)
        {
            auto input = player.input.get();
            if (!platform::jni_context::clear_exception() && input)
            {
#if ONESTEP_MINECRAFT_VERSION >= 12104
                input.tick.call();
#else
                input.tick.call(JNI_FALSE, 1.0f);
#endif
                platform::jni_context::clear_exception();
            }
        }
    }
    if (open)
    {
        if (locked) mouse.unlockCursor.call();
        platform::jni_context::clear_exception();
        return;
    }

    // Never steal capture from an inventory/chat screen, another window, or a
    // replacement world/player. Closing consumes the lease even when unfocused.
    if (capture.finish(focused && allow_restore, player && world && !screen, same_session) && !locked)
        mouse.lockCursor.call();
    platform::jni_context::clear_exception();
    owned_mouse.clear_ref();
    owned_player.clear_ref();
    owned_world.clear_ref();
    active = false;
}

void services::game::menu_input::shutdown()
{
    update(false, false, false);
}
