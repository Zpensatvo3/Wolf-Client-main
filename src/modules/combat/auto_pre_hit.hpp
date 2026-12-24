#pragma once

#include "../module_support.hpp"
#include "../core/settings_store.hpp"
#include "settings/auto_pre_hit_settings.hpp"

namespace modules
{
    class auto_pre_hit final : public module
    {
    public:
        auto_pre_hit() : module("auto pre hit", "Combat") {}
        void render_options() override;
        float get_options_height() override { return 100.f; }
        void visit_config(config_visitor& v) override
        { settings_.visit(v, module_settings::auto_pre_hit::schema()); }

        // Zero disables both attack paths. Hotbar preferences are one-based.
        static int preferred_slot();

    private:
        settings::store<module_settings::auto_pre_hit> settings_;
    };
}
