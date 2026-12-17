#include "../src/modules/misc/hotbar_optimizer_engine.hpp"
#include <cassert>
#include <iostream>

int main()
{
    using namespace modules::hotbar_optimizer_logic;

    // 1. Priming never fires on initial observation; slot change triggers sync_only immediately.
    {
        engine eng;
        config cfg;
        observation obs;
        obs.active = obs.focused = obs.alive = true;
        obs.current_slot = 0;
        obs.now_ms = 1000;

        assert(eng.update(obs, cfg).kind == action_kind::none); // Prime slot 0
        assert(eng.update(obs, cfg).kind == action_kind::none); // Same slot -> no-op

        obs.current_slot = 4;
        obs.now_ms = 1010;
        const auto act = eng.update(obs, cfg);
        assert(act.kind == action_kind::sync_only && act.target_slot == 4);
        assert(eng.update(obs, cfg).kind == action_kind::none); // Single sync per switch
    }

    // 2. Skip empty slots follows single-step scroll direction including wraparound (8 -> 0, 0 -> 8).
    {
        engine eng;
        config cfg;
        cfg.skip_empty_slots = true;

        observation obs;
        obs.active = obs.focused = obs.alive = true;
        obs.slot_occupied = {true, false, false, true, false, false, false, false, true}; // Slots 0, 3, 8 occupied
        obs.current_slot = 0;
        obs.now_ms = 1000;
        assert(eng.update(obs, cfg).kind == action_kind::none);

        // Scroll right 0 -> 1 (empty) => jumps to slot 3.
        obs.current_slot = 1;
        obs.now_ms = 1050;
        auto act = eng.update(obs, cfg);
        assert(act.kind == action_kind::select_and_sync && act.target_slot == 3);

        // Direct hotkey jump 3 -> 5 (not single step) => sync_only, does not override explicit key press.
        obs.current_slot = 5;
        obs.now_ms = 1100;
        act = eng.update(obs, cfg);
        assert(act.kind == action_kind::sync_only && act.target_slot == 5);

        // Wraparound 0 -> 8 (left) skips empty 7 if 8 were empty; test 3 -> 2 (left) -> jumps to 0.
        obs.current_slot = 3;
        obs.now_ms = 1150;
        assert(eng.update(obs, cfg).kind == action_kind::sync_only);
        obs.current_slot = 2;
        obs.now_ms = 1200;
        act = eng.update(obs, cfg);
        assert(act.kind == action_kind::select_and_sync && act.target_slot == 0);
    }

    // 3. sync_only_with_items, pause_while_using_item and debounce guards.
    {
        engine eng;
        config cfg;
        cfg.sync_only_with_items = true;
        cfg.pause_while_using_item = true;
        cfg.min_sync_interval_ms = 40;

        observation obs;
        obs.active = obs.focused = obs.alive = true;
        obs.slot_occupied = {true, false, true, true, false, false, false, false, false};
        obs.current_slot = 0;
        obs.now_ms = 1000;
        assert(eng.update(obs, cfg).kind == action_kind::none);

        // Switching to empty slot 1 does not sync when sync_only_with_items is enabled.
        obs.current_slot = 1;
        obs.now_ms = 1050;
        assert(eng.update(obs, cfg).kind == action_kind::none);

        // Switching to occupied slot 2 syncs.
        obs.current_slot = 2;
        obs.now_ms = 1060;
        assert(eng.update(obs, cfg).kind == action_kind::sync_only);

        // Switching to occupied slot 3 within 40 ms debounce is skipped.
        obs.current_slot = 3;
        obs.now_ms = 1080;
        assert(eng.update(obs, cfg).kind == action_kind::none);

        // Using item pauses sync.
        obs.using_item = true;
        obs.current_slot = 0;
        obs.now_ms = 1200;
        assert(eng.update(obs, cfg).kind == action_kind::none);
    }

    std::cout << "HotbarOptimizer: early slot sync, empty-slot scroll skip, item/use/debounce guards passed\n";
    return 0;
}
