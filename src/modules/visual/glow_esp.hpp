#pragma once

#include "../module_support.hpp"
#include "../core/settings_store.hpp"
#include "../../platform/adapter/target_version.hpp"
#include "settings/glow_esp_settings.hpp"
#include <memory>

namespace glow_detail { struct runtime; }

namespace modules
{
class glow_esp : public module
	{
	public:
		glow_esp();
		~glow_esp() override;

		void run(::cache& cache) override;
		void on_disable(::cache& cache) override;
        void maintenance(::cache&) override;
        void on_worker_shutdown(::cache&) override;
		void render_overlay() override;
        void render_options() override;
        bool render_when_disabled() const override { return true; }
        bool has_pending_render_cleanup() const override { return reset_requested_.load(std::memory_order_acquire); }
        float get_options_height() override { return 360.f; }
        void visit_config(config_visitor& v) override { settings_.visit(v, module_settings::glow_esp::schema()); }
        void on_render_shutdown() override;

	private:
        std::unique_ptr<glow_detail::runtime> state_;
        modules::settings::store<module_settings::glow_esp> settings_;
        std::atomic_bool reset_requested_{true}, native_fallback_{false};
	};
}
