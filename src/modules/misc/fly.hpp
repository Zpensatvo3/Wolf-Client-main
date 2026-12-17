#pragma once

#include "../module_support.hpp"
#include "../core/settings_store.hpp"
#include "settings/fly_settings.hpp"
#include <atomic>
#include <memory>

namespace modules
{
    class fly final : public module
    {
    public:
        fly();
        ~fly() override;
        void run(::cache&) override {}
        void render_overlay() override;
        void render_options() override;
        void on_disable(::cache&) override;
        void on_render_shutdown() override;
        bool render_when_disabled() const override { return true; }
        float get_options_height() override { return 255.0f; }
        void visit_config(config_visitor& v) override { settings_.visit(v, module_settings::fly::schema()); }

    private:
        struct runtime;
        std::unique_ptr<runtime> runtime_;
        modules::settings::store<module_settings::fly> settings_;
        std::atomic_bool release_requested_{false};
    };
}
