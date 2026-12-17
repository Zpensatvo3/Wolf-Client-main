#pragma once

#include "../module_support.hpp"
#include "../core/settings_store.hpp"
#include "settings/hotbar_optimizer_settings.hpp"
#include <atomic>
#include <memory>

namespace modules
{
    class hotbar_optimizer final : public module
    {
    public:
        hotbar_optimizer();
        ~hotbar_optimizer() override;
        void run(::cache&) override {} // Slot synchronization runs on client render frames.
        void render_overlay() override;
        void render_options() override;
        void on_disable(::cache&) override;
        bool render_when_disabled() const override { return true; }
        float get_options_height() override { return 210.0f; }
        void visit_config(config_visitor& v) override { settings_.visit(v, module_settings::hotbar_optimizer::schema()); }

    private:
        struct runtime;
        std::unique_ptr<runtime> runtime_;
        modules::settings::store<module_settings::hotbar_optimizer> settings_;
        std::atomic_bool reset_requested_{true};
    };
}
