#include "../src/modules/misc/inventory_profile_engine.hpp"
#include <cassert>
#include <iostream>
#include <vector>

int main()
{
    using namespace modules::inventory_profile_logic;

    // 1. Tier scoring picks Netherite > Diamond > Iron swords and ignores non-matching items.
    {
        slot_info iron{10, 10, false, false, 1, "item.minecraft.iron_sword"};
        slot_info diamond{11, 11, false, false, 1, "item.minecraft.diamond_sword"};
        slot_info netherite{12, 12, false, false, 1, "item.minecraft.netherite_sword"};
        slot_info axe{13, 13, false, false, 1, "item.minecraft.netherite_axe"};

        assert(score_item(item_category::sword, netherite, true) > score_item(item_category::sword, diamond, true));
        assert(score_item(item_category::sword, diamond, true) > score_item(item_category::sword, iron, true));
        assert(score_item(item_category::sword, axe, true) == 0);
        assert(score_item(item_category::axe, axe, true) > 0);
        assert(score_item(item_category::pickaxe, axe, true) == 0);
    }

    // 2. select_next_swap moves best matching item from main inventory to hotbar and never loops.
    {
        std::vector<slot_info> slots;
        for (int i = 0; i < 36; ++i)
            slots.push_back({i, i < 9 ? 36 + i : i, true, false, 0, ""});

        // Slot 0 currently has iron sword; main inventory slot 12 has netherite sword; slot 15 has pearls.
        slots[0] = {0, 36, false, false, 1, "item.minecraft.iron_sword"};
        slots[12] = {12, 12, false, false, 1, "item.minecraft.netherite_sword"};
        slots[15] = {15, 15, false, false, 16, "item.minecraft.ender_pearl"};

        std::array<item_category, 9> rules{};
        rules[0] = item_category::sword;
        rules[1] = item_category::ender_pearl;

        const auto first = select_next_swap(slots, rules, true);
        assert(first.has_value() && first->source_index == 12 && first->target_hotbar == 0);

        // Apply swap and verify second move puts pearls in slot 1.
        std::swap(slots[0].item_key, slots[12].item_key);
        const auto second = select_next_swap(slots, rules, true);
        assert(second.has_value() && second->source_index == 15 && second->target_hotbar == 1);

        // Apply second swap and verify equilibrium (no further swaps).
        slots[1].empty = false;
        slots[1].count = 16;
        slots[1].item_key = "item.minecraft.ender_pearl";
        slots[15].empty = true;
        slots[15].count = 0;
        slots[15].item_key.clear();
        assert(!select_next_swap(slots, rules, true).has_value());
    }

    // 3. Never steals a matching item from another hotbar slot whose own rule is already satisfied.
    {
        std::vector<slot_info> slots;
        for (int i = 0; i < 36; ++i)
            slots.push_back({i, i < 9 ? 36 + i : i, true, false, 0, ""});
        slots[8] = {8, 44, false, false, 1, "item.minecraft.totem_of_undying"};
        std::array<item_category, 9> rules{};
        rules[7] = item_category::totem;
        rules[8] = item_category::totem;
        assert(!select_next_swap(slots, rules, true).has_value());
    }

    // 4. Engine pending confirmation and timeout guard.
    {
        engine eng;
        const auto t0 = clock::now();
        assert(eng.ready(t0));
        assert(eng.submit({12, 12, 0}, t0));
        assert(!eng.ready(t0));
        assert(!eng.observe_pending(t0, true)); // Same timestamp never completes immediately.
        assert(eng.observe_pending(t0 + std::chrono::milliseconds(50), true));
        assert(!eng.pending().has_value());

        assert(eng.submit({15, 15, 1}, t0 + std::chrono::milliseconds(100)));
        assert(!eng.observe_pending(t0 + std::chrono::milliseconds(2000), false));
        assert(eng.blocked());
    }

    std::cout << "InventoryProfile: tier scoring, conflict-free swaps, equilibrium and pending/timeout guards passed\n";
    return 0;
}
