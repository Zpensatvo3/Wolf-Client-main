#pragma once

#include "../module_support.hpp"
#include "../core/settings_store.hpp"
#include "settings/inventory_profile_settings.hpp"
#include <atomic>
#include <memory>

namespace modules
{
    class inventory_profile final : public module
    {
    public:
        inventory_profile();
        ~inventory_profile() override;
        void run(::cache&) override {} // Inventory actions run only on client render frames.
        void render_overlay() override;
        void render_options() override;
        void on_disable(::cache&) override;
        bool render_when_disabled() const override { return true; }
        float get_options_height() override { return 420.0f; }
        void visit_config(config_visitor& v) override { settings_.visit(v, module_settings::inventory_profile::schema()); }

    private:
        struct runtime;
        std::unique_ptr<runtime> runtime_;
        modules::settings::store<module_settings::inventory_profile> settings_;
        std::atomic_bool reset_requested_{true};
    };
}
