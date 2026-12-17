#pragma once

#include <algorithm>
#include <array>
#include <cstdint>

namespace modules::hotbar_optimizer_logic
{
    enum class action_kind
    {
        none = 0,
        sync_only = 1,
        select_and_sync = 2,
    };

    struct action
    {
        action_kind kind = action_kind::none;
        int target_slot = -1;
        bool operator==(const action&) const = default;
    };

    struct config
    {
        bool sync_immediately = true;
        bool skip_empty_slots = false;
        bool sync_only_with_items = false;
        bool pause_while_using_item = true;
        int min_sync_interval_ms = 0;
    };

    struct observation
    {
        bool active = false;
        bool focused = false;
        bool screen_open = false;
        bool alive = false;
        bool using_item = false;
        int current_slot = -1;
        std::array<bool, 9> slot_occupied{};
        std::uint64_t now_ms = 0;
    };

    class engine
    {
    public:
        void reset()
        {
            last_slot_ = -1;
            last_sync_ms_ = 0;
            has_synced_ = false;
        }

        static int single_step_direction(int previous, int current)
        {
            if (previous < 0 || previous > 8 || current < 0 || current > 8 || previous == current)
                return 0;
            if ((previous + 1) % 9 == current) return 1;
            if ((previous + 8) % 9 == current) return -1;
            return 0;
        }

        action update(const observation& state, const config& cfg)
        {
            if (!state.active || !state.focused || state.screen_open || !state.alive ||
                state.current_slot < 0 || state.current_slot > 8)
            {
                reset();
                return {};
            }

            if (cfg.pause_while_using_item && state.using_item)
            {
                last_slot_ = state.current_slot;
                return {};
            }

            if (last_slot_ < 0)
            {
                last_slot_ = state.current_slot;
                return {};
            }

            const int prev = last_slot_;
            const int cur = state.current_slot;
            if (cur == prev)
                return {};

            last_slot_ = cur;

            const std::uint64_t debounce = static_cast<std::uint64_t>(std::clamp(cfg.min_sync_interval_ms, 0, 100));
            const bool debounce_ready = !has_synced_ || (state.now_ms >= last_sync_ms_ && (state.now_ms - last_sync_ms_) >= debounce);

            if (cfg.skip_empty_slots && !state.slot_occupied[cur])
            {
                const int dir = single_step_direction(prev, cur);
                if (dir != 0)
                {
                    for (int step = 1; step < 9; ++step)
                    {
                        const int candidate = (cur + dir * step + 9 * 2) % 9;
                        if (state.slot_occupied[candidate])
                        {
                            if (!debounce_ready) return {};
                            last_slot_ = candidate;
                            last_sync_ms_ = state.now_ms;
                            has_synced_ = true;
                            return {action_kind::select_and_sync, candidate};
                        }
                    }
                }
            }

            if (!cfg.sync_immediately || !debounce_ready)
                return {};

            if (cfg.sync_only_with_items && !state.slot_occupied[cur])
                return {};

            last_sync_ms_ = state.now_ms;
            has_synced_ = true;
            return {action_kind::sync_only, cur};
        }

    private:
        int last_slot_ = -1;
        std::uint64_t last_sync_ms_ = 0;
        bool has_synced_ = false;
    };
}
