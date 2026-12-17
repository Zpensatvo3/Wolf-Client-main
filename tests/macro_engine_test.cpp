#include "../src/modules/misc/macro_engine.hpp"
#include <cassert>
#include <iostream>
#include <string>
#include <vector>

int main()
{
    using namespace modules::macro_logic;

    // 1. Encode / decode round-trip and legacy 2-field format.
    {
        const entry spawn{'Z', true, "/spawn"};
        const entry quit{'Q', false, "/quit"};
        const auto encoded = encode_entries({spawn, quit});
        assert(encoded.size() == 2);
        const auto decoded = decode_entries(encoded);
        assert(decoded.size() == 2 && decoded[0] == spawn && decoded[1] == quit);

        const auto legacy = decode_entry("90|/spawn");
        assert(legacy.has_value() && legacy->key_code == 90 && legacy->enabled && legacy->text == "/spawn");
        assert(!decode_entry("invalid_no_sep").has_value());
        assert(!decode_entry("-5|1|/spawn").has_value());
    }

    // 2. Command vs chat message classification and sanitization.
    {
        const auto cmd = classify_message("  /spawn \r\n");
        assert(cmd.kind == dispatch_kind::chat_command && cmd.payload == "spawn");

        const auto cmd_args = classify_message("/home base");
        assert(cmd_args.kind == dispatch_kind::chat_command && cmd_args.payload == "home base");

        const auto msg = classify_message("  gg wp  ");
        assert(msg.kind == dispatch_kind::chat_message && msg.payload == "gg wp");

        assert(classify_message("   ").kind == dispatch_kind::none);
        assert(classify_message("/   ").kind == dispatch_kind::none);

        const std::string huge(400, 'a');
        const auto clamped = classify_message(huge);
        assert(clamped.kind == dispatch_kind::chat_message && clamped.payload.size() == kMaxChatLength);
    }

    // 3. Edge triggering, priming, multi-macro dispatch, cooldown and guards.
    {
        engine eng;
        const std::vector<entry> macros = {
            {'Z', true, "/spawn"},
            {'Q', true, "/quit"},
            {'G', true, "gg"},
            {'H', false, "/disabled"},
        };

        frame_state state;
        state.active = true;
        state.focused = true;
        state.screen_open = false;
        state.block_in_menus = true;
        state.cooldown_ms = 250;
        state.now_ms = 1000;

        // First call primes held keys without firing (even if Z is already down).
        assert(!eng.update(state, macros, {true, false, false, false}));
        // Keeping Z held never fires.
        state.now_ms = 1050;
        assert(!eng.update(state, macros, {true, false, false, false}));
        // Release Z, then press Z => fires /spawn command.
        state.now_ms = 1100;
        assert(!eng.update(state, macros, {false, false, false, false}));
        state.now_ms = 1200;
        const auto first = eng.update(state, macros, {true, false, false, false});
        assert(first.has_value() && first->kind == dispatch_kind::chat_command && first->payload == "spawn" && first->index == 0);

        // Cooldown blocks immediate Q press at +100 ms.
        state.now_ms = 1300;
        assert(!eng.update(state, macros, {false, true, false, false}));

        // After cooldown (+250 ms), releasing and pressing Q fires /quit.
        state.now_ms = 1400;
        assert(!eng.update(state, macros, {false, false, false, false}));
        state.now_ms = 1500;
        const auto second = eng.update(state, macros, {false, true, false, false});
        assert(second.has_value() && second->kind == dispatch_kind::chat_command && second->payload == "quit" && second->index == 1);

        // Chat message on G after cooldown.
        state.now_ms = 1800;
        const auto third = eng.update(state, macros, {false, false, true, false});
        assert(third.has_value() && third->kind == dispatch_kind::chat_message && third->payload == "gg" && third->index == 2);

        // Disabled entry on H does not fire.
        state.now_ms = 2200;
        assert(!eng.update(state, macros, {false, false, false, true}));

        // Menu open blocks dispatch and syncs held key so closing menu does not misfire.
        state.screen_open = true;
        state.now_ms = 2600;
        assert(!eng.update(state, macros, {true, false, false, false}));
        state.screen_open = false;
        state.now_ms = 2700;
        assert(!eng.update(state, macros, {true, false, false, false}));

        // Capturing bind blocks dispatch.
        state.capturing_bind = true;
        state.now_ms = 3100;
        assert(!eng.update(state, macros, {false, true, false, false}));
    }


    // 4. Duplicate keybind detection and row reordering.
    {
        std::vector<entry> list = {
            {'Z', true, "/spawn"},
            {'Q', true, "/quit"},
            {'Z', true, "/hub"},
            {'Z', false, "/disabled"},
        };
        assert(has_duplicate_key(list, 0));
        assert(!has_duplicate_key(list, 1));
        assert(has_duplicate_key(list, 2));
        assert(!has_duplicate_key(list, 3)); // Disabled row does not conflict.
        assert(move_entry(list, 2, 1));
        assert(list[1].text == "/hub" && list[2].text == "/quit");
        assert(!move_entry(list, 0, 99));
    }
    std::cout << "Macro: encode/decode, command/chat classification, edge trigger, cooldown and menu guards passed\n";
    return 0;
}
