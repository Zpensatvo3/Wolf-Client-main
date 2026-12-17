#pragma once
#include "../module_support.hpp"
#include "../core/settings_store.hpp"
#include "settings/potion_hud_settings.hpp"
#include <imgui/imgui.h>
#include <memory>

namespace modules
{
    class potion_hud final : public module
    {
    public:
        potion_hud();
        ~potion_hud() override;
        void run(::cache&) override {}
        void render_overlay() override;
        void render_options() override;
        float get_options_height() override { return 280.f; }
        void visit_config(config_visitor& visitor) override
        {
            settings_.visit(visitor, module_settings::potion_hud::schema());
        }

        struct bounds { float x, y, w, h; };
        bounds get_bounds(float display_width, float display_height) const;
        void render_hud_preview(ImDrawList* draw, float x, float y);
        module_settings::potion_hud get_settings() const { return settings_.read(); }
        void set_placement(float x, float y, float scale);

    private:
        struct runtime;
        std::unique_ptr<runtime> state_;
        modules::settings::store<module_settings::potion_hud> settings_;
    };
}
