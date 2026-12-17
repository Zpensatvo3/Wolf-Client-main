#pragma once

#include "../module_support.hpp"
#include "../core/settings_store.hpp"
#include "settings/xray_settings.hpp"
#include "../../ui/block_picker.hpp"
#include "../../ui/item_icon.hpp"
#include <atomic>
#include <memory>
#include <mutex>
#include <string>
#include <unordered_map>
#include <vector>

namespace modules
{
    class xray final : public module
    {
    public:
        xray();
        ~xray() override;

        void run(::cache&) override {}
        void render_overlay() override;
        void render_options() override;
        void on_render_shutdown() override;
        bool render_when_disabled() const override { return true; }
        float get_options_height() override { return 630.0f; }
        void visit_config(config_visitor& v) override { settings_.visit(v, module_settings::xray::schema()); }

    private:
        struct runtime;
        std::unique_ptr<runtime> state_;
        modules::settings::store<module_settings::xray> settings_;
        std::atomic_bool reload_requested_{ false };

        struct block_icon
        {
            std::vector<gui::item_icons::quad> quads;
            double refresh_at = 0.0;
            int last_used = 0;
        };
        std::mutex catalog_mutex_;
        std::vector<std::string> available_blocks_;
        bool registry_loaded_ = false;
        std::unordered_map<std::string, block_icon> block_icons_;
        std::vector<gui::block_picker::entry> picker_catalog_;
        gui::block_picker::state picker_state_;
        int picker_frame_ = -2;
    };
}
