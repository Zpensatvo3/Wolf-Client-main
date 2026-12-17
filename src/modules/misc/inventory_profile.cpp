#include "inventory_profile.hpp"
#include "inventory_profile_engine.hpp"
#include "../../gui/gui.hpp"
#include "../../mappings.hpp"
#include "../../platform/jni/jni_context.hpp"
#include "../../services/game/overlay_context.hpp"
#include "../../services/input/input_service.hpp"
#include "../../ui/settings_renderer.hpp"
#include "../ui_redirect.hpp"

#include <algorithm>
#include <chrono>
#include <optional>
#include <random>
#include <string>
#include <vector>

namespace
{
    using steady_clock = std::chrono::steady_clock;

    bool scan_player_slots(const maps::ScreenHandler& handler,
        const maps::PlayerInventory& player_inventory,
        std::vector<modules::inventory_profile_logic::slot_info>& out)
    {
        out.clear();
        maps::DefaultedList slots = handler ? handler.slots.get() : maps::DefaultedList{};
        jni::array<maps::Object> array = slots ? slots.toArray.call() : jni::array<maps::Object>{nullptr};
        if (!slots || !array || !player_inventory || platform::jni_context::clear_exception())
            return false;

        maps::Inventory player_inv_view(player_inventory.object_instance, false);
        for (const maps::Object& object : array.to_vector())
        {
            maps::Slot slot(object.object_instance, false);
            maps::Inventory slot_inventory = slot ? slot.inventory.get() : maps::Inventory{};
            if (!slot || !slot_inventory || platform::jni_context::clear_exception() ||
                !slot_inventory.is_same_object(player_inv_view))
                continue;

            const int inventory_index = slot.index.get();
            const int screen_slot = slot.id.get();
            if (inventory_index < 0 || inventory_index >= 36 || screen_slot < 0 ||
                slot.isEnabled.call() != JNI_TRUE || platform::jni_context::clear_exception())
                continue;

            maps::ItemStack stack = slot.getStack.call();
            if (!stack || platform::jni_context::clear_exception())
                continue;

            const bool empty = stack.isEmpty.call() == JNI_TRUE;
            if (platform::jni_context::clear_exception())
                continue;

            modules::inventory_profile_logic::slot_info info;
            info.inventory_index = inventory_index;
            info.screen_id = screen_slot;
            info.empty = empty;
            if (!empty)
            {
                info.count = stack.getCount.call();
                maps::Item item = stack.item.get();
                if (item && !platform::jni_context::clear_exception())
                {
                    info.is_block = item.is_instance_of<maps::BlockItem>() && !platform::jni_context::clear_exception();
                    maps::String key = item.getTranslationKey.call();
                    if (key && !platform::jni_context::clear_exception())
                        info.item_key = key.to_string();
                }
                if (platform::jni_context::clear_exception())
                    return false;
            }
            out.push_back(std::move(info));
        }
        return true;
    }

    int capture_current_hotbar(module_settings::inventory_profile& cfg)
    {
        if (!platform::jni_context::bind_current_thread()) return -1;
        struct clear_on_exit { ~clear_on_exit() { platform::jni_context::clear_exception(); } } clear;
        jni::frame frame{96};
        try
        {
            services::game::client_context context;
            if (!services::game::capture_client_context(context, true, false)) return -1;
            maps::ScreenHandler handler = context.player.currentScreenHandler.get();
            maps::PlayerInventory player_inventory = context.player.getInventory.call();
            if (!handler || !player_inventory || platform::jni_context::clear_exception()) return -1;
            std::vector<modules::inventory_profile_logic::slot_info> slots;
            if (!scan_player_slots(handler, player_inventory, slots)) return -1;

            int* targets[9] = { &cfg.slot_1, &cfg.slot_2, &cfg.slot_3, &cfg.slot_4, &cfg.slot_5,
                &cfg.slot_6, &cfg.slot_7, &cfg.slot_8, &cfg.slot_9 };
            for (int i = 0; i < 9; ++i) *targets[i] = 0;
            int matched = 0;
            for (const auto& s : slots)
            {
                if (s.inventory_index < 0 || s.inventory_index >= 9) continue;
                const auto cat = modules::inventory_profile_logic::classify_slot(s);
                *targets[s.inventory_index] = static_cast<int>(cat);
                if (cat != modules::inventory_profile_logic::item_category::off) ++matched;
            }
            return matched;
        }
        catch (...)
        {
            platform::jni_context::clear_exception();
            return -1;
        }
    }
}

struct modules::inventory_profile::runtime
{
    inventory_profile_logic::engine engine;
    services::game::overlay_session session;
    maps::Screen screen{nullptr, true};
    maps::ScreenHandler handler{nullptr, true};
    int sync_id = -1;
    std::string expected_key;
    std::optional<module_settings::inventory_profile> last_settings;
    std::mt19937 rng{std::random_device{}()};

    void reset()
    {
        engine.reset();
        session.reset();
        screen = maps::Screen{};
        handler = maps::ScreenHandler{};
        sync_id = -1;
        expected_key.clear();
    }
};

modules::inventory_profile::inventory_profile()
    : module("inventory profile", "Player", "inventory_profile"), runtime_(std::make_unique<runtime>()) {}
modules::inventory_profile::~inventory_profile() = default;

void modules::inventory_profile::on_disable(::cache&)
{
    reset_requested_.store(true, std::memory_order_release);
}

void modules::inventory_profile::render_overlay()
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

    jni::frame frame{512};
    auto& state = *runtime_;
    const auto settings_snapshot = settings_.read();

    if (reset_requested_.exchange(false, std::memory_order_acq_rel) ||
        !state.last_settings || *state.last_settings != settings_snapshot)
    {
        state.reset();
        state.last_settings = settings_snapshot;
    }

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
        if (!services::game::capture_client_context(context, true, true) || !context.interaction)
        {
            state.reset();
            return;
        }
        if (state.session.observe({context.world, context.player}))
            state.engine.reset();

        if (services::input::physical_button_down(services::input::mouse_button::left) ||
            services::input::physical_button_down(services::input::mouse_button::right))
            return;

        maps::ScreenHandler handler{};
        if (context.screen)
        {
            if (context.screen.is_instance_of<maps::CreativeInventoryScreen>() || platform::jni_context::clear_exception())
            {
                state.reset();
                return;
            }
            if (!context.screen.is_instance_of<maps::InventoryScreen>() || platform::jni_context::clear_exception())
            {
                state.reset();
                return;
            }
            maps::HandledScreen handled(context.screen.object_instance, false);
            handler = handled.handler.get();
        }
        else
        {
            if (settings_snapshot.only_in_inventory)
            {
                state.reset();
                return;
            }
            handler = context.player.currentScreenHandler.get();
        }

        if (!handler || platform::jni_context::clear_exception())
        {
            state.reset();
            return;
        }

        const int sync_id = handler.syncId.get();
        if (platform::jni_context::clear_exception())
        {
            state.reset();
            return;
        }

        const bool same_screen = (!context.screen && !state.screen) ||
            (context.screen && state.screen && state.screen.is_same_object(context.screen));
        if (!same_screen || !state.handler || !state.handler.is_same_object(handler) || state.sync_id != sync_id)
        {
            state.engine.reset();
            state.screen = context.screen ? maps::Screen(context.screen.object_instance, true) : maps::Screen{};
            state.handler = maps::ScreenHandler(handler.object_instance, true);
            state.sync_id = sync_id;
            state.expected_key.clear();
            state.engine.arm(steady_clock::now(), inventory_profile_logic::next_delay(settings_snapshot, state.rng));
            return;
        }

        if (state.engine.blocked())
            return;

        maps::ItemStack cursor = handler.getCursorStack.call();
        if (!cursor || cursor.isEmpty.call() != JNI_TRUE || platform::jni_context::clear_exception())
            return;

        maps::PlayerInventory player_inventory = context.player.getInventory.call();
        if (!player_inventory || platform::jni_context::clear_exception())
            return;

        std::vector<inventory_profile_logic::slot_info> slots;
        if (!scan_player_slots(handler, player_inventory, slots))
            return;

        const auto now = steady_clock::now();
        if (const auto& pending = state.engine.pending())
        {
            bool observed_target = false;
            for (const auto& s : slots)
            {
                if (s.inventory_index == pending->target_hotbar && !s.empty && s.item_key == state.expected_key)
                {
                    observed_target = true;
                    break;
                }
            }
            if (state.engine.observe_pending(now, observed_target))
            {
                state.expected_key.clear();
                state.engine.arm(now, inventory_profile_logic::next_delay(settings_snapshot, state.rng));
            }
            return;
        }

        if (!state.engine.ready(now))
            return;

        const auto rules = inventory_profile_logic::extract_rules(settings_snapshot);
        const auto action = inventory_profile_logic::select_next_swap(slots, rules, settings_snapshot.prefer_best_tier);
        if (!action)
            return;

        std::string moving_key;
        for (const auto& s : slots)
        {
            if (s.inventory_index == action->source_index)
            {
                moving_key = s.item_key;
                break;
            }
        }

        maps::SlotActionType swap_action = maps::SlotActionType{}.SWAP.get();
        if (!swap_action || platform::jni_context::clear_exception())
            return;

        context.interaction.clickSlot.call(sync_id, action->source_screen_id, action->target_hotbar,
            swap_action, context.player.toPlayerEntity());
        if (platform::jni_context::clear_exception())
        {
            state.reset();
            return;
        }

        state.expected_key = std::move(moving_key);
        state.engine.submit(*action, now);
    }
    catch (...)
    {
        platform::jni_context::clear_exception();
        state.reset();
    }
}

void modules::inventory_profile::render_options()
{
    gui::settings::render(settings_, module_settings::inventory_profile::schema());

    gui::settings::edit(settings_, module_settings::inventory_profile::schema(), [](module_settings::inventory_profile& cfg) {
        using cat = inventory_profile_logic::item_category;
        gui::option_section("Quick Presets");
        const float avail = ImGui::GetContentRegionAvail().x;
        constexpr float inset = 8.0f;
        constexpr float btn_h = 28.0f;
        const float usable = (std::max)(100.0f, avail - inset * 2.0f);

        ImGui::SetCursorPosX(ImGui::GetCursorPosX() + inset);
        if (gui::action_button("Capture Current Hotbar##inv_capture", { usable, btn_h }, gui::action_tone::accent))
        {
            const int captured = capture_current_hotbar(cfg);
            if (captured >= 0)
                gui::push_workspace_toast("Captured " + std::to_string(captured) + " hotbar item rule(s).", true);
            else
                gui::push_workspace_toast("Join a world to capture your current hotbar.", false);
        }
        gui::option_tooltip("Reads slots 1-9 from your live hotbar and maps recognized items automatically.");
        ImGui::Dummy({ 0.0f, 3.0f });

        if (gui::settings::preset_row("PvP##inv_pvp"))
        {
            cfg.slot_1 = static_cast<int>(cat::sword);
            cfg.slot_2 = static_cast<int>(cat::bow);
            cfg.slot_3 = static_cast<int>(cat::golden_apple);
            cfg.slot_4 = static_cast<int>(cat::ender_pearl);
            cfg.slot_5 = static_cast<int>(cat::blocks);
            cfg.slot_6 = static_cast<int>(cat::water_bucket);
            cfg.slot_7 = static_cast<int>(cat::cobweb);
            cfg.slot_8 = static_cast<int>(cat::axe);
            cfg.slot_9 = static_cast<int>(cat::totem);
        }
        if (gui::settings::preset_row("Crystal##inv_crystal"))
        {
            cfg.slot_1 = static_cast<int>(cat::sword);
            cfg.slot_2 = static_cast<int>(cat::ender_pearl);
            cfg.slot_3 = static_cast<int>(cat::golden_apple);
            cfg.slot_4 = static_cast<int>(cat::end_crystal);
            cfg.slot_5 = static_cast<int>(cat::blocks);
            cfg.slot_6 = static_cast<int>(cat::anchor);
            cfg.slot_7 = static_cast<int>(cat::glowstone);
            cfg.slot_8 = static_cast<int>(cat::pickaxe);
            cfg.slot_9 = static_cast<int>(cat::totem);
        }
        if (gui::settings::preset_row("SMP##inv_smp"))
        {
            cfg.slot_1 = static_cast<int>(cat::sword);
            cfg.slot_2 = static_cast<int>(cat::pickaxe);
            cfg.slot_3 = static_cast<int>(cat::axe);
            cfg.slot_4 = static_cast<int>(cat::shovel);
            cfg.slot_5 = static_cast<int>(cat::blocks);
            cfg.slot_6 = static_cast<int>(cat::water_bucket);
            cfg.slot_7 = static_cast<int>(cat::firework);
            cfg.slot_8 = static_cast<int>(cat::food);
            cfg.slot_9 = static_cast<int>(cat::totem);
        }
        if (gui::settings::preset_row("Clear##inv_clear", false, true))
        {
            cfg.slot_1 = cfg.slot_2 = cfg.slot_3 = cfg.slot_4 = cfg.slot_5 = 0;
            cfg.slot_6 = cfg.slot_7 = cfg.slot_8 = cfg.slot_9 = 0;
        }
    });
}
