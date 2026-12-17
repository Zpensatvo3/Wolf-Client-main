#ifndef NOMINMAX
#define NOMINMAX
#endif

#include <Windows.h>
#include "../../cache/cache.hpp"
#include "../../platform/jni/jni_context.hpp"
#include <algorithm>
#include <imgui/imgui.h>

#include "mouse_tweaks.hpp"
#include "../../services/game/inventory_bridge.hpp"
#include "../../services/input/input_service.hpp"
#include "../../ui/settings_renderer.hpp"
#include "../ui_redirect.hpp"
#include "../../gui/gui.hpp"

namespace
{
	struct mouse_tweaks_state
	{
		jobject screen = nullptr;
		jobject rmb_original_slot = nullptr;
		int rmb_slot = -1;
		int lmb_slot = -1;
		bool rmb_drag_active = false;
		bool lmb_drag_active = false;
		bool rmb_left_original_slot = false;
		bool last_rmb_down = false;
		bool last_lmb_down = false;
		bool cursor_was_empty = true;
		bool cursor_state_known = false;
	};

	mouse_tweaks_state state{};

	void release_global(JNIEnv* env, jobject& ref)
	{
		if (ref && env) env->DeleteGlobalRef(ref);
		ref = nullptr;
	}

	void reset_state(bool release_screen)
	{
		JNIEnv* env = jni::get_env();
		if (release_screen) release_global(env, state.screen);
		release_global(env, state.rmb_original_slot);

		state.rmb_slot = -1;
		state.lmb_slot = -1;
		state.rmb_drag_active = false;
		state.lmb_drag_active = false;
		state.rmb_left_original_slot = false;
		state.last_rmb_down = false;
		state.last_lmb_down = false;
		state.cursor_was_empty = true;
		state.cursor_state_known = false;
	}

	bool track_screen(jobject screen)
	{
		JNIEnv* env = jni::get_env();
		if (!env || !screen) return false;

		if (state.screen && env->IsSameObject(state.screen, screen) == JNI_TRUE)
			return true;

		reset_state(true);
		state.screen = env->NewGlobalRef(screen);
		return state.screen && !platform::jni_context::clear_exception();
	}

	void cache_rmb_original_slot(JNIEnv* env, jobject slot)
	{
		release_global(env, state.rmb_original_slot);
		if (env && slot)
		{
			state.rmb_original_slot = env->NewGlobalRef(slot);
			platform::jni_context::clear_exception();
		}
	}

	bool get_cursor_stack(
		const maps::ScreenHandler& handler,
		maps::ItemStack& stack,
		bool& empty)
	{
		stack = handler.getCursorStack.call();
		if (!stack || platform::jni_context::clear_exception())
		{
			empty = true;
			return false;
		}

		empty = stack.isEmpty.call() == JNI_TRUE;
		return !platform::jni_context::clear_exception();
	}

	bool slot_has_item(const maps::Slot& slot)
	{
		if (!slot || slot.isEnabled.call() != JNI_TRUE || platform::jni_context::clear_exception())
			return false;

		const bool has_stack = slot.hasStack.call() == JNI_TRUE;
		return !platform::jni_context::clear_exception() && has_stack;
	}

	bool can_insert_one(const maps::Slot& slot, const maps::ItemStack& cursor_stack)
	{
		if (!slot || !cursor_stack ||
			slot.isEnabled.call() != JNI_TRUE ||
			slot.canInsert.call(cursor_stack) != JNI_TRUE ||
			platform::jni_context::clear_exception())
		{
			return false;
		}

		maps::ItemStack target_stack = slot.getStack.call();
		if (!target_stack || platform::jni_context::clear_exception())
			return false;

		if (target_stack.isEmpty.call() == JNI_TRUE)
			return !platform::jni_context::clear_exception();

		if (platform::jni_context::clear_exception() ||
			cursor_stack.areItemsAndComponentsEqual.call(cursor_stack, target_stack) != JNI_TRUE ||
			platform::jni_context::clear_exception())
		{
			return false;
		}

		const int slot_limit = slot.getMaxItemCount.call(cursor_stack);
		const int item_limit = cursor_stack.getMaxCount.call();
		const int current_count = target_stack.getCount.call();
		if (platform::jni_context::clear_exception())
			return false;

		return current_count < (std::min)(slot_limit, item_limit);
	}

	bool stacks_are_compatible(
		const maps::ItemStack& first,
		const maps::ItemStack& second)
	{
		if (!first || !second)
			return false;
		const bool first_empty = first.isEmpty.call() == JNI_TRUE;
		const bool second_empty = second.isEmpty.call() == JNI_TRUE;
		if (platform::jni_context::clear_exception())
			return false;
		if (first_empty || second_empty)
			return true;
		return first.areItemsAndComponentsEqual.call(first, second) == JNI_TRUE &&
			!platform::jni_context::clear_exception();
	}

	bool can_merge_entire_stack(
		const maps::Slot& slot,
		const maps::ItemStack& cursor_stack,
		bool& crafting_output)
	{
		crafting_output = false;
		if (!slot || !cursor_stack || slot.isEnabled.call() != JNI_TRUE ||
			platform::jni_context::clear_exception())
			return false;

		maps::ItemStack target_stack = slot.getStack.call();
		if (!target_stack || platform::jni_context::clear_exception() ||
			target_stack.isEmpty.call() == JNI_TRUE || platform::jni_context::clear_exception() ||
			!stacks_are_compatible(target_stack, cursor_stack))
			return false;

		const int cursor_count = cursor_stack.getCount.call();
		const int target_count = target_stack.getCount.call();
		const int cursor_limit = cursor_stack.getMaxCount.call();
		if (platform::jni_context::clear_exception() || cursor_count <= 0 || target_count <= 0 ||
			cursor_count + target_count > cursor_limit)
			return false;

		// Output slots reject insertion. They need only the first pickup click;
		// regular inventory slots use a second click to put the merged stack back
		// onto the cursor, matching Mouse Tweaks' LMB-with-item behavior.
		crafting_output = slot.canInsert.call(cursor_stack) != JNI_TRUE;
		platform::jni_context::clear_exception();
		return true;
	}

	bool is_creative_restricted_slot(JNIEnv* env, jobject screen, const maps::Slot& slot)
	{
		if (!env || !screen || !slot) return false;
		static jclass creative_cls = nullptr;
		static jfieldID delete_slot_field = nullptr;
		static jfieldID catalog_inv_field = nullptr;
		static bool resolved = false;
		if (!resolved)
		{
			resolved = true;
			creative_cls = jni::get_cached_jclass<maps::CreativeInventoryScreen>();
			if (creative_cls)
			{
				delete_slot_field = env->GetFieldID(creative_cls, "field_2889", "Lnet/minecraft/class_1735;");
				platform::jni_context::clear_exception();
				catalog_inv_field = env->GetStaticFieldID(creative_cls, "field_2895", "Lnet/minecraft/class_1277;");
				platform::jni_context::clear_exception();
			}
		}
		if (delete_slot_field)
		{
			jobject del = env->GetObjectField(screen, delete_slot_field);
			platform::jni_context::clear_exception();
			if (del)
			{
				const bool same = env->IsSameObject(del, slot.object_instance) == JNI_TRUE;
				env->DeleteLocalRef(del);
				if (same) return true;
			}
		}
		if (catalog_inv_field && creative_cls)
		{
			jobject cat = env->GetStaticObjectField(creative_cls, catalog_inv_field);
			platform::jni_context::clear_exception();
			if (cat)
			{
				maps::Inventory slot_inv = slot.inventory.get();
				const bool same = !platform::jni_context::clear_exception() && slot_inv &&
					env->IsSameObject(cat, slot_inv.object_instance) == JNI_TRUE;
				env->DeleteLocalRef(cat);
				if (same) return true;
			}
		}
		return false;
	}

	jclass find_optional_global_class(JNIEnv* env, const char* name)
	{
		if (!env || !name) return nullptr;
		jclass local = jni::_custom_find_class ? jni::_custom_find_class(name) : env->FindClass(name);
		if (platform::jni_context::clear_exception() || !local) return nullptr;
		auto global = static_cast<jclass>(env->NewGlobalRef(local));
		env->DeleteLocalRef(local);
		if (platform::jni_context::clear_exception() || !global) return nullptr;
		{
			std::lock_guard lock{ jni::_refs_to_delete_mutex };
			jni::_refs_to_delete.push_back(global);
		}
		return global;
	}

	bool is_armor_slot(
		JNIEnv* env,
		const maps::PlayerEntity& player,
		const maps::ScreenHandler& handler,
		const maps::Slot& slot,
		bool is_creative)
	{
		if (!env || !player || !slot) return false;
		static jclass player_handler_cls = nullptr;
		static jclass armor_slot_cls = nullptr;
		static jclass creative_slot_cls = nullptr;
		static jfieldID creative_inner_slot_field = nullptr;
		static bool resolved = false;
		if (!resolved)
		{
			resolved = true;
			player_handler_cls = find_optional_global_class(env, "net/minecraft/class_1723");
			armor_slot_cls = find_optional_global_class(env, "net/minecraft/class_9775");
			creative_slot_cls = find_optional_global_class(env, "net/minecraft/class_481$class_484");
			if (creative_slot_cls)
			{
				creative_inner_slot_field = env->GetFieldID(
					creative_slot_cls, "field_2898", "Lnet/minecraft/class_1735;");
				platform::jni_context::clear_exception();
			}
		}

		jobject effective_obj = slot.object_instance;
		jobject owned_inner = nullptr;
		bool unwrapped_creative = false;
		if (is_creative && creative_slot_cls &&
			env->IsInstanceOf(slot.object_instance, creative_slot_cls) == JNI_TRUE &&
			!platform::jni_context::clear_exception())
		{
			if (creative_inner_slot_field)
			{
				owned_inner = env->GetObjectField(slot.object_instance, creative_inner_slot_field);
				if (!platform::jni_context::clear_exception() && owned_inner)
				{
					effective_obj = owned_inner;
					unwrapped_creative = true;
				}
			}
			else
			{
				const int idx = slot.index.get();
				return !platform::jni_context::clear_exception() && idx >= 5 && idx <= 8;
			}
		}
		platform::jni_context::clear_exception();

		bool armor = false;
		if (armor_slot_cls && env->IsInstanceOf(effective_obj, armor_slot_cls) == JNI_TRUE &&
			!platform::jni_context::clear_exception())
		{
			armor = true;
		}
		if (!armor)
		{
			maps::Slot effective(effective_obj, false);
			if (unwrapped_creative ||
				(handler && player_handler_cls &&
					env->IsInstanceOf(handler.object_instance, player_handler_cls) == JNI_TRUE &&
					!platform::jni_context::clear_exception()))
			{
				const int raw_id = effective.id.get();
				if (!platform::jni_context::clear_exception() && raw_id >= 5 && raw_id <= 8)
					armor = true;
			}
			if (!armor)
			{
				maps::PlayerInventory player_inv = player.getInventory.call();
				maps::Inventory slot_inv = effective.inventory.get();
				if (!platform::jni_context::clear_exception() && player_inv && slot_inv &&
					env->IsSameObject(player_inv.object_instance, slot_inv.object_instance) == JNI_TRUE)
				{
					const int idx = effective.index.get();
					if (!platform::jni_context::clear_exception() && idx >= 36 && idx <= 39)
						armor = true;
				}
			}
		}
		platform::jni_context::clear_exception();
		if (owned_inner) env->DeleteLocalRef(owned_inner);
		return armor;
	}

	bool is_slot_restricted(
		JNIEnv* env,
		const maps::PlayerEntity& player,
		jobject screen,
		const maps::ScreenHandler& handler,
		const maps::Slot& slot,
		bool is_creative,
		bool allow_armor_slots)
	{
		return is_creative_restricted_slot(env, screen, slot) ||
			(!allow_armor_slots && is_armor_slot(env, player, handler, slot, is_creative));
	}

	int resolve_slot_index(JNIEnv* env, const maps::ScreenHandler& handler, const maps::Slot& slot, bool is_creative)
	{
		if (!env || !handler || !slot) return -1;
		const int raw_id = slot.id.get();
		if (platform::jni_context::clear_exception()) return -1;
		if (!is_creative) return raw_id;

		maps::DefaultedList slot_list = handler.slots.get();
		if (!slot_list || platform::jni_context::clear_exception()) return raw_id;
		auto arr = slot_list.toArray.call();
		if (!arr || platform::jni_context::clear_exception()) return raw_id;
		const jint count = arr.get_length();
		if (platform::jni_context::clear_exception() || count <= 0 || count > 4096) return raw_id;
		auto raw_arr = static_cast<jobjectArray>(arr.object_instance);
		if (raw_id >= 0 && raw_id < count)
		{
			jobject entry = env->GetObjectArrayElement(raw_arr, raw_id);
			if (!platform::jni_context::clear_exception() && entry)
			{
				const bool same = env->IsSameObject(entry, slot.object_instance) == JNI_TRUE;
				env->DeleteLocalRef(entry);
				if (same) return raw_id;
			}
		}
		// CreativeInventoryScreen appends CreativeSlot wrappers directly to handler.slots
		// without calling addSlot(), so slot.id stays 0 on the survival inventory tab.
		for (jint i = 0; i < count; ++i)
		{
			jobject entry = env->GetObjectArrayElement(raw_arr, i);
			if (platform::jni_context::clear_exception()) return -1;
			if (entry)
			{
				const bool same = env->IsSameObject(entry, slot.object_instance) == JNI_TRUE;
				env->DeleteLocalRef(entry);
				if (same) return static_cast<int>(i);
			}
		}
		return -1;
	}

	bool click_slot(
		JNIEnv* env,
		const maps::HandledScreen& screen,
		bool is_creative,
		bool allow_armor_slots,
		const maps::ClientPlayerInteractionManager& interaction_manager,
		const maps::ScreenHandler& handler,
		const maps::PlayerEntity& player,
		const maps::Slot& slot_obj,
		int slot_id,
		int button,
		const maps::SlotActionType& action_type)
	{
		if (!env || !interaction_manager || !handler || !player || !action_type || slot_id < 0)
			return false;

		if (slot_obj && is_slot_restricted(env, player, screen ? screen.object_instance : nullptr,
			handler, slot_obj, is_creative, allow_armor_slots))
			return false;

		if (is_creative && screen && slot_obj)
		{
			static jmethodID on_mouse_click = nullptr;
			static bool resolved = false;
			if (!resolved)
			{
				resolved = true;
				if (jclass handled_cls = jni::get_cached_jclass<maps::HandledScreen>())
				{
					on_mouse_click = env->GetMethodID(handled_cls, "method_2383",
						"(Lnet/minecraft/class_1735;IILnet/minecraft/class_1713;)V");
					platform::jni_context::clear_exception();
				}
			}
			if (on_mouse_click)
			{
				const jint raw_id = slot_obj.id.get();
				if (platform::jni_context::clear_exception()) return false;
				env->CallVoidMethod(screen.object_instance, on_mouse_click,
					slot_obj.object_instance, raw_id, static_cast<jint>(button), action_type.object_instance);
				return !platform::jni_context::clear_exception();
			}
		}

		interaction_manager.clickSlot.call(
			handler.syncId.get(),
			static_cast<jint>(slot_id),
			static_cast<jint>(button),
			action_type,
			player);

		return !platform::jni_context::clear_exception();
	}

	void tick_native(const module_settings::mouse_tweaks& settings_snapshot)
	{
		const HWND window = gui::get_window();
		if (gui::draw || gui::loader_visible || gui::should_unload ||
			!window || GetForegroundWindow() != window ||
			!platform::jni_context::bind_current_thread())
		{
			reset_state(true);
			return;
		}

		JNIEnv* env = jni::get_env();
		if (!env)
		{
			reset_state(true);
			return;
		}

		try
		{
			jni::frame frame{ 64 };

			maps::MinecraftClient client = maps::MinecraftClient{}.instance.get();
			if (!client || platform::jni_context::clear_exception())
			{
				reset_state(true);
				return;
			}

			maps::ClientPlayerEntity local_player = client.player.get();
			maps::ClientWorld world = client.world.get();
			maps::Screen current_screen = client.currentScreen.get();
			if (!local_player || !world || !current_screen || platform::jni_context::clear_exception() ||
				!current_screen.is_instance_of<maps::HandledScreen>())
			{
				platform::jni_context::clear_exception();
				reset_state(true);
				return;
			}

			if (!track_screen(current_screen.object_instance))
			{
				reset_state(true);
				return;
			}

			maps::HandledScreen screen(current_screen.object_instance, false);
			const bool is_creative = current_screen.is_instance_of<maps::CreativeInventoryScreen>();
			platform::jni_context::clear_exception();
			maps::ScreenHandler handler = screen.handler.get();
			maps::Slot focused_slot = screen.focusedSlot.get();
			if (!handler || platform::jni_context::clear_exception())
			{
				reset_state(false);
				return;
			}

			int focused_slot_id = -1;
			if (focused_slot)
			{
				focused_slot_id = resolve_slot_index(env, handler, focused_slot, is_creative);
				if (platform::jni_context::clear_exception())
				{
					reset_state(false);
					return;
				}
			}

			maps::ItemStack cursor_stack;
			bool cursor_empty = true;
			if (!get_cursor_stack(handler, cursor_stack, cursor_empty))
			{
				reset_state(false);
				return;
			}

			const bool rmb_down = services::input::physical_button_down(services::input::mouse_button::right);
			const bool lmb_down = services::input::physical_button_down(services::input::mouse_button::left);
			const bool shift_down = services::input::physical_key_down(VK_LSHIFT) ||
				services::input::physical_key_down(VK_RSHIFT);
			if (!state.cursor_state_known)
			{
				state.cursor_was_empty = cursor_empty;
				state.last_rmb_down = rmb_down;
				state.last_lmb_down = lmb_down;
				state.cursor_state_known = true;
			}
			const bool rmb_pressed = rmb_down && !state.last_rmb_down;
			const bool lmb_pressed = lmb_down && !state.last_lmb_down;

			// RMB tweak only starts if an item was already held before pressing RMB.
			// This preserves vanilla's half-stack pickup when RMB starts on an item.
			if (!settings_snapshot.right_click_tweak || !rmb_down)
			{
				state.rmb_drag_active = false;
				state.rmb_slot = -1;
				state.rmb_left_original_slot = false;
				release_global(env, state.rmb_original_slot);
			}
			else if (rmb_pressed && !state.cursor_was_empty)
			{
				state.rmb_drag_active = true;
				state.rmb_slot = focused_slot_id;
				state.rmb_left_original_slot = false;
				cache_rmb_original_slot(env, focused_slot ? focused_slot.object_instance : nullptr);
			}

			// LMB tweak starts only when the cursor was empty before the initial click.
			// Once vanilla picks that stack up, dragging can collect compatible stacks.
			if ((!settings_snapshot.left_click_with_item && !settings_snapshot.left_click_without_item) || !lmb_down)
			{
				state.lmb_drag_active = false;
				state.lmb_slot = -1;
			}
			else if (lmb_pressed && state.cursor_was_empty)
			{
				state.lmb_drag_active = true;
				state.lmb_slot = focused_slot_id;
			}

			maps::ClientPlayerInteractionManager interaction_manager =
				client.interactionManager.get();
			maps::PlayerEntity player = local_player.toPlayerEntity();
			if (!interaction_manager || !player || platform::jni_context::clear_exception())
			{
				reset_state(false);
				return;
			}

			maps::SlotActionType action_types{};

			// Ignore -1 gaps between slot borders so tiny cursor jitter cannot
			// double-place or re-click the same slot; deliberate revisits still work.
			if (state.rmb_drag_active && focused_slot_id >= 0 && focused_slot_id != state.rmb_slot)
			{
				if (!state.rmb_left_original_slot)
				{
					state.rmb_left_original_slot = true;
					if (state.rmb_slot >= 0 && !cursor_empty && state.rmb_original_slot)
					{
						maps::Slot original_slot(state.rmb_original_slot, false);
						if (!is_slot_restricted(env, player, screen.object_instance, handler, original_slot,
								is_creative, settings_snapshot.allow_armor_slots) &&
							can_insert_one(original_slot, cursor_stack))
						{
							maps::SlotActionType pickup = action_types.PICKUP.get();
							click_slot(env, screen, is_creative, settings_snapshot.allow_armor_slots,
								interaction_manager, handler, player, original_slot, state.rmb_slot, 1, pickup);
						}
					}
					release_global(env, state.rmb_original_slot);
				}

				state.rmb_slot = focused_slot_id;
				if (get_cursor_stack(handler, cursor_stack, cursor_empty) && !cursor_empty &&
					focused_slot && !is_slot_restricted(env, player, screen.object_instance, handler, focused_slot,
						is_creative, settings_snapshot.allow_armor_slots) &&
					can_insert_one(focused_slot, cursor_stack))
				{
					maps::SlotActionType pickup = action_types.PICKUP.get();
					click_slot(env, screen, is_creative, settings_snapshot.allow_armor_slots,
						interaction_manager, handler, player, focused_slot, focused_slot_id, 1, pickup);
				}
			}

			if (state.lmb_drag_active && focused_slot_id >= 0 && focused_slot_id != state.lmb_slot)
			{
				state.lmb_slot = focused_slot_id;
				if (focused_slot && !is_slot_restricted(env, player, screen.object_instance, handler, focused_slot,
						is_creative, settings_snapshot.allow_armor_slots) &&
					slot_has_item(focused_slot))
				{
					if (get_cursor_stack(handler, cursor_stack, cursor_empty) && cursor_empty)
					{
						if (shift_down && settings_snapshot.left_click_without_item)
						{
							maps::SlotActionType quick_move = action_types.QUICK_MOVE.get();
							click_slot(env, screen, is_creative, settings_snapshot.allow_armor_slots,
								interaction_manager, handler, player, focused_slot, focused_slot_id, 0, quick_move);
						}
					}
					else if (!cursor_empty && settings_snapshot.left_click_with_item)
					{
						maps::ItemStack target_stack = focused_slot.getStack.call();
						if (target_stack && !platform::jni_context::clear_exception() &&
							stacks_are_compatible(target_stack, cursor_stack))
						{
							if (shift_down)
							{
								maps::SlotActionType quick_move = action_types.QUICK_MOVE.get();
								click_slot(env, screen, is_creative, settings_snapshot.allow_armor_slots,
									interaction_manager, handler, player, focused_slot, focused_slot_id, 0, quick_move);
							}
							else
							{
								bool crafting_output = false;
								if (can_merge_entire_stack(
									focused_slot, cursor_stack, crafting_output))
								{
									maps::SlotActionType pickup = action_types.PICKUP.get();
									if (click_slot(env, screen, is_creative, settings_snapshot.allow_armor_slots,
										interaction_manager, handler, player, focused_slot, focused_slot_id, 0, pickup) && !crafting_output)
									{
										maps::ItemStack after_cursor;
										bool after_empty = false;
										if (get_cursor_stack(handler, after_cursor, after_empty) && after_empty)
										{
											click_slot(env, screen, is_creative, settings_snapshot.allow_armor_slots,
												interaction_manager, handler, player, focused_slot, focused_slot_id, 0, pickup);
										}
									}
								}
							}
						}
					}
				}
			}

			state.last_rmb_down = rmb_down;
			state.last_lmb_down = lmb_down;
			state.cursor_was_empty = cursor_empty;
		}
		catch (...)
		{
			platform::jni_context::clear_exception();
			reset_state(false);
		}
	}
}

modules::mouse_tweaks::mouse_tweaks() : module("mouse tweaks", "Player") {}
modules::mouse_tweaks::~mouse_tweaks() = default;

void modules::mouse_tweaks::render_overlay()
{
	if (reset_requested_.exchange(false, std::memory_order_acq_rel)) on_render_shutdown();
	if (!enabled) return;

	const auto settings = settings_.read();
	if constexpr (mc::target.build_id == 12111)
	{
		services::game::inventory_bridge::tick_mouse(enabled, settings.right_click_tweak,
			settings.left_click_with_item, settings.left_click_without_item, settings.allow_armor_slots);
	}
	else
	{
		tick_native(settings);
	}
}

void modules::mouse_tweaks::on_render_shutdown()
{
	if constexpr (mc::target.build_id == 12111)
		services::game::inventory_bridge::cancel(services::game::inventory_bridge::feature::mouse);
	else
		reset_state(true);
}

void modules::mouse_tweaks::run(::cache&) {}

void modules::mouse_tweaks::on_disable(::cache&)
{
	reset_requested_.store(true, std::memory_order_release);
}

void modules::mouse_tweaks::render_options()
{
	gui::settings::render(settings_, module_settings::mouse_tweaks::schema());
	ImGui::TextDisabled("%s", "RMB revisits a slot; LMB collects matching stacks.");
	ImGui::TextDisabled("%s", "Hold Shift while dragging to quick-move hovered stacks.");
}
