#pragma once

#include "../module_support.hpp"
#include "../core/settings_store.hpp"
#include "settings/strafe_settings.hpp"
#include <atomic>
#include <cstdint>

namespace modules
{
    class strafe final : public module
    {
    public:
        strafe();
        ~strafe() override;
        void run(::cache&) override {} // Input-only KeyBinding weaves run on START_CLIENT_TICK in WorldBridge.
        void render_overlay() override;
        void render_options() override;
        void on_enable(::cache&) override;
        void on_disable(::cache&) override;
        void on_render_shutdown() override;
        bool render_when_disabled() const override { return true; }
        float get_options_height() override { return 295.0f; }
        const char* get_mode_tag() const override
        {
            const int m = settings_.read().mode;
            return m == 1 ? "Air Only" : (m == 2 ? "Combat" : "Normal");
        }
        void visit_config(config_visitor& v) override
        {
            if (settings_.visit(v, module_settings::strafe::schema()))
                generation_.fetch_add(1, std::memory_order_release);
        }

    private:
        modules::settings::store<module_settings::strafe> settings_;
        std::atomic<std::uint64_t> generation_{1};
        std::atomic_bool reset_requested_{true};
    };
}
