#include <Windows.h>
#include "../../cache/cache.hpp"
#include "../../platform/jni/jni_context.hpp"
#include "../../services/game/hotbar_service.hpp"
#include "../../services/game/client_context.hpp"
#include "../../services/game/inventory_service.hpp"
#include "../../services/game/target_service.hpp"
#include <algorithm>
#include <chrono>
#include <string>

#include <imgui/imgui.h>

#include "mace_swap.hpp"
#include "auto_pre_hit.hpp"
#include "../../services/game/world_bridge.hpp"
#include "../../ui/settings_renderer.hpp"
#include "../ui_redirect.hpp"
#include "../../gui/gui.hpp"
#include "../../gui/widgets.hpp"
#include "../../mappings.hpp"


namespace
{
}

void modules::mace_swap::clear_lease()
{
	old_slot = -1;
	mace_slot = -1;
	switch_tick = -1;
	waiting_for_release = false;
	trigger_prepared = false;
	pre_hit = false;
	pending_restore_.store(false, std::memory_order_release);
	trigger_world.clear_ref();
	trigger_player.clear_ref();
	switched_at = {};
}

bool modules::mace_swap::prepare_current_thread(bool local_only, int sword_slot)
{
    auto settings_snapshot = settings_.read();
	if (gui::draw || gui::loader_visible)
		return false;

	services::game::client_context context{};
	if (!services::game::capture_client_context(context, true, true))
		return false;
	auto& instance = context.instance;
	auto& player = context.player;
	auto& manager = context.interaction;
	if (waiting_for_release)
	{
		const int selected = services::hotbar::selected_slot(player.getInventory.call());
		if (selected == mace_slot && trigger_world && trigger_world.is_same_object(context.world) &&
			trigger_player.is_same_object(player) && !platform::jni_context::clear_exception())
		{
			if (!local_only && (pre_hit || sword_slot > 0)) return false;
			if (local_only)
			{
				const jint age = player.age.get();
				if (!platform::jni_context::clear_exception())
					switch_tick = static_cast<int>(age);
				switched_at = std::chrono::steady_clock::now();
			}
			return true;
		}
		// A manual slot change or a new world invalidates the old lease.
		clear_lease();
	}
	const HWND window = gui::get_window();
	if (!window || GetForegroundWindow() != window || context.screen ||
		player.isUsingItem.call() == JNI_TRUE || platform::jni_context::clear_exception() ||
		!services::target::living_crosshair_target(instance))
		return false;

	maps::PlayerInventory inventory = player.getInventory();
	maps::DefaultedList items = inventory ? inventory.main.get() : maps::DefaultedList{};
	const int selected_slot = inventory ? inventory.selectedSlot.get() : -1;
	if (!inventory || !items || selected_slot < 0 || selected_slot > 8 ||
		platform::jni_context::clear_exception())
		return false;

	using kind = services::inventory::hotbar_item_kind;
	const bool rocket = sword_slot > 0 && services::inventory::slot_matches(items, selected_slot, kind::firework_rocket);
	if (!local_only && sword_slot > 0 && !rocket) return false;
	if (!rocket && (!enabled || !services::inventory::slot_matches(items, selected_slot, kind::sword)))
		return false;
	const int selected_mace_slot = services::inventory::find_hotbar_slot(items,
		rocket ? kind::sword : kind::mace, (rocket ? sword_slot : settings_snapshot.preferred_mace_slot) - 1);
	if (selected_mace_slot < 0 || selected_mace_slot == selected_slot || platform::jni_context::clear_exception())
		return false;

	const jint current_age = player.age.get();
	if (platform::jni_context::clear_exception())
		return false;

	old_slot = selected_slot;
	mace_slot = selected_mace_slot;
	const bool switched = local_only
		? services::hotbar::select_local(inventory, mace_slot)
		: services::hotbar::select(player, manager, mace_slot);
	if (!switched)
	{
		if (rocket) services::hotbar::restore_if_owned(player, manager, old_slot, mace_slot);
		old_slot = -1;
		mace_slot = -1;
		return false;
	}

	switched_at = std::chrono::steady_clock::now();
	switch_tick = static_cast<int>(current_age);
	pre_hit = rocket;
	waiting_for_release = true;
	pending_restore_.store(true, std::memory_order_release);
	trigger_world = context.world; trigger_player = player;
	return true;
}

bool modules::mace_swap::prepare_for_synthetic_attack()
{
	mace_swap* instance = active_instance.load(std::memory_order_acquire);
	if (!instance) return false;
	// A manual rocket swap requires a client tick to restore even with Mace Swap off.
	const int sword_slot = instance->tick_hook_active_.load(std::memory_order_acquire) ? auto_pre_hit::preferred_slot() : 0;
	if ((!instance->enabled && !sword_slot) || !platform::jni_context::bind_current_thread())
		return false;
	std::lock_guard lock(instance->state_mutex);
	jni::frame frame{ 128 };
	try
	{
		return instance->prepare_current_thread(true, sword_slot);
	}
	catch (...)
	{
		platform::jni_context::clear_exception();
		return false;
	}
}

void modules::mace_swap::gate_left_click()
{
	// WndProc runs on Minecraft's window/render thread. Update selectedSlot locally
	// so Minecraft's own attackEntity() sends HeldItemChange + Attack on-tick.
	prepare_for_synthetic_attack();
	auto* instance = active_instance.load(std::memory_order_acquire);
	if (instance)
	{
		std::lock_guard lock(instance->state_mutex);
		if (instance->trigger_prepared)
		{
			instance->trigger_prepared = false;
			instance->switched_at = std::chrono::steady_clock::now();
			if (platform::jni_context::bind_current_thread())
			{
				jni::frame frame{ 16 };
				services::game::client_context ctx{};
				if (services::game::capture_client_context(ctx, false, false) && ctx.player)
				{
					const jint age = ctx.player.age.get();
					if (!platform::jni_context::clear_exception())
						instance->switch_tick = static_cast<int>(age);
				}
				platform::jni_context::clear_exception();
			}
		}
	}
}

bool modules::mace_swap::prepare_for_trigger_attack(int sword_slot)
{
    auto* instance = active_instance.load(std::memory_order_acquire);
    if (!instance || !platform::jni_context::bind_current_thread()) return false;
    if (sword_slot > 0) {
        if (auto_pre_hit::preferred_slot() != sword_slot ||
            !instance->tick_hook_active_.load(std::memory_order_acquire)) return false;
    } else if (!instance->enabled) return false;
    std::lock_guard lock(instance->state_mutex);
    jni::frame frame{128};
    try {
        // prepare_current_thread already retained the player/world and original slot.
        if (!instance->prepare_current_thread(false, sword_slot)) return false;
        instance->trigger_prepared = instance->waiting_for_release;
        return instance->trigger_prepared && !platform::jni_context::clear_exception();
    } catch (...) { platform::jni_context::clear_exception(); return false; }
}
int modules::mace_swap::trigger_prepared_slot()
{
    auto* instance = active_instance.load(std::memory_order_acquire);
    if (!instance) return -1;
    std::lock_guard lock(instance->state_mutex);
    if (!instance->trigger_prepared) return -1;
    const bool active = instance->pre_hit ? auto_pre_hit::preferred_slot() > 0 : instance->enabled.load();
    return active ? instance->mace_slot : -1;
}
int modules::mace_swap::starting_slot_if_owned(const maps::ClientPlayerEntity& player,
    const maps::ClientWorld& world, int selected)
{
    auto* instance = active_instance.load(std::memory_order_acquire);
    if (!instance) return -1;
    std::lock_guard lock(instance->state_mutex);
    if ((!instance->enabled && !instance->pre_hit) || !instance->waiting_for_release || selected != instance->mace_slot ||
        !instance->trigger_world || !instance->trigger_player.is_same_object(player) ||
        !instance->trigger_world.is_same_object(world)) return -1;
    return instance->pre_hit ? -2 : instance->old_slot; // Physical rocket click still pending.
}

void modules::mace_swap::finish_trigger_preparation(const maps::ClientPlayerEntity& player,
    const maps::ClientPlayerInteractionManager& manager, bool consumed)
{
    auto* instance = active_instance.load(std::memory_order_acquire);
    if (!instance) return;
    std::lock_guard lock(instance->state_mutex);
    if (!instance->trigger_prepared) return;
    instance->trigger_prepared = false;
    if (consumed && (instance->pre_hit || instance->enabled)) {
        instance->switched_at = std::chrono::steady_clock::now();
        if (player) {
            const jint age = player.age.get();
            if (!platform::jni_context::clear_exception())
                instance->switch_tick = static_cast<int>(age);
        }
        return;
    }
    if (instance->tick_hook_active_.load(std::memory_order_acquire)) {
        instance->switch_tick = -1;
        instance->switched_at = {};
        instance->pending_restore_.store(instance->waiting_for_release, std::memory_order_release);
        return;
    }
    if (player && manager && instance->trigger_player.is_same_object(player))
        services::hotbar::restore_if_owned(player, manager, instance->old_slot, instance->mace_slot);
    instance->clear_lease();
    platform::jni_context::clear_exception();
}

void modules::mace_swap::restore(::cache& cache)
{
	if (trigger_world && (!cache.instance || !cache.player || !trigger_player.is_same_object(cache.player) ||
		!trigger_world.is_same_object(cache.instance.world.get())))
	{
		clear_lease();
		return;
	}
	if (old_slot >= 0 && old_slot <= 8 && cache.player && cache.instance)
	{
		try
		{
			maps::PlayerInventory inventory = cache.player.getInventory();
			maps::ClientPlayerInteractionManager manager = cache.instance.interactionManager.get();
			if (inventory && manager && !platform::jni_context::clear_exception() &&
				inventory.selectedSlot.get() == mace_slot && !platform::jni_context::clear_exception())
				services::hotbar::select(cache.player, manager, old_slot);
		}
		catch (...) { platform::jni_context::clear_exception(); }
	}
	clear_lease();
}

void modules::mace_swap::client_tick()
{
	auto* instance = active_instance.load(std::memory_order_acquire);
	if (!instance || !platform::jni_context::bind_current_thread()) return;
	const auto settings_snapshot = instance->settings_.read();
	std::lock_guard lock(instance->state_mutex);
	if (instance->trigger_prepared || !instance->waiting_for_release)
	{
		instance->pending_restore_.store(false, std::memory_order_release);
		return;
	}
	jni::frame frame{ 64 };
	try
	{
		services::game::client_context ctx{};
		if (!services::game::capture_client_context(ctx, true, true) || !ctx.player || !ctx.world ||
			!instance->trigger_world || !instance->trigger_player.is_same_object(ctx.player) ||
			!instance->trigger_world.is_same_object(ctx.world))
		{
			instance->clear_lease();
			return;
		}
		const jint raw_age = ctx.player.age.get();
		if (platform::jni_context::clear_exception())
		{
			instance->clear_lease();
			return;
		}
		const int current_tick = static_cast<int>(raw_age);
		const auto now = std::chrono::steady_clock::now();
		const bool stuck_timeout = instance->switched_at.time_since_epoch().count() != 0 &&
			(now - instance->switched_at >= std::chrono::milliseconds(250));
		if (instance->switch_tick >= 0 && current_tick <= instance->switch_tick && !stuck_timeout)
			return;

		const HWND window = gui::get_window();
		const bool abort_now = (!instance->pre_hit && !instance->enabled) || !window || GetForegroundWindow() != window ||
			gui::draw || static_cast<bool>(ctx.screen);
		const int delay_ms = instance->pre_hit ? 0 : std::clamp(settings_snapshot.return_delay, 0, 75);
		const bool delay_elapsed = instance->switch_tick < 0 ||
			(now - instance->switched_at >= std::chrono::milliseconds(delay_ms));
		if (abort_now || delay_elapsed || stuck_timeout)
		{
			services::hotbar::restore_if_owned(ctx.player, ctx.interaction, instance->old_slot, instance->mace_slot);
			instance->clear_lease();
		}
	}
	catch (...)
	{
		platform::jni_context::clear_exception();
		instance->clear_lease();
	}
}

bool modules::mace_swap::has_pending_render_cleanup() const
{
	// The GUI skips disabled modules unless they request a render callback.
	// Keep the shared tick hook alive for manual pre-hits, then release it.
	return tick_hook_active_.load(std::memory_order_acquire) ||
		pending_restore_.load(std::memory_order_acquire) || auto_pre_hit::preferred_slot() > 0;
}

void modules::mace_swap::render_overlay()
{
	const bool active = enabled || auto_pre_hit::preferred_slot() > 0 || pending_restore_.load(std::memory_order_acquire);
	const bool hooked = services::game::world_bridge::set_mace_swap_active(active);
	tick_hook_active_.store(hooked, std::memory_order_release);
}

void modules::mace_swap::on_render_shutdown()
{
	services::game::world_bridge::set_mace_swap_active(false);
	tick_hook_active_.store(false, std::memory_order_release);
	std::lock_guard lock(state_mutex);
	clear_lease();
}

void modules::mace_swap::run(::cache& cache)
{
	if (tick_hook_active_.load(std::memory_order_acquire))
		return;
    auto settings_snapshot = settings_.read();
	std::lock_guard lock(state_mutex);
	if (trigger_prepared) return;
	if (!waiting_for_release)
		return;

	int current_tick = -1;
	if (cache.player)
	{
		current_tick = static_cast<int>(cache.player.age.get());
		if (platform::jni_context::clear_exception()) current_tick = -1;
	}
	const auto now = std::chrono::steady_clock::now();
	const bool stuck_timeout = now - switched_at >= std::chrono::milliseconds(250);
	if (switch_tick >= 0 && current_tick >= 0 && current_tick <= switch_tick && !stuck_timeout)
		return;

	const int delay_ms = std::clamp(settings_snapshot.return_delay, 0, 75);
	const bool delay_elapsed = switch_tick < 0 || now - switched_at >= std::chrono::milliseconds(delay_ms);
	const HWND window = gui::get_window();
	if (!cache.is_valid() || !window || GetForegroundWindow() != window || gui::draw ||
		delay_elapsed || stuck_timeout)
		restore(cache);
}

void modules::mace_swap::on_disable(::cache& cache)
{
	std::lock_guard lock(state_mutex);
	if (trigger_prepared) return;
	if (tick_hook_active_.load(std::memory_order_acquire))
	{
		if (waiting_for_release)
			pending_restore_.store(true, std::memory_order_release);
		return;
	}
	restore(cache);
}

void modules::mace_swap::render_options()
{
    gui::settings::render(settings_, module_settings::mace_swap::schema());
}
