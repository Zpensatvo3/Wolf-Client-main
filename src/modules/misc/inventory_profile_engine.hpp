#pragma once

#include "settings/inventory_profile_settings.hpp"
#include <algorithm>
#include <array>
#include <chrono>
#include <optional>
#include <random>
#include <span>
#include <string>
#include <string_view>

namespace modules::inventory_profile_logic
{
    using clock = std::chrono::steady_clock;

    enum class item_category : int
    {
        off = 0,
        sword = 1,
        axe = 2,
        pickaxe = 3,
        shovel = 4,
        bow = 5,
        mace = 6,
        blocks = 7,
        ender_pearl = 8,
        golden_apple = 9,
        food = 10,
        totem = 11,
        potion = 12,
        wind_charge = 13,
        water_bucket = 14,
        end_crystal = 15,
        anchor = 16,
        glowstone = 17,
        shield = 18,
        cobweb = 19,
        firework = 20,
    };

    struct slot_info
    {
        int inventory_index = -1;
        int screen_id = -1;
        bool empty = true;
        bool is_block = false;
        int count = 0;
        std::string item_key;
    };

    struct swap_action
    {
        int source_index = -1;
        int source_screen_id = -1;
        int target_hotbar = -1;
        bool operator==(const swap_action&) const = default;
    };

    inline bool contains(std::string_view haystack, std::string_view needle)
    {
        return haystack.find(needle) != std::string_view::npos;
    }

    inline int tier_bonus(std::string_view key)
    {
        if (contains(key, "netherite_")) return 600;
        if (contains(key, "diamond_")) return 500;
        if (contains(key, "iron_")) return 400;
        if (contains(key, "stone_")) return 300;
        if (contains(key, "golden_")) return 200;
        if (contains(key, "wooden_")) return 100;
        return 50;
    }

    inline int score_item(item_category category, const slot_info& item, bool prefer_best_tier)
    {
        if (item.empty || item.count <= 0 || category == item_category::off)
            return 0;
        const std::string_view k = item.item_key;
        const int tier = prefer_best_tier ? tier_bonus(k) : 100;
        switch (category)
        {
            case item_category::sword:
                return contains(k, "_sword") ? (1000 + tier) : 0;
            case item_category::axe:
                return (contains(k, "_axe") && !contains(k, "pickaxe")) ? (1000 + tier) : 0;
            case item_category::pickaxe:
                return contains(k, "_pickaxe") ? (1000 + tier) : 0;
            case item_category::shovel:
                return contains(k, "_shovel") ? (1000 + tier) : 0;
            case item_category::bow:
                if (contains(k, "crossbow")) return 1000 + (prefer_best_tier ? 200 : 100);
                if (contains(k, ".bow") || k == "bow" || contains(k, ":bow")) return 1000 + (prefer_best_tier ? 150 : 100);
                return 0;
            case item_category::mace:
                return contains(k, "mace") ? 1500 : 0;
            case item_category::blocks:
                if (!item.is_block) return 0;
                if (contains(k, "respawn_anchor") || contains(k, "glowstone") || contains(k, "cobweb") || contains(k, "tnt"))
                    return 0;
                return 500 + std::min(item.count, 64);
            case item_category::ender_pearl:
                return contains(k, "ender_pearl") ? (1000 + std::min(item.count, 16)) : 0;
            case item_category::golden_apple:
                if (contains(k, "enchanted_golden_apple")) return 1400 + std::min(item.count, 64);
                if (contains(k, "golden_apple")) return 1200 + std::min(item.count, 64);
                return 0;
            case item_category::food:
                if (contains(k, "golden_carrot")) return 1200 + std::min(item.count, 64);
                if (contains(k, "cooked_beef") || contains(k, "cooked_porkchop")) return 1100 + std::min(item.count, 64);
                if (contains(k, "cooked_") || contains(k, "bread") || contains(k, "baked_potato") || contains(k, "apple"))
                    return 900 + std::min(item.count, 64);
                return 0;
            case item_category::totem:
                return contains(k, "totem_of_undying") ? 1500 : 0;
            case item_category::potion:
                return contains(k, "potion") ? 1000 : 0;
            case item_category::wind_charge:
                return contains(k, "wind_charge") ? (1000 + std::min(item.count, 64)) : 0;
            case item_category::water_bucket:
                return contains(k, "water_bucket") ? 1200 : 0;
            case item_category::end_crystal:
                return contains(k, "end_crystal") ? (1000 + std::min(item.count, 64)) : 0;
            case item_category::anchor:
                return contains(k, "respawn_anchor") ? (1000 + std::min(item.count, 64)) : 0;
            case item_category::glowstone:
                return (contains(k, "glowstone") && !contains(k, "glowstone_dust")) ? (1000 + std::min(item.count, 64)) : 0;
            case item_category::shield:
                return contains(k, "shield") ? 1200 : 0;
            case item_category::cobweb:
                return contains(k, "cobweb") ? (1000 + std::min(item.count, 64)) : 0;
            case item_category::firework:
                return contains(k, "firework_rocket") ? (1000 + std::min(item.count, 64)) : 0;
            default:
                return 0;
        }
    }

    inline item_category classify_slot(const slot_info& item)
    {
        if (item.empty || item.count <= 0) return item_category::off;
        static constexpr item_category ordered[] = {
            item_category::totem, item_category::end_crystal, item_category::anchor,
            item_category::glowstone, item_category::cobweb, item_category::firework,
            item_category::wind_charge, item_category::ender_pearl, item_category::golden_apple,
            item_category::shield, item_category::mace, item_category::sword,
            item_category::axe, item_category::pickaxe, item_category::shovel,
            item_category::bow, item_category::water_bucket, item_category::potion,
            item_category::food, item_category::blocks
        };
        for (item_category cat : ordered)
            if (score_item(cat, item, true) > 0) return cat;
        return item_category::off;
    }

    inline std::array<item_category, 9> extract_rules(const module_settings::inventory_profile& cfg)
    {
        return {
            static_cast<item_category>(cfg.slot_1),
            static_cast<item_category>(cfg.slot_2),
            static_cast<item_category>(cfg.slot_3),
            static_cast<item_category>(cfg.slot_4),
            static_cast<item_category>(cfg.slot_5),
            static_cast<item_category>(cfg.slot_6),
            static_cast<item_category>(cfg.slot_7),
            static_cast<item_category>(cfg.slot_8),
            static_cast<item_category>(cfg.slot_9),
        };
    }

    inline std::optional<swap_action> select_next_swap(std::span<const slot_info> slots,
        const std::array<item_category, 9>& rules,
        bool prefer_best_tier)
    {
        std::array<const slot_info*, 36> indexed{};
        for (const auto& s : slots)
        {
            if (s.inventory_index < 0 || s.inventory_index >= 36 || s.screen_id < 0) continue;
            if (indexed[s.inventory_index]) return std::nullopt;
            indexed[s.inventory_index] = &s;
        }

        for (int target = 0; target < 9; ++target)
        {
            const auto rule = rules[target];
            if (rule == item_category::off) continue;
            const slot_info* current = indexed[target];
            if (!current) continue;

            const int current_score = score_item(rule, *current, prefer_best_tier);
            const slot_info* best = nullptr;
            int best_score = current_score;

            // Search main inventory first (9..35), then non-matching hotbar slots.
            for (int i = 9; i < 36; ++i)
            {
                const slot_info* candidate = indexed[i];
                if (!candidate || candidate->empty) continue;
                const int sc = score_item(rule, *candidate, prefer_best_tier);
                if (sc > best_score)
                {
                    best_score = sc;
                    best = candidate;
                }
            }
            if (!best)
            {
                for (int i = 0; i < 9; ++i)
                {
                    if (i == target) continue;
                    const slot_info* candidate = indexed[i];
                    if (!candidate || candidate->empty) continue;
                    // Never steal an item from another hotbar slot that already satisfies its own rule.
                    if (rules[i] != item_category::off && score_item(rules[i], *candidate, prefer_best_tier) > 0)
                        continue;
                    const int sc = score_item(rule, *candidate, prefer_best_tier);
                    if (sc > best_score)
                    {
                        best_score = sc;
                        best = candidate;
                    }
                }
            }

            if (best)
                return swap_action{best->inventory_index, best->screen_id, target};
        }
        return std::nullopt;
    }

    template<class Rng>
    std::chrono::milliseconds next_delay(const module_settings::inventory_profile& cfg, Rng& rng)
    {
        const int low = std::clamp(cfg.delay_ms, 30, 600);
        const int high = cfg.random_delay ? std::clamp(cfg.max_delay_ms, low, 800) : low;
        return std::chrono::milliseconds(std::uniform_int_distribution<int>(low, high)(rng));
    }

    class engine
    {
    public:
        void reset() { *this = {}; }
        void arm(clock::time_point now, std::chrono::milliseconds delay) { ready_at_ = now + delay; }
        bool ready(clock::time_point now) const { return !blocked_ && !pending_ && now >= ready_at_; }
        bool blocked() const { return blocked_; }
        const std::optional<swap_action>& pending() const { return pending_; }

        bool submit(swap_action action, clock::time_point now)
        {
            if (!ready(now)) return false;
            pending_ = action;
            submitted_at_ = now;
            deadline_ = now + std::chrono::milliseconds(1500);
            return true;
        }

        bool observe_pending(clock::time_point now, bool completed_in_inventory)
        {
            if (!pending_) return false;
            if (completed_in_inventory && now > submitted_at_ && now < deadline_)
            {
                pending_.reset();
                return true;
            }
            if (now >= deadline_)
            {
                pending_.reset();
                blocked_ = true;
            }
            return false;
        }

    private:
        std::optional<swap_action> pending_;
        clock::time_point ready_at_{}, submitted_at_{}, deadline_{};
        bool blocked_ = false;
    };
}
