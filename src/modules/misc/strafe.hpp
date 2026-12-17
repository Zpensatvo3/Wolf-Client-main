#pragma once

#include "../module_support.hpp"
#include "../core/settings_store.hpp"
#include "settings/strafe_settings.hpp"
#include <memory>

namespace modules
{
    class strafe final : public module
    {
    public:
        strafe();
        ~strafe() override;
        void run(::cache&) override {} // No movement writes on the worker.
        void render_overlay() override;
        void render_options() override;
        void on_disable(::cache&) override;
        bool render_when_disabled() const override { return true; }
        float get_options_height() override { return 295.0f; }
        const char* get_mode_tag() const override
        {
            const int m = settings_.read().mode;
            return m == 1 ? "Strict" : (m == 2 ? "Instant" : "Smooth");
        }
        void visit_config(config_visitor& v) override { settings_.visit(v, module_settings::strafe::schema()); }

    private:
        struct runtime;
        std::unique_ptr<runtime> runtime_;
        modules::settings::store<module_settings::strafe> settings_;
        std::atomic_bool reset_requested_{true};
    };
}
