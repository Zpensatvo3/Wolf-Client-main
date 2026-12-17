#pragma once

#include "../../core/setting_schema.hpp"

namespace module_settings
{
    struct hotbar_optimizer
    {
        // Default false: calling syncSelectedSlot from SwapBuffers sends
        // UpdateSelectedSlotC2SPacket post-tick instead of inside MinecraftClient.tick().
        bool sync_immediately = false;
        bool skip_empty_slots = false;
        bool sync_only_with_items = false;
        bool pause_while_using_item = true;
        int min_sync_interval_ms = 50;
        bool operator==(const hotbar_optimizer&) const = default;

        static std::span<const modules::settings::descriptor<hotbar_optimizer>> schema()
        {
            using model = hotbar_optimizer;
            using setting = modules::settings::descriptor<model>;
            static const setting fields[]{
                setting::toggle("sync_immediately", {"Early Slot Sync"}, &model::sync_immediately)
                    .section("Sync Behavior").tip("Flushes hotbar slot selection early for snappier PvP swaps."),
                setting::toggle("skip_empty_slots", {"Skip Empty Slots"}, &model::skip_empty_slots)
                    .tip("Skips syncing when scrolling across empty hotbar slots."),
                setting::toggle("sync_only_with_items", {"Sync Only With Items"}, &model::sync_only_with_items)
                    .tip("Only triggers early sync when landing on a populated slot."),
                setting::toggle("pause_while_using_item", {"Pause While Using Items"}, &model::pause_while_using_item)
                    .section("Safety").tip("Prevents interrupting eating, drinking, or bow draw."),
                setting::integer("min_sync_interval_ms", {"Sync Debounce"}, &model::min_sync_interval_ms, 0, 100, "%d ms")
                    .tip("Minimum interval between forced slot sync packets (recommended 40-60 ms on 1.21.11)."),
            };
            return fields;
        }
    };
}
