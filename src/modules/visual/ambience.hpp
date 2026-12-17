#pragma once
#include "../module_support.hpp"
#include "../core/settings_store.hpp"
#include "settings/ambience_settings.hpp"
#include <atomic>
#include <memory>

namespace modules
{
    class ambience final : public module
    {
    public:
        ambience();
        ~ambience() override;
        void run(::cache&) override;
        void render_overlay() override;
        bool render_when_disabled() const override { return true; }
        void on_render_shutdown() override;
        void on_enable(::cache&) override { reset_generation_.fetch_add(1, std::memory_order_release); }
        void on_disable(::cache&) override { reset_generation_.fetch_add(1, std::memory_order_release); }
        void render_options() override;
        float get_options_height() override { return 580.f; }
        void visit_config(config_visitor& visitor) override { settings_.visit(visitor, module_settings::ambience::schema()); }
    private:
        struct runtime;
        std::unique_ptr<runtime> state_;
        modules::settings::store<module_settings::ambience> settings_;
        std::atomic<unsigned> reset_generation_{ 0 };
    };
}
