#pragma once

#include "../module_support.hpp"
#include "../core/settings_store.hpp"
#include "settings/macro_settings.hpp"
#include <atomic>
#include <memory>

namespace modules
{
    class macro final : public module
    {
    public:
        macro();
        ~macro() override;
        void run(::cache&) override {} // Chat dispatch runs only on client render frames.
        void render_overlay() override;
        void render_options() override;
        void on_disable(::cache&) override;
        bool render_when_disabled() const override { return true; }
        float get_options_height() override { return 310.0f; }
        void visit_config(config_visitor& v) override { settings_.visit(v, module_settings::macro::schema()); }

    private:
        struct runtime;
        std::unique_ptr<runtime> runtime_;
        modules::settings::store<module_settings::macro> settings_;
        std::atomic_bool reset_requested_{true};
        std::atomic_bool capturing_bind_{false};
    };
}
