#include "elytra_swapper.hpp"
#include "gear_policy.hpp"
#include "../../services/game/inventory_bridge.hpp"
#include "../../services/game/client_bridge.hpp"
#include "../../services/input/input_service.hpp"
#include "../../ui/settings_renderer.hpp"
#include "../../cache/cache.hpp"
#include "../../platform/jni/jni_context.hpp"
#include "../ui_redirect.hpp"
#include <algorithm>
#include <chrono>
#include <cmath>
#include <string>

#include <imgui/imgui.h>

#include "../../gui/gui.hpp"


namespace
{
	using steady_clock = std::chrono::steady_clock;
	constexpr int chest_armor_screen_slot = 6;

	bool key_held(unsigned vk)
	{
		return services::input::physical_key_down(vk) || ((GetAsyncKeyState(static_cast<int>(vk)) & 0x8000) != 0);
	}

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
						constexpr unsigned buttons[]{ VK_LBUTTON, VK_RBUTTON, VK_MBUTTON, VK_XBUTTON1, VK_XBUTTON2 };
						const bool down = key_held(buttons[code]);
						if (!platform::jni_context::clear_exception()) return down;
					}
				}
			}
			platform::jni_context::clear_exception();
		}
		return key_held(fallback_vk);
	}
bool stack_matches_mode(const maps::ItemStack& stack, int mode)
	{
		if (!stack || stack.isEmpty.call() == JNI_TRUE || platform::jni_context::clear_exception())
			return false;
		maps::Item item = stack.item.get();
		if (!item || platform::jni_context::clear_exception())
			return false;

		maps::String translation = item.getTranslationKey.call();
		const std::string key = translation && !platform::jni_context::clear_exception()
			? translation.to_string()
			: std::string{};
		platform::jni_context::clear_exception();
        return modules::gear_logic::matches(key, mode);
	}

	int screen_slot_from_inventory_slot(int inventory_slot)
	{
		if (inventory_slot >= 9 && inventory_slot < 36)
			return inventory_slot;
		if (inventory_slot >= 0 && inventory_slot < 9)
			return 36 + inventory_slot;
		return -1;
	}

	int find_target_slot(const maps::DefaultedList& inventory, int target_mode, bool use_hotbar)
	{
		for (int slot = 9; slot < 36; ++slot)
		{
			maps::Object object = inventory.get.call(slot);
			if (object && !platform::jni_context::clear_exception() &&
				stack_matches_mode(maps::ItemStack(object.object_instance, false), target_mode))
				return slot;
		}

		if (use_hotbar)
		{
			for (int slot = 0; slot < 9; ++slot)
			{
				maps::Object object = inventory.get.call(slot);
				if (object && !platform::jni_context::clear_exception() &&
					stack_matches_mode(maps::ItemStack(object.object_instance, false), target_mode))
					return slot;
			}
		}
		return -1;
	}

	bool click_slot(const maps::MinecraftClient& instance,
		const maps::ClientPlayerEntity& player,
		const maps::ScreenHandler& handler,
		int slot)
	{
		maps::ClientPlayerInteractionManager manager = instance.interactionManager.get();
		maps::SlotActionType pickup = maps::SlotActionType{}.PICKUP.get();
		if (!manager || !pickup || platform::jni_context::clear_exception())
			return false;
		if (player && player.isSprinting.call() == JNI_TRUE && !platform::jni_context::clear_exception())
			player.setSprinting.call(JNI_FALSE);
		platform::jni_context::clear_exception();
		manager.clickSlot.call(handler.syncId.get(), slot, 0, pickup, player.toPlayerEntity());
		return !platform::jni_context::clear_exception();
	}
	void apply_native_movement_stop(
		bool& movement_stopped,
		const maps::MinecraftClient& instance,
		const maps::ClientPlayerEntity& player)
	{
		if (!instance || !player) return;
		movement_stopped = true;
		if (auto options = instance.options.get(); options && !platform::jni_context::clear_exception())
		{
			const maps::KeyBinding keys[6]{
				options.forwardKey.get(), options.backKey.get(),
				options.leftKey.get(), options.rightKey.get(),
				options.jumpKey.get(), options.sneakKey.get(),
			};
			for (const auto& binding : keys)
			{
				if (binding && binding.setPressed.is_valid())
					binding.setPressed.call(JNI_FALSE);
			}
			platform::jni_context::clear_exception();
		}
		if (player.isSprinting.is_valid() && player.setSprinting.is_valid() &&
			player.isSprinting.call() == JNI_TRUE && !platform::jni_context::clear_exception())
		{
			player.setSprinting.call(JNI_FALSE);
		}
		platform::jni_context::clear_exception();
	}
}

void modules::elytra_swapper::release_movement_stop(bool restore_vanilla)
{
	if (!movement_stopped_) return;
	movement_stopped_ = false;
	services::game::client_bridge::set_inventory_busy(false);
	if (!jni::get_env()) return;
	const HWND window = gui::get_window();
	const bool allow_restore = restore_vanilla && window && GetForegroundWindow() == window &&
		!gui::draw && !gui::loader_visible && !gui::should_unload;

	if constexpr (mc::target.build_id == 12111)
	{
		services::game::client_bridge::release_walk(allow_restore);
		return;
	}

	if (!allow_restore) return;

	try
	{
		jni::frame frame{ 32 };
		maps::MinecraftClient instance = maps::MinecraftClient{}.instance.get();
		if (!instance || platform::jni_context::clear_exception()) return;
		maps::Screen screen = instance.currentScreen.get();
		if (screen || platform::jni_context::clear_exception()) return;
		maps::GameOptions options = instance.options.get();
		if (!options || platform::jni_context::clear_exception()) return;

		const maps::KeyBinding keys[6]{
			options.forwardKey.get(), options.backKey.get(),
			options.leftKey.get(), options.rightKey.get(),
			options.jumpKey.get(), options.sneakKey.get(),
		};
		constexpr unsigned fallbacks[6]{ 'W', 'S', 'A', 'D', VK_SPACE, VK_LSHIFT };
		for (int i = 0; i < 6; ++i)
		{
			if (keys[i] && keys[i].setPressed.is_valid() && binding_held(keys[i], fallbacks[i]))
				keys[i].setPressed.call(JNI_TRUE);
		}
		platform::jni_context::clear_exception();
	}
	catch (...)
	{
		platform::jni_context::clear_exception();
	}
}

void modules::elytra_swapper::finish()
{
	release_movement_stop();
	current_state = state::idle;
	source_screen_slot = -1;
	next_action = {};
	enabled = false;
	services::game::client_bridge::set_inventory_busy(false);
}

void modules::elytra_swapper::run(::cache&)
{
	// Inventory interaction is performed from render_overlay(), which runs on
	// Minecraft's render/client thread. The module worker remains read-only.
}

void modules::elytra_swapper::render_overlay()
{
	const auto settings_snapshot = settings_.read();
	if (!platform::jni_context::bind_current_thread())
		return;
    if (reset_requested_.exchange(false, std::memory_order_acq_rel) || !enabled) {
        release_movement_stop(false);
        current_state = state::idle; source_screen_slot = -1; next_action = {};
        if constexpr (mc::target.build_id == 12111)
            services::game::inventory_bridge::cancel(services::game::inventory_bridge::feature::elytra);
        if (!enabled) return;
    }

	try
	{
		jni::frame frame{ 80 };
        namespace bridge = services::game::inventory_bridge;
        bridge::snapshot observed;
        const auto backend = bridge::capture(bridge::feature::elytra, settings_snapshot.work_without_inventory, observed);
        if (backend != services::game::hybrid::result::native_fallback) {
            const auto stop = [&] { bridge::cancel(bridge::feature::elytra); finish(); };
            if (backend != services::game::hybrid::result::ready) { stop(); return; }
            if (observed.stage == -2 && current_state == state::idle) return; // Armed until inventory opens.
            const int expected = current_state == state::idle ? 0 : current_state == state::pickup_source ? 1 :
                current_state == state::pickup_chest ? 2 : 3;
            if (observed.stage != expected) { stop(); return; }

            auto stop_player_now = [&]() {
                if (!settings_snapshot.stop_movement) return;
                // Reuse Inv Walk's exact ClientBridge action stop (keys, sprint, input vector/flags & packets).
                if (services::game::client_bridge::stop_movement_action())
                    movement_stopped_ = true;
            };

            if (current_state == state::pickup_source || current_state == state::pickup_chest)
                stop_player_now();

            if (current_state == state::idle) {
                if (!observed.cursor_empty || gear_logic::matches(observed.keys[38], settings_snapshot.target_mode)) { stop(); return; }
                const int source = gear_logic::choose_swap(observed.keys, settings_snapshot.target_mode, settings_snapshot.use_hotbar);
                source_screen_slot = gear_logic::screen_slot(source);
                if (source < 0) { stop(); return; }
                services::game::client_bridge::set_inventory_busy(true);
                stop_player_now();
                if (!bridge::act(observed, source_screen_slot, 6, 0, settings_snapshot.work_without_inventory)) { stop(); return; }
                current_state = state::pickup_source;
                next_action = steady_clock::now() + std::chrono::milliseconds(std::clamp(settings_snapshot.swap_delay_ms, 20, 300));
                return;
            }
            if (steady_clock::now() < next_action) return;
            if (current_state == state::return_old) { stop(); return; }
            if (!bridge::act(observed, source_screen_slot, 6, expected, settings_snapshot.work_without_inventory)) { stop(); return; }
            current_state = current_state == state::pickup_source ? state::pickup_chest : state::return_old;
            if (current_state == state::return_old)
                release_movement_stop(); // Swap clicks finished and target piece is equipped; allow movement immediately.
            next_action = steady_clock::now() + std::chrono::milliseconds(current_state == state::return_old ? 40 :
                std::clamp(settings_snapshot.swap_delay_ms, 20, 300));
            return;
        }
		maps::MinecraftClient instance = maps::MinecraftClient{}.instance.get();
		maps::ClientPlayerEntity player = instance ? instance.player.get() : maps::ClientPlayerEntity{};
		if (!instance || !player || platform::jni_context::clear_exception())
		{
			finish();
			return;
		}

		maps::Screen screen = instance.currentScreen.get();
		if (platform::jni_context::clear_exception())
		{
			finish();
			return;
		}
		// The player's own ScreenHandler exists with the inventory GUI closed.
		// Other open screens have a different slot layout and are always rejected.
		if (!screen && !settings_snapshot.work_without_inventory)
			return; // Keep the one-shot armed until the inventory is opened.
		if ((screen && !screen.is_instance_of<maps::InventoryScreen>()) || platform::jni_context::clear_exception())
		{
			platform::jni_context::clear_exception();
			finish();
			return;
		}

		maps::ScreenHandler handler = player.currentScreenHandler.get();
		maps::PlayerInventory inventory = player.getInventory.call();
		if (!handler || !inventory || platform::jni_context::clear_exception())
		{
			finish();
			return;
		}

		if (settings_snapshot.stop_movement &&
			(current_state == state::pickup_source || current_state == state::pickup_chest))
		{
			apply_native_movement_stop(movement_stopped_, instance, player);
		}

		if (current_state == state::idle)
		{
			maps::ItemStack cursor = handler.getCursorStack.call();
			maps::DefaultedList main = inventory.main.get();
			if (!cursor || !main || platform::jni_context::clear_exception() ||
				cursor.isEmpty.call() != JNI_TRUE || platform::jni_context::clear_exception())
			{
				finish();
				return;
			}

			// PlayerInventory armor index 2 is the chest equipment slot.
			maps::ItemStack chest_object = inventory.armor_stack(2);
			if (chest_object && !platform::jni_context::clear_exception() &&
				stack_matches_mode(maps::ItemStack(chest_object.object_instance, false), settings_snapshot.target_mode))
			{
				finish();
				return;
			}

			const int inventory_slot = find_target_slot(main, settings_snapshot.target_mode, settings_snapshot.use_hotbar);
			source_screen_slot = screen_slot_from_inventory_slot(inventory_slot);
			if (source_screen_slot < 0)
			{
				finish();
				return;
			}
			if (settings_snapshot.stop_movement)
				apply_native_movement_stop(movement_stopped_, instance, player);
			if (!click_slot(instance, player, handler, source_screen_slot))
			{
				finish();
				return;
			}
			current_state = state::pickup_source;
			next_action = steady_clock::now() + std::chrono::milliseconds(
				std::clamp(settings_snapshot.swap_delay_ms, 20, 300));
			return;
		}

		if (steady_clock::now() < next_action)
			return;

		if (current_state == state::pickup_source)
		{
			if (!click_slot(instance, player, handler, chest_armor_screen_slot))
			{
				finish();
				return;
			}
			current_state = state::pickup_chest;
			next_action = steady_clock::now() + std::chrono::milliseconds(
				std::clamp(settings_snapshot.swap_delay_ms, 20, 300));
			return;
		}

		if (current_state == state::pickup_chest)
		{
			if (!click_slot(instance, player, handler, source_screen_slot))
			{
				finish();
				return;
			}
			current_state = state::return_old;
			release_movement_stop();
			next_action = steady_clock::now() + std::chrono::milliseconds(40);
			return;
		}

		if (current_state == state::return_old)
			finish();
	}
	catch (...)
	{
		platform::jni_context::clear_exception();
		finish();
	}
}

void modules::elytra_swapper::on_disable(::cache&)
{
    services::game::client_bridge::set_inventory_busy(false);
    reset_requested_.store(true, std::memory_order_release);
    if constexpr (mc::target.build_id == 12111) return;
	current_state = state::idle;
	source_screen_slot = -1;
	next_action = {};
}

void modules::elytra_swapper::on_render_shutdown()
{
    if (platform::jni_context::bind_current_thread())
        release_movement_stop(false);
    if constexpr (mc::target.build_id == 12111) {
        services::game::inventory_bridge::cancel(services::game::inventory_bridge::feature::elytra);
        current_state = state::idle; source_screen_slot = -1; next_action = {};
    }
}

void modules::elytra_swapper::render_options()
{
	gui::settings::render(settings_, module_settings::elytra_swapper::schema());
}
