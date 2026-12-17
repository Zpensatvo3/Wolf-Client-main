#pragma once
#include "../module_support.hpp"
#include "../core/settings_store.hpp"
#include "settings/optimizer_settings.hpp"
#include <memory>

namespace modules
{
    class optimizer final : public module
    {
    public:
        optimizer();
        ~optimizer() override;
        void run(::cache&) override {}
        void render_overlay() override;
        bool render_when_disabled() const override { return true; }
        void on_render_shutdown() override;
        void render_options() override;
        float get_options_height() override { return 420.f; }
        void visit_config(config_visitor& visitor) override { settings_.visit(visitor, module_settings::optimizer::schema()); }

    private:
        struct runtime;
        std::unique_ptr<runtime> state_;
        modules::settings::store<module_settings::optimizer> settings_;
    };
}
