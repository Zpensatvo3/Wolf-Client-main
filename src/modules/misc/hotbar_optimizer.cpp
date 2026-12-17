#include "hotbar_optimizer.hpp"
#include "hotbar_optimizer_engine.hpp"
#include "../../gui/gui.hpp"
#include "../../mappings.hpp"
#include "../../platform/jni/jni_context.hpp"
#include "../../services/game/hotbar_service.hpp"
#include "../../services/game/overlay_context.hpp"
#include "../../services/input/input_service.hpp"
#include "../../ui/settings_renderer.hpp"
#include "../ui_redirect.hpp"

#include <algorithm>
#include <array>
#include <chrono>

namespace
{
    std::uint64_t monotonic_ms()
    {
        using namespace std::chrono;
        return static_cast<std::uint64_t>(duration_cast<milliseconds>(steady_clock::now().time_since_epoch()).count());
    }

    bool read_hotbar_occupancy(const maps::PlayerInventory& inventory, std::array<bool, 9>& occupied)
    {
        occupied.fill(false);
        maps::DefaultedList main = inventory ? inventory.main.get() : maps::DefaultedList{};
        if (!main || platform::jni_context::clear_exception())
            return false;
        for (int i = 0; i < 9; ++i)
        {
            maps::Object obj = main.get.call(i);
            if (!obj || platform::jni_context::clear_exception()) continue;
            maps::ItemStack stack(obj.object_instance, false);
            if (stack && stack.isEmpty.call() != JNI_TRUE && !platform::jni_context::clear_exception())
                occupied[i] = true;
            platform::jni_context::clear_exception();
        }
        return true;
    }
}

struct modules::hotbar_optimizer::runtime
{
    hotbar_optimizer_logic::engine engine;
    services::game::overlay_session session;
    int last_sync_tick = -1;
    int use_cooldown_until_tick = -1;
    bool was_using_item = false;
    void reset()
    {
        engine.reset();
        session.reset();
        last_sync_tick = -1;
        use_cooldown_until_tick = -1;
        was_using_item = false;
    }
};

modules::hotbar_optimizer::hotbar_optimizer()
    : module("hotbar optimizer", "Player", "hotbar_optimizer"), runtime_(std::make_unique<runtime>()) {}
modules::hotbar_optimizer::~hotbar_optimizer() = default;

void modules::hotbar_optimizer::on_disable(::cache&)
{
    reset_requested_.store(true, std::memory_order_release);
}

void modules::hotbar_optimizer::render_overlay()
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
    jni::frame frame{96};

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
        if (!services::game::capture_client_context(context, true, true) || context.screen || !context.interaction)
        {
            state.reset();
            return;
        }
        if (state.session.observe({context.world, context.player}))
        {
            state.engine.reset();
            state.last_sync_tick = -1;
            state.use_cooldown_until_tick = -1;
            state.was_using_item = false;
        }

        auto& player = context.player;
        if (!player.isAlive.is_valid() || !player.isUsingItem.is_valid() || !player.getInventory.is_valid() ||
            !context.interaction.syncSelectedSlot.is_valid())
        {
            state.reset();
            return;
        }

        auto inventory = player.getInventory.call();
        if (!inventory || platform::jni_context::clear_exception())
        {
            state.reset();
            return;
        }

        const int current_slot = services::hotbar::selected_slot(inventory);
        if (!services::hotbar::valid_slot(current_slot) || platform::jni_context::clear_exception())
        {
            state.reset();
            return;
        }

        const int player_tick = player.age.is_valid() ? static_cast<int>(player.age.get()) : -1;
        if (platform::jni_context::clear_exception())
        {
            state.reset();
            return;
        }

        bool use_key_held = services::input::physical_button_down(services::input::mouse_button::right);
        if (!use_key_held)
        {
            if (auto options = context.instance.options.get(); options && !platform::jni_context::clear_exception())
            {
                if (auto use_key = options.useKey.get(); use_key && use_key.isPressed.is_valid())
                    use_key_held = use_key.isPressed.call() == JNI_TRUE;
            }
            platform::jni_context::clear_exception();
        }

        const bool game_using_item = player.isUsingItem.call() == JNI_TRUE;
        if (platform::jni_context::clear_exception())
        {
            state.reset();
            return;
        }
        if (game_using_item || use_key_held)
        {
            state.was_using_item = true;
            if (player_tick >= 0)
                state.use_cooldown_until_tick = player_tick + 1;
        }
        else if (state.was_using_item && (player_tick < 0 || player_tick > state.use_cooldown_until_tick))
        {
            state.was_using_item = false;
        }
        const bool using_or_settling = game_using_item || use_key_held ||
            (player_tick >= 0 && player_tick <= state.use_cooldown_until_tick);

        const auto settings_snapshot = settings_.read();
        hotbar_optimizer_logic::config cfg;
        cfg.sync_immediately = settings_snapshot.sync_immediately;
        cfg.skip_empty_slots = settings_snapshot.skip_empty_slots;
        cfg.sync_only_with_items = settings_snapshot.sync_only_with_items;
        cfg.pause_while_using_item = settings_snapshot.pause_while_using_item;
        cfg.min_sync_interval_ms = std::max(settings_snapshot.min_sync_interval_ms, 50);

        hotbar_optimizer_logic::observation observed;
        observed.active = enabled;
        observed.focused = focused;
        observed.screen_open = false;
        observed.alive = player.isAlive.call() == JNI_TRUE;
        observed.using_item = using_or_settling;
        observed.current_slot = current_slot;
        observed.now_ms = monotonic_ms();
        if (platform::jni_context::clear_exception())
        {
            state.reset();
            return;
        }

        if (cfg.skip_empty_slots || cfg.sync_only_with_items)
            read_hotbar_occupancy(inventory, observed.slot_occupied);

        const auto act = state.engine.update(observed, cfg);
        const bool can_sync_this_tick = (player_tick < 0) || (player_tick != state.last_sync_tick);
        if (act.kind == hotbar_optimizer_logic::action_kind::select_and_sync)
        {
            if (cfg.sync_immediately)
            {
                if (can_sync_this_tick && services::hotbar::select(inventory, context.interaction, act.target_slot) && player_tick >= 0)
                    state.last_sync_tick = player_tick;
            }
            else
            {
                // Update selectedSlot locally and let MinecraftClient.tick() send
                // UpdateSelectedSlotC2SPacket in vanilla pre-movement packet order.
                services::hotbar::select_local(inventory, act.target_slot);
            }
            platform::jni_context::clear_exception();
        }
        else if (act.kind == hotbar_optimizer_logic::action_kind::sync_only)
        {
            if (can_sync_this_tick)
            {
                context.interaction.syncSelectedSlot.call();
                if (!platform::jni_context::clear_exception() && player_tick >= 0)
                    state.last_sync_tick = player_tick;
            }
            platform::jni_context::clear_exception();
        }
    }
    catch (...)
    {
        platform::jni_context::clear_exception();
        state.reset();
    }
}

void modules::hotbar_optimizer::render_options()
{
    gui::settings::render(settings_, module_settings::hotbar_optimizer::schema());
}
