#pragma once

#include "../module_support.hpp"
#include "../core/settings_store.hpp"
#include "settings/freecam_settings.hpp"
#include <atomic>
#include <memory>

namespace modules
{
    class freecam final : public module
    {
    public:
        freecam();
        ~freecam() override;
        void run(::cache&) override {} // Camera entity ownership runs strictly on client render frames.
        void render_overlay() override;
        void render_options() override;
        void on_disable(::cache&) override;
        void on_render_shutdown() override;
        bool render_when_disabled() const override { return true; }
        float get_options_height() override { return 420.0f; }
        void visit_config(config_visitor& v) override { settings_.visit(v, module_settings::freecam::schema()); }

    private:
        struct runtime;
        std::unique_ptr<runtime> runtime_;
        modules::settings::store<module_settings::freecam> settings_;
        std::atomic_bool release_requested_{false};
    };
}
