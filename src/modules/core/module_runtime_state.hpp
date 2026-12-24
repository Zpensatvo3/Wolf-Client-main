#pragma once
#include <atomic>
#include <array>
#include <cstdint>

namespace modules
{
    inline void toggle_requested_state(std::atomic_bool& state)
    {
        bool expected=state.load(std::memory_order_acquire);
        while (!state.compare_exchange_weak(expected,!expected,
            std::memory_order_acq_rel,std::memory_order_acquire)) {}
    }

    enum class hotkey_mode { toggle, hold, set };
    struct hotkey
    {
        int code = 0;
        hotkey_mode mode = hotkey_mode::toggle;
        bool visible = true;
        bool value = true;
        constexpr int pack() const {
            return code | (int(mode) << 9) | (!visible << 11) | (!value << 12);
        }
        static constexpr hotkey unpack(int bits) {
            return {bits & 511, hotkey_mode((bits >> 9) & 3), !(bits & 2048), !(bits & 4096)};
        }
    };
    using hotkeys = std::array<hotkey, 4>;
    // One atomic snapshot keeps edits and deletions consistent across the UI and worker.
    class hotkey_store
    {
        std::atomic_uint64_t data{0};
    public:
        hotkeys read() const {
            auto bits = data.load(std::memory_order_acquire);
            hotkeys keys{};
            for (auto& k : keys) { k = hotkey::unpack(int(bits & 8191)); bits >>= 13; }
            return keys;
        }
        bool write(const hotkeys& keys) {
            std::uint64_t bits = 0;
            for (int i = 0; i < int(keys.size()); ++i)
                bits |= std::uint64_t(keys[i].pack()) << (13*i);
            return data.exchange(bits, std::memory_order_acq_rel) != bits;
        }
    };

    // Numeric input state, independent of Windows/JNI/UI for offline testing.
    class key_edge
    {
    public:
        bool sample(int binding, bool pressed, bool allowed)
        {
            if (binding != binding_)
            {
                const bool rebound = initialized_;
                binding_ = binding;
                initialized_ = true;
                if (rebound) { pressed_ = pressed; return false; }
            }
            const bool rising = pressed && !pressed_;
            pressed_ = pressed;
            return binding > 0 && allowed && rising;
        }
    private:
        int binding_ = 0;
        bool initialized_ = false;
        bool pressed_ = false;
    };

    struct hotkey_input
    {
        std::array<key_edge, hotkeys{}.size()> edges{};
        std::array<int, hotkeys{}.size()> held_codes{};
        bool held = false, previous = false;
        template<class Down>
        void update(const hotkeys& keys, bool allowed, Down down, std::atomic_bool& enabled)
        {
            bool holding = false;
            for (int i = 0; i < int(keys.size()); ++i) {
                const auto& key = keys[i];
                const bool pressed = key.code && down(key.code);
                const bool fired = edges[i].sample(key.code, pressed, allowed);
                if (!pressed || !allowed || key.mode != hotkey_mode::hold || held_codes[i] != key.code)
                    held_codes[i] = 0;
                if (key.mode == hotkey_mode::hold) {
                    if (fired) held_codes[i] = key.code;
                    holding |= held_codes[i] != 0;
                } else if (fired) {
                    if (key.mode == hotkey_mode::toggle) toggle_requested_state(enabled);
                    else enabled = key.value;
                }
            }
            if (holding && !held) previous = enabled.exchange(true);
            if (!holding && held && enabled) enabled = previous;
            held = holding;
        }
    };

    template<class Module, class Context>
    void synchronize_lifecycle(Module& entry, Context& context)
    {
        const bool requested = entry.enabled;
        if (requested == entry.prev_enabled) return;
        entry.prev_enabled = requested;
        if (requested) entry.on_enable(context);
        else entry.on_disable(context);
    }

    template<class Module, class Context>
    void stop_module(Module& entry, Context& context)
    {
        if (!entry.enabled && !entry.prev_enabled) return;
        entry.enabled = false;
        entry.prev_enabled = false;
        entry.on_disable(context);
    }

    template<class Module, class Context>
    void tick_module(Module& entry, Context& context)
    {
        synchronize_lifecycle(entry, context);
        if (entry.enabled) entry.run(context);
        // One-shot modules may disable themselves from run/on_enable.
        synchronize_lifecycle(entry, context);
    }
}
